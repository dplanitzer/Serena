// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gd_priv.h"
#include <gd/device.h>
#include <stdlib.h>
#include <serena/file.h>


gd_device_t _Nullable gdCreateMainDevice(void)
{
    return gdCreateDevice("/dev/gd0");
}

gd_device_t _Nullable gdCreateDevice(const char* _Nonnull device_path)
{
    struct gd_device* dp = calloc(1, sizeof(struct gd_device));

    if (dp == NULL) {
        return NULL;
    }

    dp->fd = fs_open(NULL, device_path, O_RDWR);
    if (dp->fd < 0) {
        free(dp);
        return NULL;
    }

    if (gdGetBlitConstraints(dp, &dp->blit_cons) != 0) {
        gdDestroyDevice(dp);
        return NULL;
    }

    return dp;
}

void gdDestroyDevice(gd_device_t _Nullable device)
{
    struct gd_device* dp = device;

    if (dp) {
        fd_close(dp->fd);
        free(dp);
    }
}

int gdGetBlitConstraints(gd_device_t _Nonnull device, gd_blit_constraints_t* _Nonnull constraints)
{
    struct gd_device* dp = device;

    return fd_cntl(dp->fd, GDC_GET_BLIT_CONSTRAINTS, constraints);
}
