// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef DiskBlock_h
#define DiskBlock_h

#include <ext/queue.h>
#include <filesystem/FSBlock.h>
#include <kobj/Object.h>
#include <kpi/types.h>
#include <kpi/vcpu.h>


typedef enum DiskBlockOp {
    kDiskBlockOp_Idle = 0,
    kDiskBlockOp_Read = 1,
    kDiskBlockOp_Write = 2
} DiskBlockOp;


// General locking model:
// Management state is protected by the interlock
// Block data and error status is protected by the shared/exclusive lock
typedef struct DiskBlock {
    deque_node_t    hashNode;           // Protected by Interlock
    deque_node_t    lruNode;            // Protected by Interlock
    int             sessionId;          // Protected by Interlock. Address by which a block is identified in the cache
    blkno_t         lba;                // Protected by Interlock. Address by which a block is identified in the cache
    int             shareCount;         // Protected by Interlock
    vcpu_t _Nullable    exclusiveOwner; // Protected by Interlock. The vcpu that holds the content lock exclusively; NULL if not locked exclusively or if the lock is owned by an async I/O operation. Used to detect self-deadlocks
    int             useCount;           // Protected by Interlock. Number of _DiskCache_GetBlock() calls without a matching _DiskCache_PutBlock(). A block with useCount > 0 is never reused for another disk address
    struct __DiskBlockFlags {
        unsigned int    exclusive:1;    // Protected by Interlock
        unsigned int    hasData:1;      // Protected by Interlock
        unsigned int    isDirty:1;      // Protected by Interlock
        unsigned int    isPinned:1;     // Protected by INterlock
        unsigned int    op:2;           // Protected by Interlock
        unsigned int    async:1;        // Protected by Interlock
        unsigned int    ioError:8;      // Error of the most recent read or write. Read: shared lock; Modify: exclusive lock or I/O completion (block op owner)
        unsigned int    isUnreadable:1; // The most recent read failed because of this block and not because of another block in the same cluster. Read/Modify: like ioError
        unsigned int    isReplaced:1;   // Protected by Interlock. Block is mapped kMapBlock_Cleared or kMapBlock_Replace: its data no longer matches the disk or a pending write
        unsigned int    reserved:15;
    }               flags;
    uint8_t         data[];             // Read: shared lock; Modify: exclusive lock
} DiskBlock;


extern errno_t DiskBlock_Create(int sessionId, blkno_t lba, size_t blockSize, DiskBlockRef _Nullable * _Nonnull pOutSelf);
extern void DiskBlock_Destroy(DiskBlockRef _Nullable self);

#define DiskBlock_IsContentLocked(__self) \
    ((__self)->shareCount > 0 || (__self)->flags.exclusive)

#define DiskBlock_Hash(__self) \
    DiskBlock_HashKey((__self)->sessionId, (__self)->lba)

#define DiskBlock_IsEqual(__self, __other) \
    DiskBlock_IsEqualKey(__self, (__other)->sessionId, (__other)->lba)

#define DiskBlock_PurgeData(__self, __blockSize) \
do { \
    memset((__self)->data, 0, __blockSize); \
    (__self)->flags.hasData = 0; \
    (__self)->flags.isUnreadable = 0; \
} while (0)

#define DiskBlock_SetDiskAddress(__self, __sessionId, __lba) \
do { \
    (__self)->sessionId = __sessionId; \
    (__self)->lba = __lba; \
} while (0)


#define DiskBlock_HashKey(__sessionId, __lba) \
    (size_t)((size_t)(__sessionId) + (size_t)(__lba))

#define DiskBlock_IsEqualKey(__self, __sessionId, __lba) \
    (((__self)->sessionId == (__sessionId) && (__self)->lba == (__lba)) ? true : false)

#endif /* DiskBlock_h */
