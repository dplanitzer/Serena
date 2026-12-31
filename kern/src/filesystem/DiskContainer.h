// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef DiskContainer_h
#define DiskContainer_h

#include <filesystem/FSContainer.h>
#include <diskcache/DiskCache.h>


// FSContainer which represents a single disk or disk partition.
final_class(DiskContainer, FSContainer);


extern errno_t DiskContainer_Create(IODiskDriverRef _Nonnull disk, fd_flags_t oflags, FSContainerRef _Nullable * _Nonnull pOutSelf);

#endif /* DiskContainer_h */
