// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _IRQ_H
#define _IRQ_H

#include <stdint.h>
#ifdef MACHINE_AMIGA
#include <hal/hw/m68k-amiga/irq.h>
#else
#error "unknown platform"
#endif


// A direct interrupt handler function. This function is executed in the interrupt
// context. The function will receive 'arg' as its first argument. The IRQ is
// auto-cleared by the kernel after the function returns. Exception: IRQ_ID_BLITTER is
// cleared before the function is called.
typedef void (*irq_direct_func_t)(void* _Nullable arg);

// A function that is invoked to potentially handle the interrupt. Should return
// IRQ_HANDLED if the interrupt was handled; 0 otherwise. The kernel will invoke
// all functions registered for a particular IRQ ID and it will clear the IRQ
// pending hardware flag after the last handler has returned.
typedef void (*irq_handler_func_t)(void* _Nullable arg);



// Disables all interrupts and returns the previous interrupt state. Use this
// function to protect state that is shared with an interrupt handler. Pass the
// returned state to irq_restore() to restore the previous interrupt state. Calls
// to irq_disable() may be nested by pairing them with irq_restore().
//
// Note that there is intentionally no way to disable just some of the interrupts:
// every interrupt may trigger a context switch when it returns. The vcpu that we
// switch to runs with its own interrupt state and this would turn the interrupts
// back on that the original vcpu wanted to keep off. The interrupt handler code
// also relies on the fact that no code runs with just some interrupts disabled.
//
// The code between irq_disable() and irq_restore() should be as short as possible
// and it must not block because a voluntary context switch turns interrupts back
// on too.
extern unsigned irq_disable(void);

// Restores the interrupt state to 'state' which must be a value that was returned
// by irq_disable().
extern void irq_restore(unsigned state);


// Enables generation of the given interrupt type. This implicitly turns on the
// master IRQ switch.
// Note that we always turn on the master IRQ switch, external IRQs and the ports
// IRQs because it makes things simpler. External & ports IRQs are masked in the
// chips that are the source of an IRQ. CIA A/B chips.
extern void irq_enable_src(int irq_id);

// Disables the generation of the given interrupt type. This function leaves the
// master IRQ switch enabled. It doesn't matter 'cause we turn the IRQ source off
// anyway.
extern void irq_disable_src(int irq_id);


// Sets a function that should be called when an interrupt of type 'irq_id' is
// triggered. The function will receive 'arg' as its first argument.
// @Note: the function will run in the interrupt context
extern void irq_set_direct_handler(int irq_id, irq_direct_func_t _Nonnull f, void* _Nullable arg);


#define IRQ_PRI_HIGHEST -128
#define IRQ_PRI_NORMAL  0
#define IRQ_PRI_LOWEST  127

// Keep in sync with the following assembler files:
// m68k-amiga: irq_asm.s
typedef struct irq_handler {
    struct irq_handler* _Nullable   next;
    irq_handler_func_t _Nonnull     func;
    void* _Nullable                 arg;
    int8_t                          id;     // IRQ_ID_XXX
    int8_t                          priority;
    bool                            enabled;
    int8_t                          reserved;
} irq_handler_t;

extern void irq_add_handler(irq_handler_t* _Nonnull h);
extern void irq_remove_handler(irq_handler_t* _Nullable h);

extern void irq_set_handler_enabled(irq_handler_t* _Nonnull h, bool enabled);


//
// HAL Internals
//

// Returns the list of IRQ handlers for the given 'irq_id'.
// @Platform: required
extern irq_handler_t** irq_handlers_for_id(int irq_id);

#endif /* _IRQ_H */
