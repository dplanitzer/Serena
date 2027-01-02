// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include <driver/IOLib.h>
#include <driver/IORegistry.h>
#include <driver/disk/IODiskDriver.h>
#include <filemanager/FileHierarchy.h>
#include <filemanager/FilesystemManager.h>
#include <filesystem/DiskContainer.h>
#include <filesystem/serenafs/SerenaFS.h>
#include <kern/kalloc.h>
#include <kern/kernlib.h>
#include <kern/log.h>
#include <kpi/fd.h>
#include <kpi/file.h>
#include <kpi/uid.h>
#include <process/kerneld.h>
#include <sched/vcpu.h>
#include "boot.h"
#include "boot_screen.h"

#ifdef BOOT_FROM_ROM
IOCATS_DEF(g_ram_cats, IODISK_RAMDISK);
IOCATS_DEF(g_rom_cats, IODISK_ROMDISK);
#endif
IOCATS_DEF(g_fd_cats,  IODISK_FLOPPY);

// Max number of floppy drives that we consider for booting
#define MAX_BOOT_FLOPPY_DRIVES  4


#ifdef BOOT_FROM_ROM
// Finds a RAM or ROM disk to boot from and returns a strong reference to the
// driver if found; NULL otherwise.
static IODiskDriverRef _Nullable get_boot_mem_driver(void)
{
    IODiskDriverRef drv = NULL;

    drv = (IODiskDriverRef) IORegistry_CopyBestMatchingDriver(gIORegistry, g_ram_cats);
    if (drv == NULL) {
        drv = (IODiskDriverRef) IORegistry_CopyBestMatchingDriver(gIORegistry, g_rom_cats);
    }

    return drv;
}
#endif

// Sorts floppy drivers by descending boot priority
static int comp_by_boot_pri(const void* _Nonnull p0, const void* _Nonnull p1)
{
    const int pri0 = IODiskDriver_GetBootPriority(*(IODiskDriverRef const *)p0);
    const int pri1 = IODiskDriver_GetBootPriority(*(IODiskDriverRef const *)p1);

    if (pri0 < pri1) return 1;
    if (pri0 > pri1) return -1;
    return 0;
}

// Checks whether we can boot from the filesystem 'fs'. This is the case if it
// contains systemd. Returns EOK if so and a suitable error otherwise (e.g. ENOENT
// if the disk is just a data disk).
static errno_t check_bootable(FilesystemRef _Nonnull fs)
{
    decl_try_err();
    FileHierarchyRef fh = NULL;
    ResolvedPath rp;

    err = FileHierarchy_Create(fs, &fh);
    if (err != EOK) {
        return err;
    }

    InodeRef rootDir = FileHierarchy_AcquireRootDirectory(fh);
    err = FileHierarchy_AcquireNodeForPath(fh, kPathResolution_Target, SYSTEMD_PATH, rootDir, rootDir, UID_ROOT, GID_ROOT, &rp);
    ResolvedPath_Deinit(&rp);
    Inode_Relinquish(rootDir);
    Object_Release(fh);

    return err;
}

// Starts the filesystem on 'disk' if we can boot from it. SerenaFS is the only FS
// we support at this time for booting. Returns a strong reference to the filesystem.
static errno_t start_boot_fs(IODiskDriverRef _Nonnull disk, FilesystemRef _Nullable * _Nonnull pOutFs)
{
    decl_try_err();
    FSContainerRef fsContainer = NULL;
    FilesystemRef fs = NULL;
    bool isRegistered = false;

    try(DiskContainer_Create(disk, O_RDWR, &fsContainer));
    try(SerenaFS_Create(fsContainer, (SerenaFSRef*)&fs));

    try(FilesystemManager_RegisterFilesystem(gFilesystemManager, fs));
    isRegistered = true;
    try(Filesystem_Start(fs, ""));
    try(check_bootable(fs));

    Object_Release(fsContainer);
    *pOutFs = fs;
    return EOK;

catch:
    Object_Release(fsContainer);

    if (isRegistered) {
        // Fails with ENXIO if the filesystem was never started, which is fine
        (void)Filesystem_Stop(fs, false);
        (void)FilesystemManager_DeregisterFilesystem(gFilesystemManager, fs);
    }
    Object_Release(fs);

    *pOutFs = NULL;
    return err;
}

// Returns true if 'disk' holds a disk with an id that is different from
// '*diskId' and updates '*diskId' to the id of that disk. Returns false if
// there's no disk, the disk is the one we've already seen, or the drive can not
// be opened right now.
static bool has_new_disk(IODiskDriverRef _Nonnull disk, uint32_t* _Nonnull diskId)
{
    disk_info_t info;
    bool r = false;

    if (IODriver_Open(disk, O_RDWR) == EOK) {
        // Opening the drive has sensed the disk
        if (IODiskDriver_GetDiskInfo(disk, &info) == EOK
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
// 'diskIds' holds the id of the disk we tried last for each drive. Returns a strong
// reference to the filesystem on success and NULL otherwise.
static FilesystemRef _Nullable boot_from_floppies(IODiskDriverRef _Nonnull * _Nullable drives, size_t count, uint32_t* _Nonnull diskIds)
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

// Locates the boot device and creates the boot filesystem. Returns a strong
// reference to the filesystem or NULL if no boot device/filesystem can be found.
// The boot device is chosen like this:
// 1. a bootable floppy disk that is in a drive at boot time (drives in order of
//    descending boot priority). A disk without systemd is not bootable
// Only if the kernel was started from ROM:
// 2. the ROM/RAM disk, if one exists
// 3. wait until a bootable floppy disk is inserted into any floppy drive. A
//    disk that failed to mount is not tried again until it has been replaced
FilesystemRef _Nullable create_boot_filesystem(bt_screen_t* _Nonnull bscr)
{
    IOIterator iter;
    bool hasIter = false;
    IODiskDriverRef* drives = NULL;
    size_t count = 0;
    uint32_t diskIds[MAX_BOOT_FLOPPY_DRIVES];
    FilesystemRef fs = NULL;

    if (IORegistry_CopyMatchingDrivers(gIORegistry, g_fd_cats, &iter) == EOK) {
        hasIter = true;
        drives = (IODiskDriverRef*)iter.drivers;
        count = (iter.count < MAX_BOOT_FLOPPY_DRIVES) ? iter.count : MAX_BOOT_FLOPPY_DRIVES;

        // Sort by descending boot priority
        qsort(drives, iter.count, sizeof(IODiskDriverRef), comp_by_boot_pri);
    }
    for (size_t i = 0; i < MAX_BOOT_FLOPPY_DRIVES; i++) {
        diskIds[i] = 0;
    }


    // A floppy disk that is in a drive at boot time
    fs = boot_from_floppies(drives, count, diskIds);


#ifdef BOOT_FROM_ROM
    // The ROM/RAM disk
    if (fs == NULL) {
        IODiskDriverRef memDisk = get_boot_mem_driver();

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
#endif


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

#ifdef BOOT_FROM_ROM
    auto_discover_boot_rd();
#endif

    fs = create_boot_filesystem(bscr);
    if (fs == NULL) {
        fatal("No boot device found");
        /* NOT REACHED */
    }

    // The file hierarchy and the filesystem manager hold their own references
    try(FileHierarchy_Create(fs, &fh));
    Object_Release(fs);
    return fh;

catch:
    fatal("Unable to boot: %d", err);
    /* NOT REACHED */
}
