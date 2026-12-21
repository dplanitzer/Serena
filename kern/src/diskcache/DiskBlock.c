// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "DiskBlock.h"
#include <kern/kalloc.h>


errno_t DiskBlock_Create(int sessionId, blkno_t lba, size_t blockSize, DiskBlockRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    DiskBlock* self = NULL;
    
    err = kalloc_cleared(sizeof(DiskBlock) + blockSize, (void**) &self);
    if (err == EOK) {
        self->sessionId = sessionId;
        self->lba = lba;
    }

    *pOutSelf = self;
    return err;
}

void DiskBlock_Destroy(DiskBlockRef _Nullable self)
{
    kfree(self);
}
