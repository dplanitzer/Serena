// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <assert.h>
#include <hal/irq.h>
#include <hal/hw/m68k-amiga/chipset.h>
#include <kern/kernlib.h>


static void _nop_clock_irq_handler(void* _Nullable arg, excpt_frame_t* _Nonnull efp)
{
    // do nothing
}

static void _nop_key_irq_handler(void* _Nullable arg, int key)
{
    // do nothing
}

static void _nop_direct_irq_handler(void* _Nullable arg)
{
    // do nothing
}


irq_clock_func_t    g_irq_clock_func = _nop_clock_irq_handler;
void* _Nullable     g_irq_clock_arg;

irq_key_func_t      g_irq_key_func = _nop_key_irq_handler;
void* _Nullable     g_irq_key_arg;

irq_direct_func_t   g_irq_disk_block_func = _nop_direct_irq_handler;
void* _Nullable     g_irq_disk_block_arg;

irq_direct_func_t   g_irq_blitter_func = _nop_direct_irq_handler;
void* _Nullable     g_irq_blitter_arg;


// irq_handlers_for_id() is defined in the platform specific irq.c file
void irq_add_handler(irq_handler_t* _Nonnull h)
{
    assert(h->func != NULL);

    irq_handler_t** listp = irq_handlers_for_id(h->id);
    assert(listp != NULL);

    const unsigned sim = irq_disable();
    register irq_handler_t* ph = NULL;
    register irq_handler_t* ch = *listp;

    while (ch) {
        if (ch->priority > h->priority) {
            break;
        }
        
        ph = ch;
        ch = ch->next;
    }
    
    if (ph) {
        h->next = ph->next;
        ph->next = h;
    }
    else {
        h->next = *listp;
        *listp = h;
    }

    irq_restore(sim);
}

void irq_remove_handler(irq_handler_t* _Nullable h)
{
    if (h == NULL) {
        return;
    }

    irq_handler_t** listp = irq_handlers_for_id(h->id);
    if (listp == NULL) {
        return;
    }

    const unsigned sim = irq_disable();
    irq_handler_t* ph = NULL;
    irq_handler_t* ch = *listp;
    bool found = false;

    while (ch) {
        if (ch == h) {
            found = true;
            break;
        }

        ph = ch;
        ch = ch->next;
    }

    if (found) {
        if (ph) {
            ph->next = h->next;
        }
        else {
            *listp = h->next;
        }
        h->next = NULL;
    }

    irq_restore(sim);
}

void irq_set_handler_enabled(irq_handler_t* _Nonnull h, bool enabled)
{
    const unsigned sim = irq_disable();

    h->enabled = enabled;
    irq_restore(sim);
}

#if 0
// m68k-amiga: irq_asm.s
// Called from the IRQ context. Run all handlers for the given interrupt list
void _irq_run_handlers(irq_handler_t* _Nullable irq_list)
{
    register irq_handler_t* ch = irq_list;

    while (ch) {
        if (ch->enabled) {
            ch->func(ch->arg);
        }
        ch = ch->next;
    }
}
#endif


void irq_set_direct_handler(int irq_id, irq_direct_func_t _Nonnull f, void* _Nullable arg)
{
    const unsigned sim = irq_disable();

    switch (irq_id) {
        case IRQ_ID_DISK_BLOCK:
            g_irq_disk_block_func = f;
            g_irq_disk_block_arg = arg;
            break;

        case IRQ_ID_BLITTER:
            g_irq_blitter_func = f;
            g_irq_blitter_arg = arg;
            break;

        case IRQ_ID_MONOTONIC_CLOCK:
            g_irq_clock_func = (irq_clock_func_t)f;
            g_irq_clock_arg = arg;
            break;

        case IRQ_ID_KEYBOARD:
            g_irq_key_func = (irq_key_func_t)f;
            g_irq_key_arg = arg;
            break;

        default:
            abort();
            break;
    }
    irq_restore(sim);
}


irq_handler_t* _Nullable    g_vbl_handlers;
irq_handler_t* _Nullable    g_int2_handlers;
irq_handler_t* _Nullable    g_int6_handlers;

irq_handler_t** irq_handlers_for_id(int irq_id)
{
    switch (irq_id) {
        case IRQ_ID_VBLANK:     return &g_vbl_handlers;
        case IRQ_ID_INT2_EXTERN:        return &g_int2_handlers;
        case IRQ_ID_INT6_EXTERN:        return &g_int6_handlers;
        default:                        return NULL;
    }
}
