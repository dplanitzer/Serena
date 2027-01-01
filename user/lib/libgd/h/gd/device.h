// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _GD_DEVICE_H
#define _GD_DEVICE_H 1

#include <gd/types.h>

extern gd_device_t _Nullable gdCreateMainDevice(void);
extern gd_device_t _Nullable gdCreateDevice(const char* _Nonnull device_path);
extern void gdDestroyDevice(gd_device_t _Nullable device);

// Returns the maximum size of a single blit. The drawing commands split bigger rectangles
// up. So applications usually don't need this.
extern int gdGetBlitConstraints(gd_device_t _Nonnull device, gd_blit_constraints_t* _Nonnull constraints);

#endif /* _GD_DEVICE_H */
