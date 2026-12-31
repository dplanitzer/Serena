// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef AmiPort_h
#define AmiPort_h

#include <stdint.h>
#include <driver/hid/IOHIDDevice.h>
#include <hal/irq.h>

// Samples the digital inputs of a game port on every vertical blank and signals
// the HID manager if something has changed. Used by the mouse and joystick drivers.

// The state of the digital inputs, packed into a long word so that a single
// comparison is enough to detect a change:
//
// bits 31-16   JOYxDAT
// bits 15-8    POTINP bits 15-8 (right and middle button; POTGORF_DATxx)
// bits 7-0     CIA A PRA (left/fire button; CIAA_PRAF_FIRx)
//
// A button is pressed if its bit is 0.
#define AMIPORT_STATE(__joydat, __buttons) \
((((uint32_t)(__joydat)) << 16) | ((uint32_t)(__buttons)))

#define AMIPORT_STATE_JOYDAT(__state) \
((uint16_t)((__state) >> 16))


// Keep in sync with AmiPort_asm.s
typedef struct ami_port {
    volatile const uint16_t* _Nonnull   joydat;     // JOYxDAT register of the port
    uint32_t                            mask;       // state bits that the device is interested in; other bits are 0 in the state
    volatile uint32_t                   state;      // irq state: most recent sample
    IOHIDDeviceRef _Nonnull             device;     // device to signal
    irq_handler_t                       vblHandler;
} ami_port_t;


// Configures the hardware of game port 'port' (0 or 1) for a device with digital
// inputs, takes a first sample and starts sampling the inputs. 'mask' selects the
// state bits that 'device' is interested in.
extern void AmiPort_Start(ami_port_t* _Nonnull self, int port, uint32_t mask, IOHIDDeviceRef _Nonnull device);

// Stops sampling. The device is no longer signaled once this function returns.
extern void AmiPort_Stop(ami_port_t* _Nonnull self);

// Returns the most recent sample. Reads the state with a single instruction and
// thus there is no need to disable interrupts.
#define AmiPort_GetState(__self) \
((__self)->state)

#endif /* AmiPort_h */
