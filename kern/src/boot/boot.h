//
//  boot.h
//  kernel
//
//  Created by Dietmar Planitzer on 12/18/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef boot_h
#define boot_h

#include <kobj/AnyRefs.h>
#include "boot_screen.h"


// Creates the null, klog and hid pseudo devices and starts the HID manager.
extern errno_t init_pseudo_devices(void);

// Creates and publishes the kernel VT100 console. Returns an error if the
// console vcpu can not be acquired. Halts the machine if the console itself can
// not be created or published.
extern errno_t init_console(void);

// Creates a ROM/RAM disk with the name 'rd0' from the boot disk image that the
// platform expert provides, if there is one.
extern void auto_discover_boot_rd(void);

// Locates the boot device, mounts the boot filesystem and creates the root file
// hierarchy. Halts the machine if anything goes wrong.
extern FileHierarchyRef _Nonnull create_root_file_hierarchy(bt_screen_t* _Nonnull bscr);

// Shuts down the boot screen and switches the kernel log over to the VT100
// console. Invoked via system call by login. Only the first successful call
// does anything; later calls return EOK.
extern errno_t SwitchToFullConsole(void);

#endif /* boot_h */
