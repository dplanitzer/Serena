// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "destination.h"
#include <clap.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <serena/disk.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/process.h>


#define COPY_BUF_SIZE   8192

static char dst_path_buf[PATH_MAX];
static char copy_buf[COPY_BUF_SIZE];
static clap_string_array_t paths = {NULL, 0};

CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("copy <src_path ...> <dst_path>"),

    CLAP_REQUIRED_VARARG(&paths, "expected a path to an existing file")
);


// Writes all bytes in 'buf'. A write may be short, e.g. if the disk is full. The
// next write then returns the reason.
static int write_all(int fd, const char* _Nonnull buf, size_t nBytes)
{
    while (nBytes > 0) {
        const ssize_t nBytesWritten = fd_write(fd, buf, nBytes);

        if (nBytesWritten < 0) {
            return -1;
        }
        if (nBytesWritten == 0) {
            errno = EIO;
            return -1;
        }

        buf += nBytesWritten;
        nBytes -= nBytesWritten;
    }

    return 0;
}

// Reads until 'nBytes' have been read or the end of the file is reached. Returns
// the number of bytes read and -1 on an error.
static ssize_t read_all(int fd, char* _Nonnull buf, size_t nBytes)
{
    size_t nBytesRead = 0;

    while (nBytesRead < nBytes) {
        const ssize_t r = fd_read(fd, &buf[nBytesRead], nBytes - nBytesRead);

        if (r < 0) {
            return -1;
        }
        if (r == 0) {
            break;
        }
        nBytesRead += r;
    }

    return (ssize_t)nBytesRead;
}

// Copies everything from 'sfd' to 'dfd'. All writes are a multiple of 'blockSize'
// bytes. The last block is filled up with zeros if necessary.
static int copy_file_contents(int sfd, int dfd, size_t blockSize)
{
    const size_t chunkSize = COPY_BUF_SIZE - COPY_BUF_SIZE % blockSize;

    for (;;) {
        const ssize_t nBytesRead = read_all(sfd, copy_buf, chunkSize);
        if (nBytesRead <= 0) {
            return (int)nBytesRead;
        }

        size_t nBytesToWrite = nBytesRead;
        const size_t nExcessBytes = nBytesToWrite % blockSize;
        if (nExcessBytes > 0) {
            const size_t nPadBytes = blockSize - nExcessBytes;

            memset(&copy_buf[nBytesToWrite], 0, nPadBytes);
            nBytesToWrite += nPadBytes;
        }

        if (write_all(dfd, copy_buf, nBytesToWrite) != 0) {
            return -1;
        }
    }
}

// Writes the contents of the file to an existing device. The device node itself
// is never changed or removed.
static int copy_file_to_device(const char* _Nonnull src_path, const char* _Nonnull dst_path)
{
    int r = -1, dfd = -1;
    size_t blockSize = 1;
    disk_info_t info;

    const int sfd = fs_open(NULL, src_path, O_RDONLY);
    if (sfd != -1) {
        dfd = fs_open(NULL, dst_path, O_WRONLY);
    }

    if (dfd != -1) {
        // A disk can only be written in units of whole sectors. Devices that
        // aren't disks don't know this command
        if (fd_cntl(dfd, IOCMD_DISK_MEDIA, &info) == 0) {
            blockSize = info.sectorSize;
        }
        else if (errno != ENOTIOCTLCMD) {
            blockSize = 0;
        }

        if (blockSize > COPY_BUF_SIZE) {
            errno = ENOTSUP;
        }
        else if (blockSize > 0) {
            r = copy_file_contents(sfd, dfd, blockSize);
        }
    }

    const int saved_err = errno;
    if (dfd != -1) {
        fd_close(dfd);
    }
    if (sfd != -1) {
        fd_close(sfd);
    }
    errno = saved_err;

    return r;
}

static int copy_file(const char* _Nonnull src_path, const fs_attr_t* _Nonnull src_attr, const char* _Nonnull dst_path)
{
    int sfd = -1, dfd = -1;
    fs_perms_t fsperms = src_attr->permissions;

    // Need to ensure that the destination file has write permissions so that we
    // can actually copy the data
    fs_perms_add(fsperms, FS_CLS_USR, FS_PRM_W);


    sfd = fs_open(NULL, src_path, O_RDONLY);
    if (sfd >= 0) {
        dfd = fs_create_file(NULL, dst_path, O_WRONLY, fsperms);
    }

    if (sfd != -1 && dfd != -1) {
        if (copy_file_contents(sfd, dfd, 1) != 0) {
            const int saved_err = errno;

            //XXX a funlink() would be nice here...
            fs_remove(NULL, dst_path);
            fd_close(dfd);
            dfd = -1;
            errno = saved_err;
        }
    }


    // Remove the write rights from the destination if the source doesn't have
    // write rights
    if (dfd != -1 && !fs_perms_has(src_attr->permissions, FS_CLS_USR, FS_PRM_W)) {
        //XXX use fchmod() instead once it exists
        fs_setperms(NULL, dst_path, src_attr->permissions);
    }


    if (dfd != -1) {
        fd_close(dfd);
    }
    if (sfd != -1) {
        fd_close(sfd);
    }

    return (sfd != -1 && dfd != -1) ? 0 : -1;
}

// Copies the file 'src_path' to 'dst_path' or, if 'isDir' is true, to the directory
// 'dst_path'. Prints an error and returns -1 if this fails.
static int copy_obj(const char* _Nonnull cmd_name, const char* _Nonnull src_path, const char* _Nonnull dst_path, bool isDir)
{
    fs_attr_t src_attr, dst_attr;
    int r = -1;

    if (isDir) {
        if (destination_make_path(dst_path_buf, sizeof(dst_path_buf), dst_path, src_path) != 0) {
            goto out;
        }
        dst_path = dst_path_buf;
    }


    // Source must be a file for now
    if (fs_attr(NULL, src_path, &src_attr) != 0) {
        goto out;
    }
    if (src_attr.file_type != FS_FTYPE_REG) {
        errno = (src_attr.file_type == FS_FTYPE_DIR) ? EISDIR : EINVAL;
        goto out;
    }


    const bool hasDst = (fs_attr(NULL, dst_path, &dst_attr) == 0) ? true : false;

    if (hasDst && dst_attr.fsid == src_attr.fsid && dst_attr.ino == src_attr.ino) {
        // This would delete the contents of the file
        clap_error(cmd_name, "%s: source and destination are the same file", src_path);
        return -1;
    }

    if (hasDst && (dst_attr.file_type == FS_FTYPE_DEV || dst_attr.file_type == FS_FTYPE_TTY)) {
        // Write the raw contents of the file to the device or terminal
        r = copy_file_to_device(src_path, dst_path);
    }
    else if (hasDst && dst_attr.file_type != FS_FTYPE_REG) {
        errno = (dst_attr.file_type == FS_FTYPE_DIR) ? EISDIR : EINVAL;
    }
    else {
        r = copy_file(src_path, &src_attr, dst_path);
    }

out:
    if (r != 0) {
        clap_error(cmd_name, "%s: %s", src_path, strerror(errno));
    }
    return r;
}


int main(int argc, char* argv[])
{
    bool isDir, hasError = false;

    clap_parse(0, params, argc, argv);

    if (paths.count < 2) {
        clap_error(argv[0], "expected a path to the destination");
        return EXIT_FAILURE;
    }

    const size_t count = paths.count - 1;
    const char* dst_path = paths.strings[count];

    if (destination_check(argv[0], paths.strings, count, dst_path, &isDir) != 0) {
        return EXIT_FAILURE;
    }

    for (size_t i = 0; i < count; i++) {
        if (copy_obj(argv[0], paths.strings[i], dst_path, isDir) != 0) {
            hasError = true;
        }
    }

    return (hasError) ? EXIT_FAILURE : EXIT_SUCCESS;
}
