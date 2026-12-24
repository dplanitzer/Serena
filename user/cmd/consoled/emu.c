// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "emu.h"
#include <stddef.h>
#include <string.h>


static const struct emu_ops* const g_emu_table[] = {
    &emu_vt05_ops,
    &emu_vt52_ops,
    &emu_vt52_atari_ops,
    &emu_vt100_ops,
    NULL
};


const struct emu_ops* _Nullable emu_lookup(const char* _Nonnull name)
{
    for (const struct emu_ops* const* p = g_emu_table; *p; p++) {
        if (!strcmp((*p)->name, name)) {
            return *p;
        }
    }

    return NULL;
}
