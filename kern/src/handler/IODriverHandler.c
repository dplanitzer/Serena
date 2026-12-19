//
//  IODriverHandler.c
//  kernel
//
//  Created by Dietmar Planitzer on 6/20/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "IODriverHandler.h"
#include <driver/IODriver.h>
#include <ext/math.h>
#include <filesystem/Filesystem.h>
#include <filesystem/Inode.h>


errno_t IODriverHandler_Create(Class* _Nonnull pClass, int type, InodeRef _Nonnull ip, fd_flags_t flags, HandlerRef _Nullable * _Nonnull pOutHandler)
{
    decl_try_err();
    IODriverRef drv;
    struct IODriverHandler* self = NULL;

    // The inode only gives us a weak reference to the driver. Take our own
    // strong reference while the inode is locked.
    Inode_Lock(ip);
    drv = Object_Retain(Inode_GetResource(ip));
    Inode_Unlock(ip);

    err = IODriver_Open(drv, flags);
    if (err == EOK) {
        err = Handler_Create(pClass, type, flags, (HandlerRef*)&self);
        if (err == EOK) {
            self->ino = Inode_Reacquire(ip);
            self->driver = drv;
        }
        else {
            IODriver_Close(drv);
            self = NULL;
        }
    }

    if (err != EOK) {
        Object_Release(drv);
    }

    *pOutHandler = (HandlerRef)self;
    return err;
}

void IODriverHandler_deinit(struct IODriverHandler* _Nonnull self)
{
    IODriver_Close(self->driver);
    Object_Release(self->driver);
    self->driver = NULL;

    (void)Inode_Relinquish(self->ino);
    self->ino = NULL;
}

errno_t IODriverHandler_control(struct IODriverHandler* _Nonnull self, int cmd, va_list ap)
{
    switch (cmd) {
        case IOCMD_DRV_ID: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            did_t* pdid = va_arg(ap, did_t*);

            *pdid = IODriver_GetId(self->driver);
            return EOK;
        }

        case IOCMD_DRV_CATEGORIES: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            iocat_t* buf = va_arg(ap, iocat_t*);
            const size_t bufsiz = va_arg(ap, size_t);
            const iocat_t* pcats = IODriver_GetCategories(self->driver);
            const iocat_t* sp = pcats;
            size_t i, len = 0;

            if (bufsiz == 0) {
                return EINVAL;
            }

            while (*sp != IOCAT_END) {
                sp++; len++;
            }

            if (bufsiz < len + 1) {
                return ERANGE;
            }

            for (i = 0; i < __min(len, bufsiz - 1); i++) {
                buf[i] = pcats[i];
            }
            buf[i] = IOCAT_END;

            return EOK;
        }

        default:
            return ENOTIOCTLCMD;
    }
}

errno_t IODriverHandler_getAttributes(struct IODriverHandler* _Nonnull self, fs_attr_t* _Nonnull attr)
{
    Inode_Lock(self->ino);
    Inode_GetAttributes(self->ino, attr);
    Inode_Unlock(self->ino);
    
    return EOK;
}


class_func_defs(IODriverHandler, Handler,
override_func_def(deinit, IODriverHandler, Object)
override_func_def(control, IODriverHandler, Handler)
override_func_def(getAttributes, IODriverHandler, Handler)
);
