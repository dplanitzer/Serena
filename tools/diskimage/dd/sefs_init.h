//
//  sefs_init.h
//  diskimage
//
//  Created by Dietmar Planitzer on 4/16/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#ifndef sefs_init_h
#define sefs_init_h

#include <stdint.h>
#include <ext/nanotime.h>
#include <kpi/file.h>
#include <kpi/types.h>


// Writes a block to the disk. Returns 0 on success and -1 with errno set on failure.
typedef int (*sefs_block_write_t)(intptr_t fd, const void* _Nonnull buf, blkno_t blockAddr, size_t blockSize);


// Initializes the given disk drive with an instance of SerenaFS with an empty root
// directory on it. 'user' and 'permissions' are the user and permissions that
// should be assigned to the root directory. Returns 0 on success and -1 with errno
// set on failure.
extern int sefs_init(intptr_t fd, sefs_block_write_t _Nonnull bwFunc, blkcnt_t blockCount, size_t blockSize, const nanotime_t* creatTime, uid_t uid, gid_t gid, fs_perms_t permissions, const char* _Nonnull label);

#endif /* sefs_init_h */
