// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef RamContainer_h
#define RamContainer_h

#include <filesystem/FSContainer.h>
#include <stdbool.h>
#include <stdio.h>
#include "dd_types.h"


open_class(RamContainer, FSContainer,
    FILE* _Nonnull      fp;
    uint8_t* _Nonnull   diskImage;
    uint8_t* _Nonnull   mappedFlags;    // One flag per block: false -> block not mapped; true -> block is mapped
    size_t              blockShift;
    size_t              blockMask;
    blkno_t             lowestWrittenToLba;
    blkno_t             highestWrittenToLba;
    int                 format;
    uint32_t            smgOptions;     // SMG_OPTION_XXX of a Serena disk image; preserved by RamContainer_Sync()
    bool                isDirty;
);
open_class_funcs(RamContainer, FSContainer,
);
class_ref(RamContainer);


extern errno_t RamContainer_Open(const char* _Nonnull path, int flags, const dd_disk_params_t* _Nullable params, RamContainerRef _Nullable * _Nonnull pOutSelf);

extern void RamContainer_Destroy(RamContainerRef _Nullable self);

// Overrides all disk data with 0
extern void RamContainer_WipeDisk(RamContainerRef _Nonnull self);

// Syncs the in-memory disk image to its backing file on disk.
extern errno_t RamContainer_Sync(RamContainerRef _Nonnull self);

// Returns true if the disk image is marked as write protected. Note that only
// Serena disk images support this.
extern bool RamContainer_IsReadOnly(RamContainerRef _Nonnull self);

extern void RamContainer_GetDiskInfo(RamContainerRef _Nonnull self, dd_disk_info_t* _Nonnull info);

#endif /* RamContainer_h */
