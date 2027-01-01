// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _GD_DISPLAY_H
#define _GD_DISPLAY_H 1

#include <stdbool.h>
#include <gd/types.h>


// All functions that return an int return 0 on success and -1 with errno set
// on failure.

//
// CLUT
//

// Returns the colors that are currently shown. Use gdCmdClut() to change them. Call
// gdWaitQueue() first if the colors of a command buffer that was just submitted should
// be included.
extern int gdGetClut(gd_device_t _Nonnull device, size_t idx, size_t count, gd_rgb32_t* _Nonnull entries);
extern int gdGetClutInfo(gd_device_t _Nonnull device, gd_clut_info_t* _Nonnull info);


//
// Display
//

// Switches to another display mode. All buffers are cleared. Fails with EBUSY if a process has
// the front or back buffer mapped, and with ENOTSUP if the display mode or one of the
// parameters isn't supported.
// Set GD_CAP_DOUBLE_BUFFERED in 'params->capabilities' to get a back buffer. It needs as much
// memory as the front buffer. See gdGetBackBufferImage() and gdCmdSwapBuffers().
// GD_CHECK only checks the arguments and doesn't change anything.
extern int gdDisplayMode(gd_device_t _Nonnull device, const gd_display_mode_t* _Nonnull mode, const gd_display_params_t* _Nullable params, int op);
extern int gdGetDisplayInfo(gd_device_t _Nonnull device, int flavor, gd_display_info_ref _Nonnull pOutInfo);

// Returns the display mode with index 'index'. Returns false with errno set to
// 0 at the end of the list and false with errno set to the error on failure.
extern bool gdEnumDisplayModes(gd_device_t _Nonnull device, int index, gd_display_mode_t* _Nonnull pOutMode);

#endif /* _GD_DISPLAY_H */
