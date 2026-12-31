// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include "AmiPaddle.h"
#include "AmiPotgo.h"
#include <hal/irq.h>
#include <hal/hw/m68k-amiga/chipset.h>


// Position of a paddle that is exactly in the middle
#define CENTER_POSITION 128

// State of a paddle pair, packed into a long word:
//
// bits 31-24   Y position (0 - 255)
// bits 23-16   X position (0 - 255)
// bits 15-0    JOYxDAT button bits
#define PADDLE_STATE(__x, __y, __buttons) \
((((uint32_t)(__y)) << 24) | (((uint32_t)(__x)) << 16) | ((uint32_t)(__buttons)))

// Shared with the interrupt handler. Keep in sync with AmiPaddle_asm.s
struct paddle_input {
    volatile const uint16_t* _Nonnull   potdat;     // POTxDAT register of the port
    volatile const uint16_t* _Nonnull   joydat;     // JOYxDAT register of the port
    IOHIDDeviceRef _Nonnull             device;     // device to signal
    volatile uint32_t                   state;      // averaged position and buttons
    uint16_t                            sumX;
    uint16_t                            sumY;
    uint8_t                             frames;     // number of samples that are still missing for the next average; 0 -> counters haven't been started yet
    uint8_t                             reserved;
};


final_class_ivars(AmiPaddle, IOHIDDevice,
    struct paddle_input input;
    irq_handler_t       vblHandler;
    int8_t              port;
);

IOCATS_DEF(g_cats, IOHID_ANALOG_JOYSTICK);


// Implemented in AmiPaddle_asm.s
extern void _AmiPaddle_OnVerticalBlank(struct paddle_input* _Nonnull self);


errno_t AmiPaddle_Create(int port, IODriverRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    AmiPaddleRef self = NULL;

    if (port < 0 || port > 1) {
        throw(ENODEV);
    }
    
    try(IODriver_Create(class(AmiPaddle), g_cats, (IODriverRef*)&self));
    self->port = (int8_t)port;

catch:
    *pOutSelf = (IODriverRef)self;
    return err;
}

errno_t AmiPaddle_start(AmiPaddleRef _Nonnull self)
{
    struct paddle_input* ip = &self->input;

    ip->potdat = (self->port == 0) ? &hw_chips->pot0dat : &hw_chips->pot1dat;
    ip->joydat = (self->port == 0) ? &hw_chips->joy0dat : &hw_chips->joy1dat;
    ip->device = (IOHIDDeviceRef)self;
    ip->state = PADDLE_STATE(CENTER_POSITION, CENTER_POSITION, 0);
    ip->sumX = 0;
    ip->sumY = 0;
    ip->frames = 0;


    // Connect the proportional pins of our port to the pot counters
    AmiPotgo_SetPortMode(self->port, kAmiPotgo_Analog);


    // Has to run before the VBL handler of AmiPotgo because that one resets the
    // counters
    self->vblHandler.id = IRQ_ID_VBLANK;
    self->vblHandler.priority = IRQ_PRI_HIGHEST + 8;
    self->vblHandler.enabled = true;
    self->vblHandler.func = (irq_handler_func_t)_AmiPaddle_OnVerticalBlank;
    self->vblHandler.arg = ip;

    irq_add_handler(&self->vblHandler);
    AmiPotgo_AcquireCounters();

    return EOK;
}

bool AmiPaddle_stop(AmiPaddleRef _Nonnull self)
{
    AmiPotgo_ReleaseCounters();
    irq_remove_handler(&self->vblHandler);

    return true;
}

void AmiPaddle_getReport(AmiPaddleRef _Nonnull self, IOHIDReport* _Nonnull report)
{
    // The state is read with a single instruction. No need to disable interrupts
    const uint32_t state = self->input.state;
    const int16_t x = (int16_t)((state >> 16) & 0xff) - CENTER_POSITION;
    const int16_t y = (int16_t)((state >> 24) & 0xff) - CENTER_POSITION;
    uint32_t buttons = 0;


    // The paddle fire buttons are connected to the left and right joystick direction
    // lines.
    // See Amiga Hardware Reference Manual, "Reading Proportional Controllers".
    // Left fire button
    if ((state & (1 << 9)) != 0) {
        buttons |= 0x01;
    }


    // Right fire button
    if ((state & (1 << 1)) != 0) {
        buttons |= 0x02;
    }


    report->type = kIOHIDReportType_GamePad;
    report->data.joy.x = x * 256;
    report->data.joy.y = y * 256;
    report->data.joy.buttons = buttons;
}


class_func_defs(AmiPaddle, IOHIDDevice,
override_func_def(start, AmiPaddle, IODriver)
override_func_def(stop, AmiPaddle, IODriver)
override_func_def(getReport, AmiPaddle, IOHIDDevice)
);
