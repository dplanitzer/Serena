// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gdc_priv.h"
#include <assert.h>
#include <hal/irq.h>

// The blitter interrupt handler executes the graphics queue: every interrupt starts the
// blit for the next plane, then for the next command and then for the next command buffer.
// The first blit is started by the same handler because submitting triggers a blitter
// interrupt if the queue was idle. The handler is in gdc_blit_asm.s.
//
// This is always true while interrupts are enabled: if there is a current command buffer
// or if the queue isn't empty, then a blit is running or a blitter interrupt is pending.
// So the queue never stops before everything is done.
static gfx_queue_t  g_gfx_queue;

extern void _gdc_blitter_irq(gfx_queue_t* _Nonnull self);


// gdc_blit_asm.s depends on this
__STATIC_ASSERT(offsetof(gfx_queue_t, cur) == 12, gq_cur);
__STATIC_ASSERT(offsetof(gfx_queue_t, color) == 31, gq_color);
__STATIC_ASSERT(offsetof(cmdbuf_t, next) == 0, cb_next);
__STATIC_ASSERT(offsetof(cmdbuf_t, opEnd) == 24, cb_opEnd);
__STATIC_ASSERT(offsetof(cmdbuf_t, ip) == 28, cb_ip);
__STATIC_ASSERT(offsetof(cmdbuf_t, images) == 32, cb_images);
__STATIC_ASSERT(offsetof(image_t, plane) == 20, img_plane);
__STATIC_ASSERT(offsetof(image_t, planeCount) == 68, img_planeCount);
__STATIC_ASSERT(offsetof(gd_op_blit_t, bltsize) == 32, op_bltsize);
__STATIC_ASSERT(offsetof(gd_op_blit_t, minterm) == 36, op_minterm);
__STATIC_ASSERT(sizeof(gd_op_blit_t) == 40, op_size);
__STATIC_ASSERT(GD_OP_END == 1 && GD_OP_BLIT == 200, op_opcode);
__STATIC_ASSERT(IMAGE_TABLE_SIZE == 64, image_table_size);
__STATIC_ASSERT(SIG_RETIRE == 0, sig_retire);


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: System Call Context
////////////////////////////////////////////////////////////////////////////////

void _gdcInitBlitter(void)
{
    hw_chips->dmacon = DMACONF_SETCLR | DMACONF_BLTEN;

    irq_set_direct_handler(IRQ_ID_BLITTER, (irq_direct_func_t)_gdc_blitter_irq, &g_gfx_queue);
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
    const bool isIdle = (g_gfx_queue.cur == NULL && g_gfx_queue.first == NULL);

    if (g_gfx_queue.last) {
        g_gfx_queue.last->next = cmdbuf;
    }
    else {
        g_gfx_queue.first = cmdbuf;
    }
    g_gfx_queue.last = cmdbuf;

    if (isIdle) {
        hw_chips->intreq = INTREQF_SETCLR | INTREQF_BLIT;
    }
    irq_restore(sim);
}

void _gdcDrainGfxQueue(pid_t pid, const cmdpool_t* _Nullable pool)
{
    const unsigned sim = irq_disable();
    cmdbuf_t* pp = NULL;
    cmdbuf_t* cp = g_gfx_queue.first;

    while (cp) {
        cmdbuf_t* np = cp->next;

        if (cp->pool->ownerPid == pid && (pool == NULL || cp->pool == pool)) {
            if (pp) {
                pp->next = np;
            }
            else {
                g_gfx_queue.first = np;
            }
            if (np == NULL) {
                g_gfx_queue.last = pp;
            }

            cp->next = g_gfx_queue.executed;
            g_gfx_queue.executed = cp;
        }
        else {
            pp = cp;
        }
        cp = np;
    }


    // Skip everything after the blit that is running right now
    cp = g_gfx_queue.cur;
    if (cp && cp->pool->ownerPid == pid && (pool == NULL || cp->pool == pool)) {
        cp->ip = cp->opEnd;
        g_gfx_queue.planes = 0;
    }
    irq_restore(sim);
}

cmdbuf_t* _Nullable _gdcTakeExecutedGfxCmds(void)
{
    const unsigned sim = irq_disable();
    cmdbuf_t* cmdbuf = g_gfx_queue.executed;

    g_gfx_queue.executed = NULL;
    irq_restore(sim);

    return cmdbuf;
}
