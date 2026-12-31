// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "IODiskDevice.h"
#include "IODiskDriver.h"

// Only the driver has categories. Everyone who looks for a disk expects to find an
// IODiskDriver
IOCATS_NONE(g_cats);


errno_t IODiskDevice_Create(Class* _Nonnull pClass, const iocat_t* _Nonnull driverCats, const drive_info_t* _Nonnull driveInfo, IODriverRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    IODiskDeviceRef self = NULL;

    err = IODriver_Create(pClass, g_cats, (IODriverRef*)&self);
    if (err == EOK) {
        mtx_init(&self->driverLock);
        self->driverCats = driverCats;
        self->driveInfo = *driveInfo;
    }

    *pOutSelf = (IODriverRef)self;
    return err;
}

static void IODiskDevice_deinit(IODiskDeviceRef _Nonnull self)
{
    mtx_deinit(&self->driverLock);
}

void IODiskDevice_onLaunched(IODiskDeviceRef _Nonnull self)
{
    IODiskDriverRef driver;

    // The I/O registry keeps the driver alive if the launch succeeds
    if (IODiskDriver_Create(self, &driver) == EOK) {
        (void)IODriver_Launch(driver, (IODriverRef)self);
        Object_Release(driver);
    }
}


errno_t IODiskDevice_submit(IODiskDeviceRef _Nonnull self, IODiskRequest* _Nonnull req)
{
    return ENOTSUP;
}

int IODiskDevice_getBootPriority(IODiskDeviceRef _Nonnull self)
{
    return -1;
}

errno_t IODiskDevice_getDriverDFSInfo(IODiskDeviceRef _Nonnull self, IODFSInfo* _Nonnull info)
{
    return ENOTSUP;
}


void IODiskDevice_SetDriver(IODiskDeviceRef _Nonnull self, IODiskDriverRef _Nullable driver)
{
    mtx_lock(&self->driverLock);
    self->driver = driver;
    mtx_unlock(&self->driverLock);
}

// Note that we hold the driver lock while we call the driver. This makes sure that
// the driver doesn't go away in the meantime.
void IODiskDevice_NoteSensedDisk(IODiskDeviceRef _Nonnull self, const IOSensedDisk* _Nullable info)
{
    mtx_lock(&self->driverLock);
    if (self->driver) {
        IODiskDriver_NoteSensedDisk(self->driver, info);
    }
    mtx_unlock(&self->driverLock);
}

void IODiskDevice_NoteDiskReadOnly(IODiskDeviceRef _Nonnull self, bool isReadOnly)
{
    mtx_lock(&self->driverLock);
    if (self->driver) {
        IODiskDriver_NoteDiskReadOnly(self->driver, isReadOnly);
    }
    mtx_unlock(&self->driverLock);
}

void IODiskDevice_NoteDiskChanged(IODiskDeviceRef _Nonnull self, bool hasDisk)
{
    mtx_lock(&self->driverLock);
    if (self->driver) {
        IODiskDriver_NoteDiskChanged(self->driver, hasDisk);
    }
    mtx_unlock(&self->driverLock);
}


class_func_defs(IODiskDevice, IODriver,
override_func_def(deinit, IODiskDevice, Object)
override_func_def(onLaunched, IODiskDevice, IODriver)
func_def(submit, IODiskDevice)
func_def(getBootPriority, IODiskDevice)
func_def(getDriverDFSInfo, IODiskDevice)
);
