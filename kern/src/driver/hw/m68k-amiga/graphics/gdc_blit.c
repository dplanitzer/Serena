// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gdc_priv.h"
#include <assert.h>
#include <hal/irq.h>
#include <hal/sys_desc.h>

// The blitter interrupt handler executes the graphics queue: every interrupt starts the
// blit for the next plane, then for the next command and then for the next command buffer.
// The first blit is started by the same handler because submitting triggers a blitter
// interrupt if the queue was idle. The handler is in gdc_blit_asm.s.
//
// This is always true while interrupts are enabled: if there is a current command buffer
// or if the queue isn't empty, then a blit is running or a blitter interrupt is pending.
// So the queue never stops before everything is done.
static gfx_queue_t  g_gfx_queue;

gd_blit_constraints_t   g_blit_limits;

// The biggest blit in words that the interrupt handler waits for. Takes about 25us
#define SMALL_BLIT  32

extern void _gdc_blitter_irq(gfx_queue_t* _Nonnull self);


// gdc_blit_asm.s depends on this
__STATIC_ASSERT(offsetof(gfx_queue_t, cur) == 12, gq_cur);
__STATIC_ASSERT(offsetof(gfx_queue_t, color) == 31, gq_color);
__STATIC_ASSERT(offsetof(gfx_queue_t, smallBlit) == 32, gq_small_blit);
__STATIC_ASSERT(offsetof(gfx_queue_t, isOcs) == 34, gq_is_ocs);
__STATIC_ASSERT(offsetof(cmdbuf_t, next) == 0, cb_next);
__STATIC_ASSERT(offsetof(cmdbuf_t, opEnd) == 24, cb_opEnd);
__STATIC_ASSERT(offsetof(cmdbuf_t, ip) == 28, cb_ip);
__STATIC_ASSERT(offsetof(cmdbuf_t, images) == 32, cb_images);
__STATIC_ASSERT(offsetof(image_t, plane) == 20, img_plane);
__STATIC_ASSERT(offsetof(image_t, planeCount) == 68, img_planeCount);
__STATIC_ASSERT(offsetof(gd_op_blit_t, height) == 32, op_height);
__STATIC_ASSERT(offsetof(gd_op_blit_t, width) == 34, op_width);
__STATIC_ASSERT(offsetof(gd_op_blit_t, minterm) == 38, op_minterm);
__STATIC_ASSERT(sizeof(gd_op_blit_t) == 40, op_size);
__STATIC_ASSERT(offsetof(gd_op_line_t, bltaptl) == 10, op_line_bltaptl);
__STATIC_ASSERT(offsetof(gd_op_line_t, dstOffset) == offsetof(gd_op_blit_t, dstOffset), op_line_dstOffset);
__STATIC_ASSERT(offsetof(gd_op_line_t, bltcon0) == offsetof(gd_op_blit_t, bltcon0), op_line_bltcon0);
__STATIC_ASSERT(offsetof(gd_op_line_t, bltcmod) == 24, op_line_bltcmod);
__STATIC_ASSERT(offsetof(gd_op_line_t, bltamod) == 28, op_line_bltamod);
__STATIC_ASSERT(offsetof(gd_op_line_t, height) == offsetof(gd_op_blit_t, height), op_line_height);
__STATIC_ASSERT(offsetof(gd_op_line_t, minterm) == offsetof(gd_op_blit_t, minterm), op_line_minterm);
__STATIC_ASSERT(sizeof(gd_op_line_t) == sizeof(gd_op_blit_t), op_line_size);
__STATIC_ASSERT(GD_OP_END == 1 && GD_OP_BLIT == 200 && GD_OP_LINE == 201, op_opcode);
__STATIC_ASSERT(IMAGE_TABLE_SIZE == 64, image_table_size);
__STATIC_ASSERT(SIG_RETIRE == 0, sig_retire);


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: System Call Context
////////////////////////////////////////////////////////////////////////////////

void _gdcInitBlitter(void)
{
    // An interrupt takes longer than a small blit on a 68020 and 68030. So it's faster to
    // wait for the blitter than to leave the handler and to come back. The 68040 and 68060
    // are so fast that it is better to run other code while the blitter is busy.
    const int family = cpu_68k_family(g_sys_desc->cpu_subtype);
    g_gfx_queue.smallBlit = (family == CPU_FAMILY_68020 || family == CPU_FAMILY_68030) ? SMALL_BLIT : 0;

    // This depends on Agnus and not on Denise. The registers of ECS and AGA are able to do
    // one word and one row more, but the value for this is 0
    g_gfx_queue.isOcs = (chipset_get_agnus_version() == AGNUS_8371) ? 1 : 0;
    g_blit_limits.maxWidth = (g_gfx_queue.isOcs) ? 64 : 2047;
    g_blit_limits.maxHeight = (g_gfx_queue.isOcs) ? 1024 : 32767;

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

void gdcGetBlitConstraints(gd_blit_constraints_t* _Nonnull cp)
{
    *cp = g_blit_limits;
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

// The queue executes the command buffers in the order of their sequence numbers. So it is
// enough to look at the oldest one that isn't done.
bool _gdcIsDrawingDone(unsigned int seqNo)
{
    const cmdbuf_t* cp = (g_gfx_queue.cur) ? g_gfx_queue.cur : g_gfx_queue.first;

    return cp == NULL || (int)(cp->seqNo - seqNo) > 0;
}

cmdbuf_t* _Nullable _gdcTakeExecutedGfxCmds(void)
{
    const unsigned sim = irq_disable();
    cmdbuf_t* cmdbuf = g_gfx_queue.executed;

    g_gfx_queue.executed = NULL;
    irq_restore(sim);

    return cmdbuf;
}
