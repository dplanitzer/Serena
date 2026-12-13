//
//  kpi/types.h
//  kpi
//
//  Created by Dietmar Planitzer on 5/12/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#ifndef _KPI_TYPES_H
#define _KPI_TYPES_H 1

#include <_cmndef.h>
#include <_off.h>
#include <_size.h>
#include <_ssize.h>
#include <kpi/_nanotime.h>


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


// Non-persistent, globally unique ID of a logical CPU.
typedef unsigned int    cpuid_t;


// The persistent, filesystem unique ID of a filesystem inode. This ID is only
// unique with respect to the filesystem to which it belongs.
#ifndef __INO_T_DEFINED
typedef size_t          ino_t;
#define __INO_T_DEFINED 1
#endif


typedef unsigned int    fs_ftype_t;
typedef unsigned int    fs_perms_t;
typedef int             fd_flags_t;
typedef int             nlink_t;


// Only exists for POSIX source code compatibility. Not used on Serena OS.
typedef int dev_t;


#if defined(__KERNEL__)

// Disk sector address based in cylinder, head, sector notation 
typedef struct chs {
    size_t  c;
    size_t  h;
    sno_t   s;
} chs_t;


// Time unit of the scheduler clock which increments monotonically and once per clock interrupt
#if defined(__LLP64__) || defined(__LP64__)
typedef unsigned long long  ticks_t;
#define TICKS_MAX   ULLONG_MAX
#else
typedef unsigned long   ticks_t;
#define TICKS_MAX   ULONG_MAX
#endif


// Function types
typedef void (*VoidFunc_0)(void);

#endif

#endif /* _KPI_TYPES_H */
