//
//  AmiPotgo.h
//  kernel
//
//  Created by Dietmar Planitzer on 12/19/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef AmiPotgo_h
#define AmiPotgo_h

#include <stdint.h>

// The POTGO register is shared by both game ports and it is write-only. These
// functions keep a shadow copy of it so that a port driver can change the pin
// configuration of its own port without disturbing the other port.
// See Amiga Hardware Reference Manual, Table 8-4.

// Pin modes of the two proportional pins (pin 5 and pin 9) of a game port
enum {
    kAmiPotgo_Buttons = 0,  // Pins are outputs driven high (pull-up). Use them as button inputs via POTINP
    kAmiPotgo_Analog        // Pins are inputs connected to the proportional counters (POTxDAT)
};


// Configures the proportional pins of game port 'port' (0 or 1) for 'mode'.
extern void AmiPotgo_SetPortMode(int port, int mode);

// Resets the proportional counters and starts a new measurement. Does not
// change the pin configuration of either port.
extern void AmiPotgo_StartCounters(void);

#endif /* AmiPotgo_h */
