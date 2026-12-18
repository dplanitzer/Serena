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
#include <limits.h>
#include "boot_screen.h"

IOCATS_DEF(g_ram_cats, IODISK_RAMDISK);
IOCATS_DEF(g_rom_cats, IODISK_ROMDISK);
IOCATS_DEF(g_fd_cats,  IODISK_FLOPPY);

extern void auto_discover_boot_rd(void);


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

static int comp_by_boot_pri(DiskDriverRef* _Nonnull p0, DiskDriverRef* _Nonnull p1)
{
    const int pri0 = DiskDriver_GetBootPriority(p0[0]);
    const int pri1 = DiskDriver_GetBootPriority(p1[0]);

    if (pri0 < pri1) return 1;
    if (pri0 > pri1) return -1;
    return 0;
}

// Finds a floppy disk to boot from and returns a strong reference to it if it
// exists; NULL otherwise.
static DiskDriverRef _Nullable get_boot_floppy_driver(void)
{
    decl_try_err();
    IOIterator iter;
    DiskDriverRef disk = NULL;
    static int g_pri_cutoff = INT_MAX;
    
    err = IORegistry_CopyMatchingDrivers(gIORegistry, g_fd_cats, &iter);
    if (err != EOK) {
        return NULL;
    }


    // Sort by descending boot priority
    qsort(iter.drivers, iter.count, sizeof(void*), (int (*)(const void*, const void*))comp_by_boot_pri);

    
    // Pick the disk with the priority equal or just below the current priority
    // cutoff
    while (IOIterator_HasNext(&iter) && (g_pri_cutoff >= 0)) {
        DiskDriverRef cdp = (DiskDriverRef)IOIterator_GetNext(&iter);
        const int curPri = DiskDriver_GetBootPriority(cdp);

        if (curPri <= g_pri_cutoff) {
            g_pri_cutoff = curPri - 1;
            disk = Object_Retain(cdp);
            break;
        }
    }
    IOIterator_Destroy(&iter);

    return disk;
}

// Checks whether 'disk' holds a disk that is different from the disk with id
// 'diskId' and returns true and the id of the new disk if so. Waits until such
// a disk has been inserted if 'shouldWait' is true; returns false right away if
// 'shouldWait' is false and there is no new disk.
static bool wait_for_disk_inserted(bt_screen_t* _Nonnull bscr, DiskDriverRef _Nonnull disk, bool shouldWait, uint32_t* _Nonnull diskId)
{
    decl_try_err();
    bool isWaitingForDisk = false;
    bool hasDisk = false;

    err = IODriver_Open(disk, O_RDWR);
    if (err == EOK) {
        for (;;) {
            disk_info_t info;

            err = DiskDriver_SenseDisk(disk);
            if (err == EOK) {
                err = DiskDriver_GetDiskInfo(disk, &info);
            }
            if (err == EOK) {
                if (info.diskId != *diskId) {
                    *diskId = info.diskId;
                    hasDisk = true;
                    break;
                }
            }

            if (!shouldWait) {
                break;
            }

            if (!isWaitingForDisk) {
                bt_drawicon(bscr, &g_icon_floppy);
                isWaitingForDisk = true;
            }

            IOSleep(3000);  // 3secs
        }

        IODriver_Close(disk);
    } 

    if (isWaitingForDisk) {
        bt_drawicon(bscr, &g_icon_serena);
    }

    return hasDisk;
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

// Tries to mount the root filesystem stored on the mass storage device
// represented by 'disk'. Waits for a disk to be inserted and retries with the
// next disk if mounting fails and 'shouldRetry' is true. Otherwise tries the
// disk that is in the drive right now, if any, and returns an error if there is
// no disk or it can not be mounted.
static errno_t boot_from_disk(DiskDriverRef _Nonnull disk, bool shouldRetry, bt_screen_t* _Nonnull bscr, FilesystemRef _Nullable * _Nonnull pOutFS)
{
    decl_try_err();
    uint32_t diskId = 0;
    FilesystemRef fs;

    // Try to boot from the disk
    while (true) {
        if (!wait_for_disk_inserted(bscr, disk, shouldRetry, &diskId)) {
            // No disk and we have a fallback. Let the caller try another option
            *pOutFS = NULL;
            return ENOMEDIUM;
        }

        fs = NULL;
        err = start_boot_fs(disk, &fs);
        if (err == EOK) {
            break;
        }
        if (!shouldRetry) {
            // No disk or no mountable disk. We have a fallback though so bail
            // out and let the caller try another option.
            *pOutFS = NULL;
            return err;
        }
    }

//    printf("Booting from %s...\n\n", &driverPath[1]);

    *pOutFS = fs;
    return EOK;
}

// Locates the boot device and creates the boot filesystem. Halts the machine if
// a boot device/filesystem can not be found.
FilesystemRef _Nullable create_boot_filesystem(bt_screen_t* _Nonnull bscr)
{
    decl_try_err();
    int state = 0;
    FilesystemRef fs = NULL;
    DiskDriverRef memDisk = get_boot_mem_driver();
    DiskDriverRef disk = NULL;
    bool shouldRetry = false;

    while (true) {
        switch (state) {
            case 0:
                // Boot floppy disk. A floppy disk that is in the drive at boot
                // time takes precedence over the ROM/RAM disk. We only wait for
                // a floppy disk if there is no ROM/RAM disk to fall back to
                disk = get_boot_floppy_driver();
                shouldRetry = (memDisk == NULL) ? true : false;
                break;

            case 1:
                // ROM/RAM disk image, if it exists
                disk = memDisk;
                memDisk = NULL;
                shouldRetry = false;
                break;

            default:
                state = -1;
                break;
        }
        if (state < 0) {
            break;
        }

        if (disk) {
            err = boot_from_disk(disk, shouldRetry, bscr, &fs);

            Object_Release(disk);
            disk = NULL;
            
            if (err == EOK) {
                break;
            }
        }

        state++;
    }
    Object_Release(memDisk);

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
