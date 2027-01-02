// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef diskimage_h
#define diskimage_h

#include <stdbool.h>
#include <stdint.h>
#include <dd/dd.h>
#include <dd/dd_types.h>
#include <kpi/types.h>
#include <clap.h>


typedef enum di_slice_type {
    di_slice_type_empty,
    di_slice_type_sector,
    di_slice_type_track
} di_slice_type;

typedef enum di_addr_type {
    di_addr_type_lba,
    di_addr_type_chs
} di_addr_type;

typedef struct di_chs {
    size_t  cylinder;
    size_t  head;
    size_t  sector;
} di_chs_t;

typedef struct di_addr {
    di_addr_type    type;
    union {
        size_t      lba;
        di_chs_t    chs;
    }               u;
} di_addr_t;

typedef struct di_slice {
    di_slice_type   type;
    di_addr_t       start;
} di_slice_t;

typedef struct di_permissions_spec {
    fs_perms_t  p;
    bool        isValid;
} di_permissions_spec_t;

typedef struct di_owner_spec {
    uid_t   uid;
    gid_t   gid;
    bool    isValid;
} di_owner_spec_t;


extern int cmd_create(const char* _Nonnull dmgPath, const dd_disk_params_t* _Nonnull diskImageFormat, bool bOverrideExisting);
extern int cmd_geometry(const char* _Nonnull dmgPath);
extern int cmd_diff(const char* _Nonnull dmgPath1, const char* _Nonnull dmgPath2);
extern int cmd_get(const char* _Nonnull dmgPath, di_slice_t* _Nonnull slice, bool isHex);
extern int cmd_put(const char* _Nonnull dmgPath, di_slice_t* _Nonnull slice);

extern int cmd_format(const char* _Nonnull path, const char* _Nonnull fsType, const char* _Nonnull label, const char* _Nonnull bootBlockPath, fs_perms_t rootDirPerms, uid_t rootDirUid, gid_t rootDirGid, bool bQuick);
extern int cmd_info(const char* _Nonnull dmgPath);
extern int cmd_list(const char* _Nonnull dmgPath, bool printAll, const clap_string_array_t* _Nonnull paths);
extern int cmd_makedir(const char* _Nonnull dmgPath, bool shouldCreateParents, fs_perms_t dirPerms, uid_t uid, gid_t gid, const clap_string_array_t* _Nonnull paths);
extern int cmd_pull(const char* _Nonnull dmgPath, const clap_string_array_t* _Nonnull paths, bool bRecursive);
extern int cmd_push(const char* _Nonnull dmgPath, fs_perms_t fsperms, uid_t uid, gid_t gid, const clap_string_array_t* _Nonnull paths, bool bRecursive, bool isBootFile);
extern int cmd_delete(const char* _Nonnull dmgPath, bool bRecursive, const clap_string_array_t* _Nonnull paths);
extern int cmd_type(const char* _Nonnull dmgPath, const char* _Nonnull path, bool isHex, bool isRaw);

// Number of bytes per line in a hex dump
#define DI_HEX_COLUMNS  16

// Prints the contents of 'buf' to stdout as a hex dump. 'baseAddr' is the
// address of the first byte of 'buf' in the hex dump.
extern void di_print_hex_buffer(const uint8_t* _Nonnull buf, size_t bufSize, size_t baseAddr);

// Records the path of the file that caused a command to fail. Only the first
// recorded path is kept, so the innermost (most specific) path wins. main()
// includes it in the error message. Preserves errno.
extern void di_note_error_path(const char* _Nonnull path);

// Closes the disk image 'disk' at the end of a command that has changed it. 'r'
// is the result of the command: 0 on success and -1 with errno set on failure.
// The changes are written back to the disk image file 'dmgPath' only if the
// command succeeded. Returns the result that the command should return: -1 if the
// command or writing the disk image has failed and 0 otherwise. Keeps the errno
// of a command that has failed.
extern int di_commit_disk(dd_disk_t _Nonnull disk, const char* _Nonnull dmgPath, int r);

// Prints an error message and terminates the process with a failure status
_Noreturn extern void fatal(const char* _Nonnull fmt, ...);

extern int di_lba_from_disk_addr(size_t* _Nonnull pOutLba, const dd_disk_info_t* _Nonnull info, const di_addr_t* _Nonnull addr);
extern void di_chs_from_lba(di_chs_t* _Nonnull chs, const dd_disk_info_t* _Nonnull info, size_t lba);
extern int di_slice_extent(const dd_disk_info_t* _Nonnull info, const di_slice_t* _Nonnull slice, size_t* _Nonnull pOutLba, size_t* _Nonnull pOutSectorCount);

#define DI_BYTE_SIZE_BUFFER_SIZE    24
extern char* di_byte_size(uint64_t msize, char* buf);

#endif /* diskimage_h */
