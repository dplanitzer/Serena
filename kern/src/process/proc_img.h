// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _PROC_IMG_H_
#define _PROC_IMG_H_

#include <kpi/attr.h>
#include <kpi/process.h>
#include <stdbool.h>
#include <sched/stack.h>
#include <vm/AddressSpace.h>

#define PROC_IMG_PREFIX_SIZE    127


// Executable image builder
typedef struct proc_img {
    const char* _Nonnull                orig_path;    // original executable path
    const char* _Nullable * _Nonnull    orig_argv;    // original argv (points initially to argv_buf[2])
    const char* _Nullable * _Nonnull    orig_env;     // original environment (points to the copy in argv_buf)

    FSOperationRef _Nonnull             fsop;
    bool                                has_wd_override;    // true if the working directory of 'fsop' is not the current working directory of the process
    char* _Nullable                     script_path;        // Absolute script path. Only allocated if needed (see proc_img_get_script_path())
    char* _Nullable                     exec_path;          // Absolute path of the executable file that was loaded. This is the interpreter if the original file is a script. NULL if the path of the working directory is not available. Set by proc_img_load()
    HandlerRef _Nonnull               file;
    fs_attr_t                           file_attr;
    size_t                              prefix_length;  // true length of the file prefix (number of bytes actually read in)

    AddressSpace                        as;
    stk_t                               main_stack;     // User stack of the main vcpu. Allocated from 'as'
    void* _Nullable                     base;
    void* _Nullable                     entry_point;
    char* _Nullable                     txt_base;       // Address at which the first byte of the text segment was loaded
    size_t                              arg_size;       // Size of arg_strings in terms of bytes. Includes the trailing '\0'
    char* _Nonnull                      arg_strings;    // Consecutive list of NUL-terminated process argument strings. End is marked by an empty string  
    size_t                              env_size;       // Size of env_strings in terms of bytes. Includes the trailing '\0'
    char* _Nonnull                      env_strings;    // Consecutive list of NUL-terminated process environment strings. End is marked by an empty string
    proc_ctx_t* _Nullable               ctx_base;

    int                                 nesting_level;  // How often we've done a ldr_script indirection (currently limited to 1)
    
    char                                prefix_buf[PROC_IMG_PREFIX_SIZE + 1];   // proc_img_load() reads PROC_IMG_PREFIX_SIZE bytes and provides space for an extra byte that can be set to '\0' when needed
    char                                interp_buf[PROC_IMG_PREFIX_SIZE + 1];   // Script interpreter path and optional argument (both NUL-terminated). The prefix buffer is overwritten when the interpreter is opened
    const char* _Nullable               argv_buf[];     // 2 extra slots for arg0 override + a copy of the original argv (at least 1 slot) + NULL terminator + a copy of the original env + NULL terminator
} proc_img_t;


// 'hasWdOverride' should be true if the working directory of 'fsop' is not the
// current working directory of the process that will execute the image.
extern errno_t proc_img_create(FSOperationRef _Nonnull fsop, bool hasWdOverride, const char* _Nonnull path, const char* _Nullable argv[], const char* _Nullable env[], proc_img_t* _Nullable * _Nonnull pOutImg);
extern void proc_img_destroy(proc_img_t* _Nullable pimg);

// Replaces the current argv[0] entry with the given interpreter path, optional
// interpreter argument and the original executable file path.
// NOTE: the passed in string pointers have to point to either the interpreter
// buffer contents or the path returned by proc_img_get_script_path().
// They must not point into the prefix buffer because it is overwritten when the
// next file is opened.
extern errno_t proc_img_replace_arg0(proc_img_t* _Nonnull pimg, const char* _Nonnull interp, const char* _Nullable interp_arg, const char* _Nonnull script_path);

// Returns the path that a script interpreter should use to open the current
// executable file. This is the original path unless it is relative to a working
// directory override. The interpreter doesn't know about the override and thus
// gets an absolute path in this case. The path is valid until the image is
// destroyed.
extern errno_t proc_img_get_script_path(proc_img_t* _Nonnull pimg, const char* _Nullable * _Nonnull pOutPath);

// Opens the executable file at 'path' and makes it the current file.
extern errno_t proc_img_open_file(proc_img_t* _Nonnull pimg, const char* _Nonnull path);

// Loads an executable from the given executable file.
extern errno_t proc_img_load(proc_img_t* _Nonnull pimg);

#endif /* _PROC_IMG_H_ */
