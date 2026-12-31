// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include "AmiMouse.h"
#include "AmiPort.h"
#include <hal/hw/m68k-amiga/chipset.h>
#include <hal/hw/m68k-amiga/cia8520.h>


final_class_ivars(AmiMouse, IOHIDDevice,
    ami_port_t  input;
    uint16_t    old_joydat;     // mouse counters at the time of the last report
    uint16_t    right_button_mask;
    uint16_t    middle_button_mask;
    uint8_t     left_button_mask;
    int8_t      port;
);

IOCATS_DEF(g_cats, IOHID_MOUSE);


errno_t AmiMouse_Create(int port, IODriverRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    AmiMouseRef self = NULL;

    if (port < 0 || port > 1) {
        throw(ENODEV);
    }
    
    try(IODriver_Create(class(AmiMouse), g_cats, (IODriverRef*)&self));
    self->port = (int8_t)port;

catch:
    *pOutSelf = (IODriverRef)self;
    return err;
}

errno_t AmiMouse_start(AmiMouseRef _Nonnull self)
{
    if (self->port == 0) {
        self->right_button_mask = POTGORF_DATLY;
        self->middle_button_mask = POTGORF_DATLX;
        self->left_button_mask = CIAA_PRAF_FIR0;
    }
    else {
        self->right_button_mask = POTGORF_DATRY;
        self->middle_button_mask = POTGORF_DATRX;
        self->left_button_mask = CIAA_PRAF_FIR1;
    }

    const uint32_t mask = AMIPORT_STATE(0xffff, self->right_button_mask | self->middle_button_mask | self->left_button_mask);
    AmiPort_Start(&self->input, self->port, mask, (IOHIDDeviceRef)self);


    // Start counting from the current counter values so that the first report
    // doesn't jump
    self->old_joydat = AMIPORT_STATE_JOYDAT(AmiPort_GetState(&self->input));

    return EOK;
}

bool AmiMouse_stop(AmiMouseRef _Nonnull self)
{
    AmiPort_Stop(&self->input);
    return true;
}

// Based on <https://www.markwrobel.dk/post/amiga-machine-code-letter11/>
void AmiMouse_getReport(AmiMouseRef _Nonnull self, IOHIDReport* _Nonnull report)
{
    const uint32_t state = AmiPort_GetState(&self->input);
    const uint16_t new_joydat = AMIPORT_STATE_JOYDAT(state);
    const uint16_t old_joydat = self->old_joydat;
    uint32_t buttons = 0;

    self->old_joydat = new_joydat;


    // X (low byte) and Y (high byte) delta. The counters are 8 bit wide and wrap
    // around. The 8 bit two's complement difference is the signed delta (assuming
    // that the mouse moved less than 128 counts since the last report)
    const int16_t dx = (int8_t)(uint8_t)(new_joydat - old_joydat);
    const int16_t dy = (int8_t)(uint8_t)((new_joydat >> 8) - (old_joydat >> 8));


    // Left mouse button
    if ((state & self->left_button_mask) == 0) {
        buttons |= 0x01;
    }


    // Right mouse button
    if ((state & self->right_button_mask) == 0) {
        buttons |= 0x02;
    }


    // Middle mouse button
    if ((state & self->middle_button_mask) == 0) {
        buttons |= 0x04;
    }


    report->type = kIOHIDReportType_Mouse;
    report->data.mouse.dx = dx;
    report->data.mouse.dy = dy;
    report->data.mouse.buttons = buttons;
}


class_func_defs(AmiMouse, IOHIDDevice,
override_func_def(start, AmiMouse, IODriver)
override_func_def(stop, AmiMouse, IODriver)
override_func_def(getReport, AmiMouse, IOHIDDevice)
);
