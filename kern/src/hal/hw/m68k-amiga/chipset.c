// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "chipset.h"


// Blocks the caller until the video beam has reached the bottom of the current
// video frame.
void chipset_wait_bof(void)
{
    const uint32_t ll = (chipset_is_ntsc()) ? 253 : 303;

    for (;;) {
        const uint32_t vposr = ((hw_chips->vposr & 0x7) << 8) | (hw_chips->vhposr >> 8);

        if (vposr == ll) {
            break;
        }
    }
}

// Returns true if the machine is a NTSC machine; false if it is a PAL machine
bool chipset_is_ntsc(void)
{
    return ((hw_chips->vposr >> 8) & 0x10) != 0;
}

// See: <https://eab.abime.net/showthread.php?t=34838>
uint8_t chipset_get_agnus_version(void)
{
    return (hw_chips->vposr >> 8) & 0x6f;
}

// Returns true if the machine has the AGA chipset (Alice and Lisa)
bool chipset_is_aga(void)
{
    switch (chipset_get_agnus_version()) {
        case AGNUS_8374_rev2:
        case AGNUS_8374_rev3:
            return true;

        default:
            return false;
    }
}

char* chipset_get_upper_dma_limit(int agnus_version)
{
    char* p;

    switch (agnus_version) {
        case AGNUS_8371:      p = (char*) (512 * 1024); break;
        case AGNUS_8372_rev4: p = (char*) (1 * 1024 * 1024); break;
        case AGNUS_8372_rev5: p = (char*) (1 * 1024 * 1024); break;
        case AGNUS_8374_rev2: p = (char*) (2 * 1024 * 1024); break;
        case AGNUS_8374_rev3: p = (char*) (2 * 1024 * 1024); break;
        default:              p = (char*) (2 * 1024 * 1024); break;
    }

    return p;
}
