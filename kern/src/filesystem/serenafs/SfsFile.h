// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef SfsFile_h
#define SfsFile_h

#include <kern/errno.h>
#include <filesystem/FSBlock.h>
#include <filesystem/Inode.h>
#include <kpi/sefs_format.h>


extern sfs_itype_t SfsITypeFromFileType(fs_ftype_t ftype);
extern fs_ftype_t SfsFileTypeFromIType(sfs_itype_t itype);

#define SfsPermissionsFromFsPerms(__fsperms) \
((__fsperms) & 0777)

#define SfsFsPermsFromPermissions(__perm) \
((__perm) & 0777)


typedef struct SfsFileBlock {
    FSBlock     b;
    blkno_t     lba;
    bool        wasAlloced;
    bool        isZeroFill;
} SfsFileBlock;


open_class(SfsFile, Inode,
    sfs_bmap_t  bmap;
);
open_class_funcs(SfsFile, Inode,
);


extern errno_t SfsFile_Create(Class* _Nonnull pClass, SerenaFSRef _Nonnull fs, ino_t inid, const sfs_inode_t* _Nonnull ip, InodeRef _Nullable * _Nonnull pOutNode);
extern void SfsFile_Serialize(InodeRef _Nonnull _Locked pNode, sfs_inode_t* _Nonnull ip);

extern void SfsFile_ConvertOffset(SfsFileRef _Nonnull _Locked self, off_t offset, sfs_bno_t* _Nonnull pOutFba, ssize_t* _Nonnull pOutFbaOffset);

extern errno_t SfsFile_MapBlock(SfsFileRef _Nonnull _Locked self, sfs_bno_t fba, MapBlock mode, SfsFileBlock* _Nonnull blk);
extern errno_t SfsFile_UnmapBlock(SfsFileRef _Nonnull _Locked self, SfsFileBlock* _Nonnull blk, WriteBlock mode);

// Allocates the blocks for the first 'size' bytes of the file. They are next to
// each other on the disk. The indirect blocks are stored somewhere else. The
// blocks are cleared and the file size doesn't change. Fails with EINVAL if the
// file already has blocks. Nothing is allocated on failure.
extern errno_t SfsFile_AllocateContiguous(SfsFileRef _Nonnull _Locked self, off_t size);

extern bool SfsFile_Trim(SfsFileRef _Nonnull _Locked self, off_t newLength);

#define SfsFile_GetIType(__self) \
(SfsITypeFromFileType(Inode_GetFileType(__self)))

#define SfsFile_GetPermissions(__self) \
(SfsPermissionsFromFsPerms(Inode_GetPermissions(__self)))

#endif /* SfsFile_h */
