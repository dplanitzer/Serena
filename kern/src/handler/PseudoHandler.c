// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "PseudoHandler.h"
#include <filesystem/Filesystem.h>
#include <filesystem/Inode.h>



errno_t PseudoHandler_Create(Class* _Nonnull pClass, int type, InodeRef _Nonnull ip, fd_flags_t flags, HandlerRef _Nullable * _Nonnull pOutHandler)
{
    decl_try_err();
    struct PseudoHandler* self;

    // There is no driver that could provide information
    if ((flags & O_INFONLY) == O_INFONLY) {
        return EINVAL;
    }

    err = Handler_Create(pClass, type, flags, (HandlerRef*)&self);
    if (err == EOK) {
        self->ino = Inode_Reacquire(ip);
        *pOutHandler = (HandlerRef)self;
    }

    return err;
}

void PseudoHandler_deinit(struct PseudoHandler* _Nonnull self)
{
    (void)Inode_Relinquish(self->ino);
    self->ino = NULL;
}

errno_t PseudoHandler_getAttributes(struct PseudoHandler* _Nonnull self, fs_attr_t* _Nonnull attr)
{
    Inode_Lock(self->ino);
    Inode_GetAttributes(self->ino, attr);
    Inode_Unlock(self->ino);
    
    return EOK;
}


class_func_defs(PseudoHandler, Handler,
override_func_def(deinit, PseudoHandler, Object)
override_func_def(getAttributes, PseudoHandler, Handler)
);
