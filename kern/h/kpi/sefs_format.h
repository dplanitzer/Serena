// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#ifndef _KPI_SEFS_FORMAT_H
#define _KPI_SEFS_FORMAT_H

#include <stdint.h>
#include <kpi/syslimits.h>


//
// Serena FS Volume Format
//

// Meaning of 'reserved' bytes:
// * Ignore on read
// * Set to 0 when formatting
// * Do not modify on write (preserve whatever values the reserved bytes have)

typedef uint32_t sfs_bno_t;     // logical block number
typedef uint16_t sfs_itype_t;   // inode (file) type
typedef uint16_t sfs_perm_t;    // inode (file) permissions


// sfs_itype_t inode types
enum {
    kSFSInode_RegularFile = 'R',
    kSFSInode_Directory = 'D'
};

// sfs_perm_t fields:
// 0..2: OTHER
// 3..5: GROUP
// 6..8: SUPERUSER
// Per field meaning of bits:
// 0: X
// 1: W
// 2: R

enum {
    kSFSMaxFilenameLength = 27,
    kSFSMaxVolumeLabelLength = 48,
    kSFSVolumeIdLength = 16,
    kSFSDirectBlockPointersCount = 108,
    kSFSIndirectBlockPointersCount = 4,     // single, double, triple and quadruple indirect
};

enum {
    kSFSSignature_SerenaFS = 0x53654653,        // 'SeFS'
    kSFSSignature_Inode = 0x6e6f6465,           // 'node'
};

// Semantic FS version. Encoded in a 32bit integer as:
// xx_MA_MI_PA
// where MA is the major version, MI the minor and PA the patch version. Each
// version field occupies exactly one byte and each sub-version field is treated
// as a unsigned binary encoded number.
enum {
    kSFSVersion_v0_1 = 0x00000100,              // v0.1.0
    kSFSVersion_v0_2 = 0x00000200,              // v0.2.0: block map type + 4 level indirect block map + directory type + volume id
    kSFSVersion_v0_3 = 0x00000300,              // v0.3.0: boot area at the start of the volume
    kSFSVersion_v1_0 = 0x00010000,              // v1.0.0
    kSFSVersion_Current = kSFSVersion_v0_3,     // Version to use for formatting a new disk
};

enum {
    kSFSVolume_BootAreaBno = 0,
    kSFSVolume_BootAreaBlockCount = 2,
    kSFSVolume_HeaderBno = 2,
    kSFSVolume_MinBlockSize = 512,
    kSFSBlockSize = 512,            // Block size of a SerenaFS volume. The kernel accesses volumes through its disk cache which uses this block size. Volumes must be formatted with it
    kSFSVolume_MinBlockCount = 6,   // Need space for at least 2 boot area blocks + 1 volume header block + 1 allocation bitmap block + 1 root dir inode + 1 root dir content block
};

#define kSFSLimit_LinkMax NLINK_MAX         /* Max number of hard links to a directory/file */
#define kSFSLimit_FileSizeMax INT64_MAX     /* Permissible max size of a file in terms of bytes */


//
// Boot Area
//
// The first two blocks of every volume are set aside for the boot block of the
// platform. The filesystem marks them as allocated and otherwise ignores them.
// All bytes of the boot area are 0 if the volume is not bootable.
//
// Note that all block addresses in the filesystem are relative to the start of
// the volume. So the boot area of a volume that is stored in a disk partition is
// at the start of the partition.


//
// Volume Header
//
// The volume header is stored in the block right after the boot area. It stores
// data to identify the filesystem type and version and to locate the root
// directory and other files needed to manage the filesystem.

enum {
    kSFSVolAttrib_ReadOnly = 1,         // If set then the volume is (software) write protected. A volume is R/W-able if it is neither software nor hardware read-only
    kSFSVolAttrib_IsConsistent = 2,     // Start() must clear this bit on the disk and onUnmount must set it on disk as the last write operation. If this bit is cleared on mount then the FS state on disk should be considered inconsistent
};

// Defines how the directories of a volume are stored. The only type that exists
// right now is kSFSDirectory_Distributed.
//
// kSFSDirectory_Distributed:
// Every directory is stored in its own file. See 'Directory File' below. The
// directory tree is distributed over all the directory files on the volume.
enum {
    kSFSDirectory_Distributed = 0,
};

typedef struct sfs_datetime {
    uint32_t    tv_sec;     // Seconds since 00:00:00 UTC Jan 1st, 1970
    uint32_t    tv_nsec;    // 0..<1billion
} sfs_datetime_t;


typedef struct sfs_vol_header {
    uint32_t        signature;                  // kSFSSignature_SerenaFS
    uint32_t        version;
    uint32_t        attributes;

    sfs_datetime_t  creationTime;               // Date/time when the disk was formatted to create the FS
    sfs_datetime_t  modificationTime;           // Date/time when the most recent modification to the FS happened
    
    uint32_t        volBlockSize;               // Volume block size (currently always == disk block size)
    uint32_t        volBlockCount;              // Size of the volume in terms of volume blocks
    uint32_t        allocBitmapByteSize;        // Size of allocation bitmap in bytes

    sfs_bno_t       lbaRootDir;                 // LBA of the root directory Inode
    sfs_bno_t       lbaAllocBitmap;             // LBA of the first block of the allocation bitmap area

    uint8_t         labelLength;
    char            label[kSFSMaxVolumeLabelLength];    // Volume label string

    uint8_t         dirType;                    // kSFSDirectory_XXX
    uint8_t         reserved[2];
    uint8_t         volumeId[kSFSVolumeIdLength];       // Unique id of the volume. A version 4 UUID stored in RFC 9562 byte order (most significant byte first). All bytes are 0 (nil UUID) if the volume has no id
    // All bytes from here to the end of the block are reserved
} sfs_vol_header_t;


//
// Allocation Bitmap
//
// The allocation bitmap is stored in a sequential set of blocks. There is no
// inode for an allocation bitmap. Each bit in a block corresponds to a block
// on the disk. The LBA of the on-disk block is used to address its corresponding
// bit like this:
//    byteOffset = lba / 8
//    bitInByte  = 7 - (lba % 8)
//    blockNo    = byteOffset / kBlockSize
// The number of blocks needed for the allocation bitmap is calculated like
// this:
//    blockCount = ((lbaCount + 7) / 8 + (BlockSize - 1)) / BlockSize
// 0 means that the block is available and 1 means that it is allocated.
// All blocks on the disk including the boot area, the volume header block and the
// allocation bitmap itself are covered by the allocation bitmap.


//
// Block Map
//
// The block map of a file maps a file block address (fba) to the LBA of the
// disk block that stores the content of that file block. The 'bmapType' field
// in the inode defines how the block map is stored. The only type that exists
// right now is kSFSBlockMap_Tree.
//
// kSFSBlockMap_Tree:
// The block map is a Unix style tree of block pointers. The first
// kSFSDirectBlockPointersCount file blocks are mapped by the direct block
// pointers in the inode. The following file blocks are mapped by indirect
// blocks. An indirect block is a disk block that stores an array of
// blockSize / sizeof(sfs_bno_t) block pointers (E). 'indirect[0]' points to a
// single indirect block which maps the next E file blocks. 'indirect[1]' points
// to a double indirect block whose entries point to single indirect blocks.
// It maps the next E^2 file blocks. 'indirect[2]' (triple indirect) maps the
// next E^3 file blocks and 'indirect[3]' (quadruple indirect) the next E^4 file
// blocks. A block pointer of 0 means that the block doesn't exist. A file block
// that doesn't exist reads as all zeros. The max file size is limited by the
// size of the tree and the fact that an fba must fit in a sfs_bno_t.
//
// 512 byte blocks: E = 128; max file size ~129 GiB (108 + 128 + 128^2 + 128^3 + 128^4 blocks)

enum {
    kSFSBlockMap_Tree = 0,
};

typedef struct sfs_bmap {
    sfs_bno_t   direct[kSFSDirectBlockPointersCount];
    sfs_bno_t   indirect[kSFSIndirectBlockPointersCount];   // [0] single, [1] double, [2] triple, [3] quadruple indirect
} sfs_bmap_t;


//
// Inodes
//
// An inode occupies exactly 512 bytes. It is stored in its own disk block.
typedef struct sfs_inode {
    int64_t         size;
    sfs_datetime_t  accessTime;
    sfs_datetime_t  modificationTime;
    sfs_datetime_t  statusChangeTime;
    sfs_bno_t       id;                     // Id (lba) of this inode
    sfs_bno_t       pnid;                   // Id (lba) of the parent inode (directory)
    uint32_t        signature;              // kSFSSignature_Inode
    int32_t         linkCount;
    sfs_itype_t     type;
    sfs_perm_t      permissions;
    uint32_t        uid;
    uint32_t        gid;
    uint8_t         bmapType;               // kSFSBlockMap_XXX
    uint8_t         reserved[3];
    sfs_bmap_t      bmap;
} sfs_inode_t;


//
// Files
//
// A file consists of metadata and file content. The metadata is represented by
// a SFSInode which is stored in a separate block. The file contents is stored
// in a independent set of blocks.
//
// The inode id of a file is the LBA of the bloc that holds the inode data.


//
// Directory File
//
// A directory file is organized into pages. Each page corresponds exactly to a
// filesystem block. A page stores an array of sfs_dirent data structures.
//
// Internal directory organisation:
// [0] "."
// [1] ".."
// [2] userEntry0
// .
// [n] userEntryN-1
// This must be mod(SFSDiskBlockSize, SFSDirectoryEntrySize) == 0
// The number of entries in the directory file is fileLength / sizeof(sfs_dirent_t)
//
// File names are stored without a trailing NUL character since the length is
// explicitly stored in 'len'.
//
// The '.' and '..' entries of the root directory map to the root directory
// inode id.
typedef struct sfs_dirent {
    uint32_t    id;
    uint8_t     len;
    char        filename[kSFSMaxFilenameLength];    // if strlen(filename) < kSFSMaxFilenameLength
} sfs_dirent_t;

#endif /* _KPI_SEFS_FORMAT_H */
