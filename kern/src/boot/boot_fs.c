//
//  boot_fs.c
//  kernel
//
//  Created by Dietmar Planitzer on 2/4/21.
//  Copyright © 2021 Dietmar Planitzer. All rights reserved.
//

#include <driver/IOLib.h>
#include <driver/IORegistry.h>
#include <driver/disk/DiskDriver.h>
#include <filemanager/FileHierarchy.h>
#include <filemanager/FilesystemManager.h>
#include <filesystem/DiskContainer.h>
#include <filesystem/serenafs/SerenaFS.h>
#include <kern/kalloc.h>
#include <kern/kernlib.h>
#include <kern/log.h>
#include <kpi/fd.h>
#include <kpi/file.h>
#include <sched/vcpu.h>
#include "boot_screen.h"

IOCATS_DEF(g_ram_cats, IODISK_RAMDISK);
IOCATS_DEF(g_rom_cats, IODISK_ROMDISK);
IOCATS_DEF(g_fd_cats,  IODISK_FLOPPY);

extern void auto_discover_boot_rd(void);

// Max number of floppy drives that we consider for booting
#define MAX_BOOT_FLOPPY_DRIVES  4


// Finds a RAM or ROM disk to boot from and returns a strong reference to the
// driver if found; NULL otherwise.
static DiskDriverRef _Nullable get_boot_mem_driver(void)
{
    DiskDriverRef drv = NULL;

    drv = (DiskDriverRef) IORegistry_CopyBestMatchingDriver(gIORegistry, g_ram_cats);
    if (drv == NULL) {
        drv = (DiskDriverRef) IORegistry_CopyBestMatchingDriver(gIORegistry, g_rom_cats);
    }

    return drv;
}

// Sorts floppy drivers by descending boot priority
static int comp_by_boot_pri(const void* _Nonnull p0, const void* _Nonnull p1)
{
    const int pri0 = DiskDriver_GetBootPriority(*(DiskDriverRef const *)p0);
    const int pri1 = DiskDriver_GetBootPriority(*(DiskDriverRef const *)p1);

    if (pri0 < pri1) return 1;
    if (pri0 > pri1) return -1;
    return 0;
}

// SerenaFS is the only FS we support at this time for booting.
static errno_t start_boot_fs(DiskDriverRef _Nonnull disk, FilesystemRef _Nullable * _Nonnull pOutFs)
{
    decl_try_err();
    FSContainerRef fsContainer = NULL;
    FilesystemRef fs = NULL;
    bool isRegistered = false;

    try(DiskContainer_Create(disk, O_RDWR, &fsContainer));
    try(SerenaFS_Create(fsContainer, (SerenaFSRef*)&fs));

    // The filesystem manager takes over our reference to 'fs' on success
    try(FilesystemManager_RegisterFilesystem(gFilesystemManager, fs));
    isRegistered = true;
    try(Filesystem_Start(fs, ""));

    Object_Release(fsContainer);
    *pOutFs = fs;
    return EOK;

catch:
    Object_Release(fsContainer);

    if (isRegistered) {
        FilesystemManager_DeregisterFilesystem(gFilesystemManager, fs);
    }
    else {
        Object_Release(fs);
    }

    *pOutFs = NULL;
    return err;
}

// Returns true if 'disk' holds a disk with an id that is different from
// '*diskId' and updates '*diskId' to the id of that disk. Returns false if
// there's no disk, the disk is the one we've already seen, or the drive can not
// be opened right now.
static bool has_new_disk(DiskDriverRef _Nonnull disk, uint32_t* _Nonnull diskId)
{
    disk_info_t info;
    bool r = false;

    if (IODriver_Open(disk, O_RDWR) == EOK) {
        if (DiskDriver_SenseDisk(disk) == EOK
            && DiskDriver_GetDiskInfo(disk, &info) == EOK
            && info.diskId != *diskId) {
            *diskId = info.diskId;
            r = true;
        }

        IODriver_Close(disk);
    }

    return r;
}

// Tries to mount the root filesystem from every floppy drive that holds a disk
// that we haven't tried yet. Drives are tried in the order of 'drives'.
// 'diskIds' holds the id of the disk we tried last for each drive. Returns the
// filesystem on success and NULL otherwise.
static FilesystemRef _Nullable boot_from_floppies(DiskDriverRef _Nonnull * _Nullable drives, size_t count, uint32_t* _Nonnull diskIds)
{
    FilesystemRef fs = NULL;

    for (size_t i = 0; i < count; i++) {
        if (has_new_disk(drives[i], &diskIds[i])) {
            if (start_boot_fs(drives[i], &fs) == EOK) {
                return fs;
            }
        }
    }

    return NULL;
}

// Locates the boot device and creates the boot filesystem. Returns NULL if no
// boot device/filesystem can be found. The boot device is chosen like this:
// 1. a floppy disk that is in a drive at boot time (drives in order of
//    descending boot priority)
// 2. the ROM/RAM disk, if one exists
// 3. wait until a bootable floppy disk is inserted into any floppy drive. A
//    disk that failed to mount is not tried again until it has been replaced
FilesystemRef _Nullable create_boot_filesystem(bt_screen_t* _Nonnull bscr)
{
    IOIterator iter;
    bool hasIter = false;
    DiskDriverRef* drives = NULL;
    size_t count = 0;
    uint32_t diskIds[MAX_BOOT_FLOPPY_DRIVES];
    FilesystemRef fs = NULL;

    if (IORegistry_CopyMatchingDrivers(gIORegistry, g_fd_cats, &iter) == EOK) {
        hasIter = true;
        drives = (DiskDriverRef*)iter.drivers;
        count = (iter.count < MAX_BOOT_FLOPPY_DRIVES) ? iter.count : MAX_BOOT_FLOPPY_DRIVES;

        // Sort by descending boot priority
        qsort(drives, iter.count, sizeof(DiskDriverRef), comp_by_boot_pri);
    }
    for (size_t i = 0; i < MAX_BOOT_FLOPPY_DRIVES; i++) {
        diskIds[i] = 0;
    }


    // A floppy disk that is in a drive at boot time
    fs = boot_from_floppies(drives, count, diskIds);


    // The ROM/RAM disk
    if (fs == NULL) {
        DiskDriverRef memDisk = get_boot_mem_driver();

        if (memDisk) {
            start_boot_fs(memDisk, &fs);
            Object_Release(memDisk);
        }
    }


    // Wait for a bootable floppy disk
    if (fs == NULL && count > 0) {
        bt_drawicon(bscr, &g_icon_floppy);

        while (fs == NULL) {
            IOSleep(3000);  // 3secs
            fs = boot_from_floppies(drives, count, diskIds);
        }

        bt_drawicon(bscr, &g_icon_serena);
    }


    if (hasIter) {
        IOIterator_Destroy(&iter);
    }

    return fs;
}

// Creates the root file hierarchy based on the detected boot filesystem. Halts
// the machine if anything goes wrong.
FileHierarchyRef _Nonnull create_root_file_hierarchy(bt_screen_t* _Nonnull bscr)
{
    decl_try_err();
    FilesystemRef fs;
    FileHierarchyRef fh;

    auto_discover_boot_rd();

    fs = create_boot_filesystem(bscr);
    if (fs == NULL) {
        fatal("No boot device found");
        /* NOT REACHED */
    }

    try(FileHierarchy_Create(fs, &fh));
    return fh;

catch:
    fatal("Unable to boot: %d", err);
    /* NOT REACHED */
}
