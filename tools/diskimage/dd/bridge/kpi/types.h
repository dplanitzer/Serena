//
//  kpi/types.h
//  diskimage
//
//  Created by Dietmar Planitzer on 5/12/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#ifndef _DI_TYPES_H
#define _DI_TYPES_H 1

#include <stddef.h>
#include <kpi/_time.h>

#if defined(__APPLE__)
    #ifndef _SSIZE_T
    #define _SSIZE_T
    typedef ptrdiff_t ssize_t;
    #endif
#elif defined(__linux__) || defined(__GLIBC__)
    #ifndef __ssize_t_defined
    #define __ssize_t_defined
    typedef ptrdiff_t ssize_t;
    #endif
#elif defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) || defined(__DragonFly__)
    #ifndef _SSIZE_T_DECLARED
    #define _SSIZE_T_DECLARED
    typedef ptrdiff_t ssize_t;
    #endif
#elif defined(Win32)
#include <BaseTsd.h>
    typedef SSIZE_T ssize_t;
#else
    typedef ptrdiff_t ssize_t;
#endif


// Process and user related ids
typedef int             pid_t;
typedef unsigned int    uid_t;
typedef unsigned int    gid_t;
typedef unsigned int    vcpuid_t;
typedef unsigned int    did_t;
typedef unsigned int    id_t;


// Represents a logical block address, count and block size
typedef size_t  blkno_t;
typedef size_t  blkcnt_t;
typedef ssize_t blksize_t;

// Represents a logical sector address and count
typedef size_t  sno_t;
typedef size_t  scnt_t;


// The non-persistent, globally unique ID of a filesystem. This ID does not survive
// a system reboot. Id 0 represents a filesystem that does not exist.
typedef unsigned int    fsid_t;


// The persistent, filesystem unique ID of a filesystem inode. This ID is only
// unique with respect to the filesystem to which it belongs.
typedef unsigned int    ino_t;
typedef int             nlink_t;
typedef int             dev_t;
typedef long long       off_t;

typedef unsigned short  fs_ftype_t;
typedef unsigned short  fs_perms_t;
typedef int             fd_flags_t;


// Disk sector address based in cylinder, head, sector notation 
typedef struct chs {
    size_t  c;
    size_t  h;
    sno_t   s;
} chs_t;


// Time unit of the scheduler clock which increments monotonically and once per clock interrupt
#if defined(__LLP64__) || defined(__LP64__)
typedef long long   ticks_t;
#else
typedef long    ticks_t;
#endif

#endif /* _DI_TYPES_H */
