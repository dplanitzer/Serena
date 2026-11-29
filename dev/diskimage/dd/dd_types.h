//
//  dd_types.h
//  diskimage
//
//  Created by Dietmar Planitzer on 11/24/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef DD_TYPES_H
#define DD_TYPES_H

#include <stddef.h>


// Disk image with a filesystem
typedef struct dd_fs *dd_fs_t;

// Raw disk image
typedef void *dd_disk_t;

// Disk image file descriptor (this one is a pointer)
typedef void* dd_fd_t;


enum {
    DD_FORMAT_AMIGA_DD,
    DD_FORMAT_AMIGA_HD,
    DD_FORMAT_SERENA
};

typedef struct dd_disk_params {
    const char*     name;
    int             format;
    size_t          blockSize;
    size_t          blocksPerDisk;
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


// What a path refers to
enum {
    DD_KIND_ERROR = -1,     /* it couldn't be determined; errno is set */
    DD_KIND_NONE = 0,       /* nothing */
    DD_KIND_DIRECTORY = 1,
    DD_KIND_OTHER = 2       /* a file or anything else that isn't a directory */
};

// dd_open() flags
#define DD_RDONLY   0
#define DD_WRONLY   1
#define DD_RW       (DD_RDONLY | DD_WRONLY)
#define DD_TRUNC    2

// dd_unmount() flags
#define DD_USYNC    1

// dd_create_disk() flags
#define DD_OVERRIDE_EXISTING    1

// dd_format_disk() flags
#define DD_QUICK_FORMAT 1

#endif /* DD_TYPES_H */
