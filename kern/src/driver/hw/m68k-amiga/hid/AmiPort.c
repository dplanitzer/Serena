// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "AmiPort.h"
#include "AmiPotgo.h"
#include <hal/hw/m68k-amiga/chipset.h>
#include <hal/hw/m68k-amiga/cia8520.h>


// Implemented in AmiPort_asm.s
extern uint32_t _AmiPort_ReadState(const ami_port_t* _Nonnull self);
extern void _AmiPort_OnVerticalBlank(ami_port_t* _Nonnull self);


void AmiPort_Start(ami_port_t* _Nonnull self, int port, uint32_t mask, IOHIDDeviceRef _Nonnull device)
{
    // Switch CIA PRA bit 7 and 6 to input for the left mouse/fire button
    hw_cia_a->ddra &= 0x3f;

    // Configure the proportional pins of our port as pulled-up inputs for the
    // middle and right buttons
    AmiPotgo_SetPortMode(port, kAmiPotgo_Buttons);


    self->joydat = (port == 0) ? &hw_chips->joy0dat : &hw_chips->joy1dat;
    self->mask = mask;
    self->device = device;

    // The proportional pins may take up to 300us to change state after the port mode
    // has changed and a button would look like it is pressed until then. So assume that
    // all buttons are up. The next vertical blank picks up their real state
    self->state = _AmiPort_ReadState(self) | (mask & 0xffff);


    self->vblHandler.id = IRQ_ID_VBLANK;
    self->vblHandler.priority = IRQ_PRI_HIGHEST + 8;
    self->vblHandler.enabled = true;
    self->vblHandler.func = (irq_handler_func_t)_AmiPort_OnVerticalBlank;
    self->vblHandler.arg = self;

    // The vertical blank interrupt source is shared. It's never turned off again
    irq_add_handler(&self->vblHandler);
    irq_enable_src(IRQ_ID_VBLANK);
}

void AmiPort_Stop(ami_port_t* _Nonnull self)
{
    irq_remove_handler(&self->vblHandler);
}
