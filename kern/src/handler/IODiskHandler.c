// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "IODiskHandler.h"
#include <driver/disk/IODiskDriver.h>


errno_t IODiskHandler_Create(InodeRef _Nonnull ip, fd_flags_t flags, HandlerRef _Nullable * _Nonnull pOutHandler)
{
    decl_try_err();
    struct IODiskHandler* self = NULL;

    err = IODriverHandler_Create(class(IODiskHandler), FD_TYPE_DEV, ip, flags, (HandlerRef*)&self);
    if (err == EOK) {
        mtx_init(&self->mtx);
    }

    *pOutHandler = (HandlerRef)self;
    return err;
}

void IODiskHandler_deinit(struct IODiskHandler* _Nonnull self)
{
    mtx_deinit(&self->mtx);
}

errno_t IODiskHandler_read(struct IODiskHandler* _Nonnull self, fd_flags_t slotFlags, void* _Nonnull pBuffer, ssize_t nBytesToRead, ssize_t* _Nonnull nOutBytesRead)
{
    decl_try_err();
    const fd_flags_t flags = Handler_GetFlags(self);
    IODiskDriverRef drv = IODriverHandler_GetDriver(self);

    if ((flags & O_RDONLY) == 0) {
        return EBADF;
    }


    mtx_lock(&self->mtx);
    err = IODiskDriver_Read(drv, &self->offset, pBuffer, nBytesToRead, nOutBytesRead);
    mtx_unlock(&self->mtx);

    return err;
}

errno_t IODiskHandler_write(struct IODiskHandler* _Nonnull self, fd_flags_t slotFlags, const void* _Nonnull pBuffer, ssize_t nBytesToWrite, ssize_t* _Nonnull nOutBytesWritten)
{
    decl_try_err();
    const fd_flags_t flags = Handler_GetFlags(self);
    IODiskDriverRef drv = IODriverHandler_GetDriver(self);

    if ((flags & O_WRONLY) == 0) {
        return EBADF;
    }


    mtx_lock(&self->mtx);
    err = IODiskDriver_Write(drv, &self->offset, pBuffer, nBytesToWrite, nOutBytesWritten);
    mtx_unlock(&self->mtx);

    return err;
}

errno_t IODiskHandler_seek(struct IODiskHandler* _Nonnull self, off_t offset, off_t* _Nullable pOutNewPos, int whence)
{
    decl_try_err();
    IODiskDriverRef drv = IODriverHandler_GetDriver(self);
    off_t endPos = 0ll;

    if (Handler_IsInfoOnly(self)) {
        return EBADF;
    }


    mtx_lock(&self->mtx);
    if (whence == SEEK_END) {
        endPos = IODiskDriver_GetSeekableSize(drv);
    }

    err = do_seek(offset, whence, endPos, &self->offset);

    if (pOutNewPos && err == EOK) {
        *pOutNewPos = self->offset;
    }
    mtx_unlock(&self->mtx);

    return err;
}

errno_t IODiskHandler_control(struct IODiskHandler* _Nonnull self, int cmd, va_list ap, int* _Nonnull pOutResult)
{
    IODiskDriverRef drv = IODriverHandler_GetDriver(self);

    switch (cmd) {
        case IOCMD_DISK_DRIVE: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            drive_info_t* info = va_arg(ap, drive_info_t*);
            
            return IODiskDriver_GetDriveInfo(drv, info);
        }

        case IOCMD_DISK_MEDIA: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            disk_info_t* info = va_arg(ap, disk_info_t*);
        
            return (Handler_IsInfoOnly(self)) ? IODiskDriver_QueryDiskInfo(drv, info) : IODiskDriver_GetDiskInfo(drv, info);
        }

        case IOCMD_DISK_FORMAT: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const char fillByte = va_arg(ap, int);

            const errno_t err = IODiskDriver_FormatDisk(drv, fillByte);
            return err;
        }

        case IOCMD_DISK_FORMAT_TRACK: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            decl_try_err();
            const char fillByte = va_arg(ap, int);

            mtx_lock(&self->mtx);
            err = IODiskDriver_FormatTrack(drv, &self->offset, fillByte);
            mtx_unlock(&self->mtx);
            return err;
        }

        case IOCMD_DISK_SENSE:
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            return IODiskDriver_SenseDisk(drv);

        default:
            return Handler_Super_Control(IODiskHandler, cmd, ap, pOutResult);
    }
}


class_func_defs(IODiskHandler, IODriverHandler,
override_func_def(deinit, IODiskHandler, Object)
override_func_def(read, IODiskHandler, Handler)
override_func_def(write, IODiskHandler, Handler)
override_func_def(seek, IODiskHandler, Handler)
override_func_def(control, IODiskHandler, Handler)
);
