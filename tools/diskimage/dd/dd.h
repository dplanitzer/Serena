// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef DD_H
#define DD_H

#include <dd/dd_types.h>
#include <dd/dd_path.h>
#include <dd/dd_dir.h>
#include <dd/dd_rdir.h>
#include <kpi/attr.h>
#include <kpi/types.h>


// Initialization
extern void dd_init(void);


// Raw disk images
extern dd_disk_t dd_open_disk(const char* path, int flags, const dd_disk_params_t* params);
extern int dd_close_disk(dd_disk_t disk, int flags);

extern void dd_wipe_disk(dd_disk_t disk);
extern int dd_format_disk(dd_disk_t disk, const char* fsType, const char* label, fs_perms_t rootDirPerms, uid_t rootDirUid, gid_t rootDirGid, int flags);

// Writes an Amiga boot block to the boot area of a formatted disk image. 'data' is
// the contents of the boot block file. A boot block that is smaller than the boot
// area is padded with zeros. Calculates the checksum. Fails with EINVAL if 'data'
// is not an Amiga boot block.
extern int dd_write_boot_block(dd_disk_t disk, const void* data, size_t size);

// Makes the file 'fd' the kernel that the boot block loads: stores the location
// and the size of the file in the boot record and updates the checksum. Fails with
// EINVAL if the disk has no Serena boot block, if the file is empty or if the file
// is not stored contiguously. See dd_preallocate().
extern int dd_set_boot_file(dd_disk_t disk, dd_fd_t fd);

extern int dd_map_block(dd_disk_t disk, blkno_t lba, int mode, dd_block_t* blk);
extern int dd_unmap_block(dd_disk_t disk, dd_block_t* blk, int mode);

extern void dd_disk_info(dd_disk_t disk, dd_disk_info_t* info);


// Working with a filesystem
extern int dd_mount(dd_disk_t disk);
// Stops the filesystem, which writes its pending changes to the disk image
// container. Returns -1 and sets errno if the filesystem could not be stopped
// cleanly.
extern int dd_unmount(dd_disk_t disk);

// Returns information about the mounted filesystem. Fails with ENODEV if no
// filesystem is mounted.
extern int dd_fs_info(dd_disk_t disk, dd_fs_info_t* info);

// Returns the label of the mounted filesystem. Fails with ERANGE if the label
// doesn't fit in 'buf' and with ENODEV if no filesystem is mounted.
extern int dd_label(dd_disk_t disk, char* buf, size_t bufSize);

extern int dd_path_kind(dd_disk_t disk, const char *path);

extern int dd_makedir(dd_disk_t disk, const char *path, fs_perms_t perms);
extern int dd_remove(dd_disk_t disk, const char *path);

extern int dd_chown(dd_disk_t disk, const char *path, uid_t uid, gid_t gid);
extern int dd_chperm(dd_disk_t disk, const char *path, fs_perms_t perms);
extern int dd_attr(dd_disk_t disk, const char *path, fs_attr_t *attr);

extern dd_fd_t dd_open(dd_disk_t disk, const char *path, int flags);
extern dd_fd_t dd_create(dd_disk_t disk, const char *path, int flags, fs_perms_t perms);
// Releases the file descriptor. The file is closed when the last reference to
// it is dropped, which can not fail. Always returns 0.
extern int dd_close(dd_fd_t fd);

extern ssize_t dd_read(dd_fd_t fd, void *buf, size_t count);
extern ssize_t dd_write(dd_fd_t fd, const void *buf, size_t count);
extern ssize_t dd_write_all(dd_fd_t fd, const void *buf, size_t count);

// Allocates the blocks for the first 'size' bytes of an empty file. 'flags' is
// FD_ALLOC_CONTIGUOUS. The file size doesn't change.
extern int dd_preallocate(dd_fd_t fd, off_t size, int flags);

#endif /* DD_H */
