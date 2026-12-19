//
//  SerenaFSPriv.h
//  kernel
//
//  Created by Dietmar Planitzer on 12/7/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#ifndef SerenaFSPriv_h
#define SerenaFSPriv_h

#include "SerenaFS.h"
#include "SfsAllocator.h"
#include "SfsDirectory.h"
#include "SfsFile.h"
#include <filesystem/FSUtilities.h>
#include <kpi/sefs_format.h>
#include <sched/mtx.h>


// SerenaFS Locking:
//
// allocationLock: implements atomic block allocation and deallocation
final_class_ivars(SerenaFS, Filesystem,
    uint8_t* _Nullable      emptyReadOnlyBlock;         // Used for zero-fill reads

    SfsAllocator            blockAllocator;
    
    size_t                  blockSize;
    uint32_t                blockShift;
    uint32_t                blockMask;
    size_t                  indirectBlockEntryCount;    // Number of block pointers in an indirect block (E)
    uint32_t                indirectShift;              // log2(E)
    uint64_t                indirectCapacity[kSFSIndirectBlockPointersCount];   // Number of file blocks mapped by bmap.indirect[i]: E^(i+1)
    off_t                   maxFileSize;                // Max size of a file in bytes. Determined by the block map tree and the size of sfs_bno_t

    mtx_t                   moveLock;                   // To make the move operation atomic

    struct {
        unsigned int    isAccessUpdateOnReadEnabled:1;  // true if updates to the access-date on read operations are enabled
        unsigned int    reserved:31;
    }                       mountFlags;                 // Flags that remain constant as long as the FS is mounted
);


extern errno_t SerenaFS_createNode(SerenaFSRef _Nonnull self, InodeRef _Nonnull _Locked pDir, const PathComponent* _Nonnull pName, sfs_insertion_hint_t* _Nullable pDirInsertionHint, uid_t uid, gid_t gid, fs_ftype_t ftype, fs_perms_t fsperms, InodeRef _Nullable * _Nonnull pOutNode);
extern errno_t SerenaFS_onAcquireNode(SerenaFSRef _Nonnull self, ino_t id, InodeRef _Nullable * _Nonnull pOutNode);
extern errno_t SerenaFS_onWritebackNode(SerenaFSRef _Nonnull self, InodeRef _Nonnull _Locked pNode);

extern errno_t SerenaFS_acquireNodeForName(SerenaFSRef _Nonnull self, InodeRef _Nonnull _Locked pDir, const PathComponent* _Nonnull pName, DirectoryEntryInsertionHint* _Nullable pDirInsHint, InodeRef _Nullable * _Nullable pOutNode);
extern errno_t SerenaFS_getNameOfNode(SerenaFSRef _Nonnull self, InodeRef _Nonnull _Locked pDir, ino_t id, MutablePathComponent* _Nonnull pName);

#endif /* SerenaFSPriv_h */
