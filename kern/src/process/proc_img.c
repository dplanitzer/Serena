// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "proc_img.h"
#include "ProcessPriv.h"
#include "ldr_gemdos.h"
#include "ldr_script.h"
#include <stdint.h>
#include <ext/math.h>
#include <ext/string.h>
#include <filemanager/FSOperation.h>
#include <handler/InodeHandler.h>
#include <kei/kei.h>
#include <kern/kalloc.h>
#include <kpi/fd.h>
#include <kpi/syslimits.h>
#include <machine/cpu.h>


typedef struct ctx_table {
    ssize_t                     tb_strings_size;    // Size of arg_strings in terms of bytes. Includes the trailing '\0'
    char* _Nonnull              tb_strings;         // Consecutive list of NUL-terminated process argument strings. End is marked by an empty string  
    size_t                      tbc;                // Number of command line arguments passed to the process. Argv[0] holds the path to the process through which it was started
    char* _Nullable * _Nonnull  tbv;                // Pointer to the base of the command line arguments table. Last entry is NULL
} ctx_table_t;

static void _proc_img_close_file(proc_img_t* _Nonnull pimg);


typedef errno_t (*ldr_func_t)(proc_img_t* _Nonnull pimg);
#define LDR_COUNT 2

static const ldr_func_t ldr_table[LDR_COUNT] = {
    ldr_script_load,
    ldr_gemdos_load
};


// Returns the number of entries in the NULL-terminated pointer vector 'vec'.
// 'vec' may be NULL, which counts as an empty vector.
static errno_t _get_vector_count(const char* _Nullable const * _Nullable vec, size_t* _Nonnull pOutCount)
{
    size_t count = 0;

    if (vec) {
        while (vec[count]) {
            // Every entry takes up at least 1 byte (its NUL)
            if (count >= _ARG_MAX) {
                return E2BIG;
            }
            count++;
        }
    }

    *pOutCount = count;
    return EOK;
}

// Calculates the size of the string array that will be used to store the 'argv'
// strings. This includes the NUL marking the end of each string and the final
// NUL entry that marks the end of the string array. Note this is not the argv[]
// vector that points to the string. This is a separate thing. 'max_bytes' is
// the maximum number of string bytes (incl. NULs) that the table may use.
// 'tb' must be a kernel copy of the pointer vector because we read it twice.
static errno_t _get_table_size(const char* const _Nullable tb[], ssize_t max_bytes, ctx_table_t* _Nonnull ctb)
{
    ssize_t nbytes = 0;
    size_t count = 0;

    while (tb[count]) {
        const char* p = tb[count];
        const ssize_t slen = strnlen_s(p, _ARG_STRLEN_MAX);
        const ssize_t entry_size = slen + 1;

        if (p[slen] != '\0' || (nbytes + entry_size) > max_bytes) {
            return E2BIG;
        }

        nbytes += entry_size;
        count++;
    }
    ctb->tbc = count;
    ctb->tb_strings_size = nbytes + 1;   // +1 is for the empty string ('\0') that marks the end of the string array

    return EOK;
}

// Copies the strings of 'tb' into the string array of 'ctb' and builds the
// vector that points to them. The strings may live in user space memory and
// another vcpu of the calling process could change them after we've measured
// them. So we never copy more bytes than _get_table_size() measured and we fail
// with E2BIG if a string got longer. 'tb_strings_size' is updated to the actual
// size in case a string got shorter.
static errno_t _copyin_table(const char* const _Nullable tb[], ctx_table_t* _Nonnull ctb)
{
    char** dst_tbv = ctb->tbv;
    char* p = ctb->tb_strings;
    // End of the space for the strings. The last byte is reserved for the empty
    // string that marks the end of the string array
    const char* ep = ctb->tb_strings + ctb->tb_strings_size - 1;

    for (size_t i = 0; i < ctb->tbc; i++) {
        const char* src = tb[i];

        dst_tbv[i] = p;
        for (;;) {
            if (p >= ep) {
                return E2BIG;
            }

            const char ch = *src++;
            *p++ = ch;
            if (ch == '\0') {
                break;
            }
        }
    }
    *p++ = '\0';
    dst_tbv[ctb->tbc] = NULL;
    ctb->tb_strings_size = p - ctb->tb_strings;

    return EOK;
}

static void _copyin_aux_array(proc_aux_entry_t* _Nonnull aux, void* _Nonnull exec_hdr)
{
    aux[0].type = AT_EXEC_HDR;
    aux[0].u.p = exec_hdr;

    aux[1].type = AT_KEI;
    aux[1].u.p = gKeiTable;
    
    aux[2].type = AT_END;
    aux[2].u.p = NULL;
}

static errno_t _build_ctx(proc_img_t* _Nonnull pimg, const char* _Nullable argv[], const char* _Nullable env[])
{
    decl_try_err();
    static const char* null_sptr[1] = {NULL};

    if (argv == NULL) {
        argv = null_sptr;
    }
    if (env == NULL) {
        env = null_sptr;
    }


    // Build the proc_ctx_t region. Data is laid out like this to ensure proper
    // alignment:
    // proc_ctx_t, argv_table, envv_table, aux_array, arg_strings, env_strings
    //
    // Layout of the aux entries:
    // exec_hdr, kei_ptr, aux_end
    ctx_table_t dst_argv;
    ctx_table_t dst_env;
    proc_aux_entry_t* aux_array;

    // _ARG_MAX limits the arguments and the environment together
    try(_get_table_size(argv, _ARG_MAX, &dst_argv));
    try(_get_table_size(env, _ARG_MAX - (dst_argv.tb_strings_size - 1), &dst_env));

#define AUX_ENTRY_COUNT 3
    proc_ctx_t* pctx = NULL;
    const size_t argv_size = sizeof(char*) * (dst_argv.tbc + 1);
    const size_t envv_size = sizeof(char*) * (dst_env.tbc + 1);
    const size_t aux_size = sizeof(proc_aux_entry_t) * AUX_ENTRY_COUNT;
    const size_t pure_ctx_rgn_size = sizeof(proc_ctx_t) + argv_size + envv_size + aux_size + dst_argv.tb_strings_size + dst_env.tb_strings_size;
    const size_t ctx_rgn_size = __Ceil_PowerOf2(pure_ctx_rgn_size, CPU_PAGE_SIZE);

    try(AddressSpace_Allocate(&pimg->as, ctx_rgn_size, (void**)&pctx));

    dst_argv.tbv = (char**)((char*)pctx + sizeof(proc_ctx_t));
    dst_env.tbv = (char**)((char*)dst_argv.tbv + argv_size);
    aux_array = (proc_aux_entry_t*)((char*)dst_env.tbv + envv_size);
    dst_argv.tb_strings = (char*)aux_array + aux_size;
    dst_env.tb_strings = dst_argv.tb_strings + dst_argv.tb_strings_size;

    try(_copyin_table(argv, &dst_argv));
    try(_copyin_table(env, &dst_env));
    _copyin_aux_array(aux_array, pimg->base);

    pctx->argc = dst_argv.tbc;
    pctx->argv = dst_argv.tbv;
    pctx->envc = dst_env.tbc;
    pctx->envv = dst_env.tbv;
    pctx->aux = aux_array;

    pimg->ctx_base = pctx;
    pimg->arg_size = dst_argv.tb_strings_size;
    pimg->arg_strings = dst_argv.tb_strings;
    pimg->env_size = dst_env.tb_strings_size;
    pimg->env_strings = dst_env.tb_strings;

catch:
    return err;
}

// Initializes a new process image by loading the executable file and building
// up the initial memory map.
errno_t proc_img_create(FSOperationRef _Nonnull fsop, bool hasWdOverride, const char* _Nonnull path, const char* _Nullable argv[], const char* _Nullable env[], proc_img_t* _Nullable * _Nonnull pOutImg)
{
    decl_try_err();
    proc_img_t* pimg = NULL;
    size_t argc = 0;
    size_t envc = 0;

    try(_get_vector_count(argv, &argc));
    try(_get_vector_count(env, &envc));

    // argv_buf holds 2 slots for proc_img_replace_arg0(), a copy of argv and a
    // NULL terminator. Reserve at least one argv slot because
    // proc_img_replace_arg0() replaces argv[0] even if argv is empty and the
    // NULL terminator has to survive this. A copy of env and its NULL
    // terminator follow.
    // We copy the pointer vectors because they may live in user space memory and
    // another vcpu of the calling process could change them while we work with
    // them. Note that all slots that we don't assign below are NULL.
    const size_t argv_slot_count = 2 + __max(argc, 1) + 1;
    const size_t argv_buf_count = argv_slot_count + envc + 1;
    const size_t img_size = sizeof(struct proc_img) + sizeof(const char*) * argv_buf_count;

    try(kalloc_cleared(img_size, (void**)&pimg));

    pimg->orig_path = path;
    pimg->fsop = fsop;
    pimg->has_wd_override = hasWdOverride;

    AddressSpace_Init(&pimg->as);

    for (size_t i = 0; i < argc; i++) {
        pimg->argv_buf[2 + i] = argv[i];
    }
    for (size_t i = 0; i < envc; i++) {
        pimg->argv_buf[argv_slot_count + i] = env[i];
    }
    pimg->orig_argv = &pimg->argv_buf[2];
    pimg->orig_env = &pimg->argv_buf[argv_slot_count];

catch:
    *pOutImg = pimg;

    return err;
}

void proc_img_destroy(proc_img_t* _Nullable pimg)
{
    if (pimg) {
        _proc_img_close_file(pimg);
        AddressSpace_Deinit(&pimg->as);
        kfree(pimg->script_path);
        kfree(pimg->exec_path);
        kfree(pimg);
    }
}

errno_t proc_img_replace_arg0(proc_img_t* _Nonnull pimg, const char* _Nonnull interp, const char* _Nullable interp_arg, const char* _Nonnull script_path)
{
    if (pimg->orig_argv != &pimg->argv_buf[2]) {
        // already replaced arg0
        return EINVAL;
    }

    if (interp_arg) {
        pimg->argv_buf[0] = interp;
        pimg->argv_buf[1] = interp_arg;
        pimg->argv_buf[2] = script_path;
        pimg->orig_argv = &pimg->argv_buf[0];
    }
    else {
        pimg->argv_buf[1] = interp;
        pimg->argv_buf[2] = script_path;
        pimg->orig_argv = &pimg->argv_buf[1];
    }

    return EOK;
}

// Returns a copy of 'path' that is an absolute path. A relative path is relative
// to the working directory of 'fsop'. The path isn't normalized: it may contain
// '.' and '..' components. The caller has to free the path.
static errno_t _copy_absolute_path(FSOperationRef _Nonnull fsop, const char* _Nonnull path, char* _Nullable * _Nonnull pOutPath)
{
    decl_try_err();
    char* wdPath = NULL;
    char* buf = NULL;
    size_t wdLen = 0;

    if (*path != '/') {
        try(kalloc(PATH_MAX, (void**)&wdPath));
        try(FSOperation_GetWorkingDirectoryPath(fsop, wdPath, PATH_MAX));

        // The path of the root directory already ends in a '/'
        wdLen = strlen(wdPath);
        if (wdLen > 0 && wdPath[wdLen - 1] == '/') {
            wdLen--;
        }
        wdPath[wdLen++] = '/';
    }

    const size_t pathLen = strlen(path);
    if (wdLen + pathLen + 1 > PATH_MAX) {
        throw(ENAMETOOLONG);
    }

    // 'path' may be stored in user space memory and change at any time. Don't
    // rely on its NUL
    try(kalloc(wdLen + pathLen + 1, (void**)&buf));
    if (wdLen > 0) {
        memcpy(buf, wdPath, wdLen);
    }
    memcpy(&buf[wdLen], path, pathLen);
    buf[wdLen + pathLen] = '\0';

catch:
    kfree(wdPath);
    *pOutPath = buf;

    return err;
}

errno_t proc_img_get_script_path(proc_img_t* _Nonnull pimg, const char* _Nullable * _Nonnull pOutPath)
{
    decl_try_err();

    *pOutPath = NULL;

    if (!pimg->has_wd_override || *pimg->orig_path == '/') {
        *pOutPath = pimg->orig_path;
        return EOK;
    }


    if (pimg->script_path == NULL) {
        err = _copy_absolute_path(pimg->fsop, pimg->orig_path, &pimg->script_path);
    }
    *pOutPath = pimg->script_path;

    return err;
}

errno_t proc_img_open_file(proc_img_t* _Nonnull pimg, const char* _Nonnull path)
{
    decl_try_err();

    _proc_img_close_file(pimg);
    pimg->orig_path = path;


    try(FSOperation_OpenFile(pimg->fsop, pimg->orig_path, O_RDONLY | O_EXONLY, &pimg->file));
    try(Handler_GetAttributes(pimg->file, &pimg->file_attr));

    // Do some basic file validation
    if (pimg->file_attr.file_type != FS_FTYPE_REG) {
        throw(EACCESS);
    }
    if (pimg->file_attr.size < 2) {
        throw(ENOEXEC);
    }
    else if (pimg->file_attr.size > SIZE_MAX) {
        throw(ENOMEM);
    }


    // Read the file prefix and leave the seek position at the end of the prefix.
    err = Handler_Read(pimg->file, 0, pimg->prefix_buf, PROC_IMG_PREFIX_SIZE, &pimg->prefix_length);

catch:
    if (err != EOK) {
        _proc_img_close_file(pimg);
    }

    return err;
}

static void _proc_img_close_file(proc_img_t* _Nonnull pimg)
{
    Object_Release(pimg->file);
    pimg->file = NULL;
}

errno_t proc_img_load(proc_img_t* _Nonnull pimg)
{
    decl_try_err();
    int ldr_idx = 0;

    // Open the original executable file
    try(proc_img_open_file(pimg, pimg->orig_path));


    // Find a loader that can handle the file type and let it do its magic
    while (ldr_idx < LDR_COUNT) {
        ldr_func_t loader = ldr_table[ldr_idx];

        err = loader(pimg);
        if (err == EOK || err != ENOEXEC || (err == ENOEXEC && ldr_idx == LDR_COUNT-1)) {
            break;
        }

        // try next loader
        ldr_idx++;
    }


    // Create the proc context
    if (err == EOK) {
        err = _build_ctx(pimg, pimg->orig_argv, pimg->orig_env);
    }


    // Create the user stack of the main vcpu
    if (err == EOK) {
        err = _proc_alloc_user_stack(&pimg->as, PROC_DEFAULT_USER_STACK_SIZE, &pimg->main_stack);
    }


    // Remember which file we've loaded. Not being able to find out the path of the
    // working directory is not a reason to fail
    if (err == EOK && _copy_absolute_path(pimg->fsop, pimg->orig_path, &pimg->exec_path) == ENOMEM) {
        err = ENOMEM;
    }

catch:
    _proc_img_close_file(pimg);

    return err;
}
