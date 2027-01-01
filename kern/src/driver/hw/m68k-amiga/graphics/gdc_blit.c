// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gdc_priv.h"
#include <hal/irq.h>

// The blitter interrupt handler executes the graphics queue: every interrupt starts the
// blit for the next plane, then for the next command and then for the next command buffer.
// The first blit is started by the same handler because submitting triggers a blitter
// interrupt if the queue was idle.
//
// This is always true while interrupts are enabled: if there is a current command buffer
// or if the queue isn't empty, then a blit is running or a blitter interrupt is pending.
// So the queue never stops before everything is done.

// Limits how much work the handler does per interrupt: starting a blit and skipping a
// command count as 1. The handler triggers another interrupt if there's more to do. This
// gives other interrupts a chance to run.
#define BLIT_BUDGET 16


// Submitted command buffers in the order of their submission
static cmdbuf_t* _Nullable  g_gfx_queue_first;
static cmdbuf_t* _Nullable  g_gfx_queue_last;

// Executed command buffers
static cmdbuf_t* _Nullable  g_gfx_executed;

// The command buffer that is executing right now
static cmdbuf_t* _Nullable  g_gfx_cur;

// The command that is executing right now
static const gd_op_blit_t* _Nullable    g_blit_op;
static const image_t* _Nullable         g_blit_dst;
static const image_t* _Nullable         g_blit_src;
static uint16_t                         g_blit_con0;    // without the minterm
static uint8_t                          g_blit_plane;   // next plane
static uint8_t                          g_blit_planes;  // planes that are left. Bit 0 is the plane 'g_blit_plane'


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Interrupt Context
////////////////////////////////////////////////////////////////////////////////

// The first read may say 'not busy' on old chips although a blit is running. Both values
// are used because vbcc removes a read if its value isn't used, even if it is volatile.
// Nothing is lost if the blit ends between the two reads: its interrupt is pending then.
#define _is_blitter_busy() \
(((hw_chips->dmaconr | hw_chips->dmaconr) & DMACONF_BBUSY) != 0)

#define _trigger_blitter_irq() \
hw_chips->intreq = INTREQF_SETCLR | INTREQF_BLIT


// Prepares the execution of a blit command: sets up all registers that are the same for
// all planes. A command that refers to an image that doesn't exist has no effect.
static void _begin_blit(const cmdbuf_t* _Nonnull cmdbuf, const gd_op_blit_t* _Nonnull op)
{
    const image_t* dst = cmdbuf->images[_gdcGetImageSlot(op->dstImageId)];
    const image_t* src = cmdbuf->images[_gdcGetImageSlot(op->srcImageId)];
    const uint16_t con0 = op->bltcon0 & BLIT_CON0_MASK;
    uint8_t planes = op->planeMask;

    if (dst == NULL) {
        return;
    }
    planes &= _gdcGetPlaneMask(dst);

    if ((con0 & (BLTCON0F_USEA | BLTCON0F_USEB)) != 0) {
        if (src == NULL) {
            return;
        }
        planes &= _gdcGetPlaneMask(src);
    }
    else {
        src = NULL;
    }

    g_blit_op = op;
    g_blit_dst = dst;
    g_blit_src = src;
    g_blit_con0 = con0;
    g_blit_plane = 0;
    g_blit_planes = planes;

    hw_chips->bltcon1 = op->bltcon1 & BLIT_CON1_MASK;
    hw_chips->bltafwm = op->bltafwm;
    hw_chips->bltalwm = op->bltalwm;
    hw_chips->bltcmod = op->dstModulo;
    hw_chips->bltdmod = op->dstModulo;
    hw_chips->bltbmod = op->srcModulo;
    hw_chips->bltamod = op->srcModulo;

    // The masks are applied to this if channel A is off
    hw_chips->bltadat = 0xffff;
}

// Starts the blit for the next plane. There has to be one.
static void _start_next_plane(void)
{
    const gd_op_blit_t* op = g_blit_op;
    register int p = g_blit_plane;
    register uint8_t planes = g_blit_planes;

    while ((planes & 1) == 0) {
        planes >>= 1;
        p++;
    }
    g_blit_planes = planes >> 1;
    g_blit_plane = p + 1;


    uint8_t* dp = _gdcGetImagePlane(g_blit_dst, p) + op->dstOffset;
    hw_chips->bltcpt = dp;
    hw_chips->bltdpt = dp;

    if (g_blit_src) {
        uint8_t* sp = _gdcGetImagePlane(g_blit_src, p) + op->srcOffset;

        hw_chips->bltapt = sp;
        hw_chips->bltbpt = sp;
    }

    hw_chips->bltcon0 = g_blit_con0 | op->minterm[(op->color >> p) & 1];

    // This starts the blitter
    hw_chips->bltsize = op->bltsize;
}

static void _blitter_irq(void* _Nullable arg)
{
    bool hasExecuted = false;
    int budget = BLIT_BUDGET;

    // There may be more interrupts than blits. E.g. if a blit has finished while we were
    // still in this handler, and the handler has noticed this
    while (!_is_blitter_busy()) {
        if (budget == 0) {
            _trigger_blitter_irq();
            break;
        }


        if (g_blit_planes) {
            _start_next_plane();
            budget--;
            continue;
        }


        cmdbuf_t* cmdbuf = g_gfx_cur;
        if (cmdbuf == NULL) {
            cmdbuf = g_gfx_queue_first;
            if (cmdbuf == NULL) {
                break;
            }

            g_gfx_queue_first = cmdbuf->next;
            if (g_gfx_queue_first == NULL) {
                g_gfx_queue_last = NULL;
            }
            cmdbuf->next = NULL;
            g_gfx_cur = cmdbuf;
        }


        // A command buffer that ends without a GD_OP_END command is treated as if it
        // would end with one. Note that the application may have changed the size of the
        // command after the preflight
        const char* ip = cmdbuf->ip;
        const gd_op_t* op = (const gd_op_t*)ip;
        const size_t size = (ip < cmdbuf->opEnd) ? _gdcGetCmdSize(cmdbuf, ip) : 0;

        if (size > 0 && op->opcode != GD_OP_END) {
            if (op->opcode == GD_OP_BLIT && size >= sizeof(gd_op_blit_t)) {
                _begin_blit(cmdbuf, (const gd_op_blit_t*)op);
            }
            cmdbuf->ip = ip + size;
        }
        else {
            // All blits are done because the blitter isn't busy
            g_gfx_cur = NULL;
            cmdbuf->next = g_gfx_executed;
            g_gfx_executed = cmdbuf;
            hasExecuted = true;
        }
        budget--;
    }


    if (hasExecuted) {
        vcpu_send_signal(g_gdc_vp, SIG_RETIRE);
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: System Call Context
////////////////////////////////////////////////////////////////////////////////

void _gdcInitBlitter(void)
{
    hw_chips->dmacon = DMACONF_SETCLR | DMACONF_BLTEN;

    irq_set_direct_handler(IRQ_ID_BLITTER, _blitter_irq, NULL);
    irq_enable_src(IRQ_ID_BLITTER);
}

void _gdcStopBlitter(void)
{
    irq_disable_src(IRQ_ID_BLITTER);

    // A running blit stops right away
    hw_chips->dmacon = DMACONF_BLTEN;
}

void _gdcEnqueueGfxCmds(cmdbuf_t* _Nonnull cmdbuf)
{
    cmdbuf->ip = cmdbuf->op;
    cmdbuf->next = NULL;

    const unsigned sim = irq_disable();
    const bool isIdle = (g_gfx_cur == NULL && g_gfx_queue_first == NULL);

    if (g_gfx_queue_last) {
        g_gfx_queue_last->next = cmdbuf;
    }
    else {
        g_gfx_queue_first = cmdbuf;
    }
    g_gfx_queue_last = cmdbuf;

    if (isIdle) {
        _trigger_blitter_irq();
    }
    irq_restore(sim);
}

void _gdcDrainGfxQueue(pid_t pid, const cmdpool_t* _Nullable pool)
{
    const unsigned sim = irq_disable();
    cmdbuf_t* pp = NULL;
    cmdbuf_t* cp = g_gfx_queue_first;

    while (cp) {
        cmdbuf_t* np = cp->next;

        if (cp->pool->ownerPid == pid && (pool == NULL || cp->pool == pool)) {
            if (pp) {
                pp->next = np;
            }
            else {
                g_gfx_queue_first = np;
            }
            if (np == NULL) {
                g_gfx_queue_last = pp;
            }

            cp->next = g_gfx_executed;
            g_gfx_executed = cp;
        }
        else {
            pp = cp;
        }
        cp = np;
    }


    // Skip everything after the blit that is running right now
    cp = g_gfx_cur;
    if (cp && cp->pool->ownerPid == pid && (pool == NULL || cp->pool == pool)) {
        cp->ip = cp->opEnd;
        g_blit_planes = 0;
    }
    irq_restore(sim);
}

cmdbuf_t* _Nullable _gdcTakeExecutedGfxCmds(void)
{
    const unsigned sim = irq_disable();
    cmdbuf_t* cmdbuf = g_gfx_executed;

    g_gfx_executed = NULL;
    irq_restore(sim);

    return cmdbuf;
}
