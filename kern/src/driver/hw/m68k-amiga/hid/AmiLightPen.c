// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include "AmiLightPen.h"
#include "AmiPotgo.h"
#include <driver/IORegistry.h>
#include <driver/hid/IOHIDBeamDevice.h>
#include <hal/irq.h>
#include <hal/hw/m68k-amiga/chipset.h>


// How many samples to average to produce a position
#define SAMPLE_COUNT    4

// How many of the samples must have a position
#define MIN_TRIGGER_COUNT   (SAMPLE_COUNT / 2)


final_class_ivars(AmiLightPen, IOHIDDevice,
    IODriverRef     beamDevice;
    irq_handler_t   vblHandler;
    uint16_t        tip_button_mask;        // POTINP bit of the pen-pressed-to-screen switch (pin 5)
    uint16_t        second_button_mask;     // POTINP bit of the second button (pin 9)
    int8_t          port;

    // irq state: current state of the light pen
    int16_t         x;              // averaged position. Only valid if 'hasPosition' is true
    int16_t         y;
    bool            hasPosition;    // true if the light pen sees the video beam
    uint16_t        buttons;        // POTINP button bits. 0 means pressed

    // irq state: samples for the next average
    int16_t         sumX;
    int16_t         sumY;
    int8_t          sampleIndex;    // Current sample in the range 0..<SAMPLE_COUNT
    int8_t          triggerCount;   // Number of samples that have a position
);

IOCATS_DEF(g_cats, IOHID_LIGHTPEN);
IOCATS_DEF(g_hid_beam_cats, IOHID_BEAM);


static void _on_vertical_blank(AmiLightPenRef _Nonnull self);


errno_t AmiLightPen_Create(int port, IODriverRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    AmiLightPenRef self = NULL;

    if (port < 0 || port > 1) {
        throw(ENODEV);
    }
    
    try(IODriver_Create(class(AmiLightPen), g_cats, (IODriverRef*)&self));
    self->port = (int8_t)port;
    
catch:
    *pOutSelf = (IODriverRef)self;
    return err;
}

errno_t AmiLightPen_start(AmiLightPenRef _Nonnull self)
{
    decl_try_err();

    //XXX guess we should look for all beam devices? Probably with live matching?
    self->beamDevice = IORegistry_CopyBestMatchingDriver(gIORegistry, g_hid_beam_cats);
    if (self->beamDevice) {
        err = IODriver_Open(self->beamDevice, O_RDONLY);
    }
    else {
        err = ENODEV;
    }

    if (err != EOK) {
        Object_Release(self->beamDevice);
        self->beamDevice = NULL;
        return err;
    }


    // Configure the proportional pins of our port as pulled-up inputs for the
    // pen-pressed switch and the second button
    AmiPotgo_SetPortMode(self->port, kAmiPotgo_Buttons);


    if (self->port == 0) {
        self->tip_button_mask = POTGORF_DATLX;
        self->second_button_mask = POTGORF_DATLY;
    }
    else {
        self->tip_button_mask = POTGORF_DATRX;
        self->second_button_mask = POTGORF_DATRY;
    }

    // The proportional pins may take up to 300us to change state after the port mode
    // has changed and a button would look like it is pressed until then. So assume that
    // all buttons are up. The next vertical blank picks up their real state
    self->buttons = self->tip_button_mask | self->second_button_mask;
    self->x = 0;
    self->y = 0;
    self->hasPosition = false;
    self->sumX = 0;
    self->sumY = 0;
    self->sampleIndex = 0;
    self->triggerCount = 0;


    // The beam position has to be read before line 20
    self->vblHandler.id = IRQ_ID_VBLANK;
    self->vblHandler.priority = IRQ_PRI_HIGHEST + 8;
    self->vblHandler.enabled = true;
    self->vblHandler.func = (irq_handler_func_t)_on_vertical_blank;
    self->vblHandler.arg = self;

    // The vertical blank interrupt source is shared. It's never turned off again
    irq_add_handler(&self->vblHandler);
    irq_enable_src(IRQ_ID_VBLANK);

    return EOK;
}

bool AmiLightPen_stop(AmiLightPenRef _Nonnull self)
{
    // The handler uses the beam device
    irq_remove_handler(&self->vblHandler);

    if (self->beamDevice) {
        IODriver_Close(self->beamDevice);
        Object_Release(self->beamDevice);
        self->beamDevice = NULL;
    }

    return true;
}

// Vertical blank interrupt handler. Runs on every frame. Signals the HID manager if
// a button or the averaged position has changed.
static void _on_vertical_blank(AmiLightPenRef _Nonnull self)
{
    const uint16_t buttons = hw_chips->potinp & (self->tip_button_mask | self->second_button_mask);
    bool hasChanged = false;
    int16_t x, y;

    // Buttons
    if (buttons != self->buttons) {
        self->buttons = buttons;
        hasChanged = true;
    }


    // Position
    if (IOHIDBeamDevice_GetBeamPosition(self->beamDevice, &x, &y)) {
        self->triggerCount++;
        self->sumX += x;
        self->sumY += y;
    }
    self->sampleIndex++;

    if (self->sampleIndex == SAMPLE_COUNT) {
        const bool hasPosition = (self->triggerCount >= MIN_TRIGGER_COUNT) ? true : false;

        if (hasPosition != self->hasPosition) {
            self->hasPosition = hasPosition;
            hasChanged = true;
        }

        if (hasPosition) {
            x = self->sumX / self->triggerCount;
            y = self->sumY / self->triggerCount;

            if (x != self->x || y != self->y) {
                self->x = x;
                self->y = y;
                hasChanged = true;
            }
        }

        self->sampleIndex = 0;
        self->triggerCount = 0;
        self->sumX = 0;
        self->sumY = 0;
    }


    if (hasChanged) {
        IOHIDDevice_Signal((IOHIDDeviceRef)self);
    }
}

void AmiLightPen_getReport(AmiLightPenRef _Nonnull self, IOHIDReport* _Nonnull report)
{
    const unsigned sim = irq_disable();
    const int16_t x = self->x;
    const int16_t y = self->y;
    const bool hasPosition = self->hasPosition;
    const uint16_t potinp = self->buttons;
    irq_restore(sim);

    uint32_t buttons = 0;

    // Tip of the pen
    if ((potinp & self->tip_button_mask) == 0) {
        buttons |= 0x01;
    }


    // Second button
    if ((potinp & self->second_button_mask) == 0) {
        buttons |= 0x02;
    }


    report->type = kIOHIDReportType_LightPen;
    report->data.lp.x = x;
    report->data.lp.y = y;
    report->data.lp.buttons = buttons;
    report->data.lp.hasPosition = hasPosition;
}


class_func_defs(AmiLightPen, IOHIDDevice,
override_func_def(start, AmiLightPen, IODriver)
override_func_def(stop, AmiLightPen, IODriver)
override_func_def(getReport, AmiLightPen, IOHIDDevice)
);
