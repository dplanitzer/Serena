// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "dd.h"
#include "dd_priv.h"
#include <filemanager/FileHierarchy.h>
#include <filesystem/serenafs/SerenaFS.h>
#include <filesystem/serenafs/SfsDirectory.h>
#include <filesystem/serenafs/SfsRegularFile.h>
#include <handler/InodeHandler.h>
#include <handler/Handler.h>
#include <kern/kernlib.h>
#include <errno.h>


void dd_init(void)
{
    static bool g_has_inited_classes;

    if (g_has_inited_classes) {
        return;
    }

    _RegisterClass(class(Any));
    _RegisterClass(class(Object));
    _RegisterClass(class(FSContainer));
    _RegisterClass(class(RamContainer));
    _RegisterClass(class(Filesystem));
    _RegisterClass(class(SerenaFS));
    _RegisterClass(class(Inode));
    _RegisterClass(class(SfsFile));
    _RegisterClass(class(SfsDirectory));
    _RegisterClass(class(SfsRegularFile));
    _RegisterClass(class(Handler));
    _RegisterClass(class(InodeHandler));
    _RegisterClass(class(FileHierarchy));

    g_has_inited_classes = true;
}


int dd_path_kind(dd_disk_t disk, const char *path)
{
    fs_attr_t attr;
    errno_t err = FSOperation_GetAttributes(&disk->fsop, path, &attr);

    if (err != EOK) {
        if (err == ENOENT) {
            return DD_KIND_NONE;
        }
        errno = err;
        return DD_KIND_ERROR;
    }

    return (attr.file_type == FS_FTYPE_DIR) ? DD_KIND_DIRECTORY : DD_KIND_OTHER;
}

int dd_makedir(dd_disk_t disk, const char *path, fs_perms_t perms)
{
    const errno_t err = FSOperation_CreateDirectory(&disk->fsop, path, perms);
    
    if (err == EOK) {
        return 0;
    }
    else {
        errno = err;
        return -1;
    }
}

int dd_remove(dd_disk_t disk, const char *path)
{
    const errno_t err = FSOperation_Unlink(&disk->fsop, path, __FS_ULNK_ANY);

    if (err == EOK) {
        return 0;
    }
    else {
        errno = err;
        return -1;
    }
}

int dd_chown(dd_disk_t disk, const char *path, uid_t uid, gid_t gid)
{
    const errno_t err = FSOperation_SetFileOwner(&disk->fsop, path, uid, gid);

    if (err == EOK) {
        return 0;
    }
    else {
        errno = err;
        return -1;
    }
}

int dd_chperm(dd_disk_t disk, const char *path, fs_perms_t perms)
{
    const errno_t err = FSOperation_SetFilePermissions(&disk->fsop, path, perms);

    if (err == EOK) {
        return 0;
    }
    else {
        errno = err;
        return -1;
    }
}

int dd_attr(dd_disk_t disk, const char *path, fs_attr_t *attr)
{
    const errno_t err = FSOperation_GetAttributes(&disk->fsop, path, attr);

    if (err == EOK) {
        return 0;
    } 
    else {
        errno = err;
        return -1;
    }
}


dd_fd_t dd_open(dd_disk_t disk, const char *path, int flags)
{
    HandlerRef hnd;
    fd_flags_t oflags = 0;

    switch (flags & DDO_ACCMODE) {
        case DDO_RDONLY:    oflags |= O_RDONLY; break;
        case DDO_WRONLY:    oflags |= O_WRONLY; break;
        case DDO_RDWR:      oflags |= O_RDWR; break;
    }
    if ((flags & DDO_TRUNC) == DDO_TRUNC) {
        oflags |= O_TRUNC;
    }

    const errno_t err = FSOperation_OpenFile(&disk->fsop, path, oflags, &hnd);
    if (err == EOK) {
        return hnd;
    }
    else {
        errno = err;
        return NULL;
    }
}

dd_fd_t dd_create(dd_disk_t disk, const char *path, int flags, fs_perms_t perms)
{
    HandlerRef hnd;
    fd_flags_t oflags = 0;

    switch (flags & DDO_ACCMODE) {
        case DDO_RDONLY:    oflags |= O_RDONLY; break;
        case DDO_WRONLY:    oflags |= O_WRONLY; break;
        case DDO_RDWR:      oflags |= O_RDWR; break;
    }

    const errno_t err = FSOperation_CreateFile(&disk->fsop, path, oflags, perms, &hnd);
    if (err == EOK) {
        return hnd;
    }
    else {
        errno = err;
        return NULL;
    }
}

int dd_close(dd_fd_t fd)
{
    if (fd) {
        Object_Release((HandlerRef)fd);
    }

    return 0;
}

ssize_t dd_read(dd_fd_t fd, void *buf, size_t count)
{
    ssize_t nBytesRead = 0;
    const errno_t err = Handler_Read((HandlerRef)fd, 0, buf, count, &nBytesRead);

    if (err == EOK) {
        return nBytesRead;
    }
    else {
        errno = err;
        return -1;
    }
}

ssize_t dd_write(dd_fd_t fd, const void *buf, size_t count)
{
    ssize_t nBytesWritten = 0;
    const errno_t err = Handler_Write((HandlerRef)fd, 0, buf, count, &nBytesWritten);

    if (err == EOK) {
        return nBytesWritten;
    }
    else {
        errno = err;
        return -1;
    }
}

ssize_t dd_write_all(dd_fd_t fd, const void *buf, size_t count)
{
    const char *ptr = (const char *)buf;
    size_t nTotalWritten = 0;

    while (nTotalWritten < count) {
        const ssize_t n = dd_write(fd, &ptr[nTotalWritten], count - nTotalWritten);
        
        if (n < 0) {
            return -1;
        }
        if (n == 0) {
            // No progress and no error: don't silently write a short file
            errno = EIO;
            return -1;
        }
        nTotalWritten += (size_t)n;
    }

    return (ssize_t)nTotalWritten;
}

int dd_preallocate(dd_fd_t fd, off_t size, int flags)
{
    InodeRef ip = InodeHandler_GetInode(fd);

    Inode_Lock(ip);
    const errno_t err = Inode_Preallocate(ip, size, flags);
    Inode_Unlock(ip);

    if (err == EOK) {
        return 0;
    }
    else {
        errno = err;
        return -1;
    }
}
