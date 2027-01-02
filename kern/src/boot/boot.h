// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef boot_h
#define boot_h

#include <kobj/AnyRefs.h>
#include "boot_screen.h"


// Creates the null, klog and hid pseudo devices and starts the HID manager.
extern errno_t init_pseudo_devices(void);

#ifdef BOOT_FROM_ROM
// Creates a ROM/RAM disk with the name 'rd0' from the boot disk image that the
// platform expert provides, if there is one.
extern void auto_discover_boot_rd(void);
#endif

// Locates the boot device, mounts the boot filesystem and creates the root file
// hierarchy. Halts the machine if anything goes wrong.
extern FileHierarchyRef _Nonnull create_root_file_hierarchy(bt_screen_t* _Nonnull bscr);

#endif /* boot_h */
