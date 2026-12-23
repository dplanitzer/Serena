// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef DD_PRIV_H
#define DD_PRIV_H

#include "RamContainer.h"
#include <filemanager/FSOperation.h>
#include <filesystem/Filesystem.h>
#include <stdbool.h>


struct dd_disk {
    RamContainerRef _Nonnull    fsContainer;
    FilesystemRef _Nonnull      fs;
    FSOperation                 fsop;
    bool                        isFsUp;
    bool                        isFsopUp;
};

#endif /* DD_PRIV_H */
