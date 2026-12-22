// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef DD_TYPES_H
#define DD_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>


// Disk image
typedef struct dd_disk *dd_disk_t;

// Disk image file descriptor (this one is a pointer)
typedef void* dd_fd_t;


enum {
    DD_FORMAT_AMIGA_DD,
    DD_FORMAT_AMIGA_HD,
    DD_FORMAT_SERENA
};

typedef struct dd_disk_params {
    int     format;
    size_t  blockSize;
    size_t  blocksPerDisk;
} dd_disk_params_t;


typedef struct dd_disk_info {
    int         format;
    
    // Disk geometry
    size_t      cylindersPerDisk;
    size_t      headsPerCylinder;
    size_t      sectorsPerTrack;
    size_t      bytesPerSector;

    // Physical media as stored in the disk image file
    size_t      physicalOffset;     // Offset from disk image file start to where the actual medium is stored
    size_t      physicalSize;       // Size in bytes, of the medium inside the disk image file
} dd_disk_info_t;


// Information about the filesystem on a disk image
typedef struct dd_fs_info {
    size_t      blockSize;          // Size of a filesystem block in bytes
    size_t      blockCount;         // Capacity of the filesystem in terms of blocks
    size_t      usedBlockCount;     // Number of blocks that are in use
    bool        isReadOnly;         // The filesystem or the disk image is write protected
    char        type[12];           // Filesystem type
} dd_fs_info_t;

// Size of a buffer that can hold every volume label including the trailing NUL
#define DD_LABEL_BUFFER_SIZE    64


// What a path refers to
enum {
    DD_KIND_ERROR = -1,     /* it couldn't be determined; errno is set */
    DD_KIND_NONE = 0,       /* nothing */
    DD_KIND_DIRECTORY = 1,
    DD_KIND_OTHER = 2       /* a file or anything else that isn't a directory */
};

// dd_open_disk(), dd_open(), dd_create() flags
#define DDO_RDONLY  0
#define DDO_WRONLY  1
#define DDO_RDWR    2
#define DDO_ACCMODE (DDO_RDONLY | DDO_WRONLY | DDO_RDWR)
#define DDO_CREAT   4
#define DDO_EXCL    8
#define DDO_TRUNC   16

#define DDO_MOUNT   32  // dd_open_disk()
#define DDC_SYNC    1   // dd_close_disk()

#define DDF_QUICK   1   // dd_format_disk()


// dd_map_block()
#define DDM_RDONLY  0
#define DDM_UPDATE  1
#define DDM_REPLACE 2
#define DDM_CLEAR   3

// dd_unmap_block()
#define DDU_NONE    0
#define DDU_SYNC    1

typedef struct dd_block {
    intptr_t    token;
    uint8_t*    data;
} dd_block_t;

#endif /* DD_TYPES_H */
