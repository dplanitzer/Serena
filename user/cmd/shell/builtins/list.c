// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "Args.h"
#include "Utilities.h"
#include <errno.h>
#include <flowterm.h>
#include <stdbool.h>
#include <time.h>
#include <ext/math.h>
#include <ext/stdlib.h>
#include <ext/stdio.h>
#include <ext/string.h>
#include <serena/dir.h>
#include <serena/file.h>
#include <serena/process.h>


// Buffer used for various conversions
#define BUF_SIZE    32

// Max length of a permission string
#define PERMISSIONS_STRING_LENGTH  11

typedef struct list_ctx {
    FILE*   out;

    int     cur_year;
    int     cur_month;

    // Column widths
    int     nlink_w;
    int     uid_w;
    int     gid_w;
    int     size_w;

    bool    print_all;
    bool    colorize;

    char    buf[BUF_SIZE];
    char    path_buf[PATH_MAX];
} list_ctx_t;

typedef int (*dir_iter_t)(list_ctx_t* _Nonnull ctx, const char* _Nonnull dirPath, const char* _Nonnull entryName);


static void file_permissions_to_text(fs_perms_t fsperms, char* _Nonnull buf)
{
    if ((fsperms & FS_PRM_R) == FS_PRM_R) {
        buf[0] = 'r';
    }
    if ((fsperms & FS_PRM_W) == FS_PRM_W) {
        buf[1] = 'w';
    }
    if ((fsperms & FS_PRM_X) == FS_PRM_X) {
        buf[2] = 'x';
    }
}

static int format_inode(list_ctx_t* _Nonnull ctx, const char* _Nonnull path, const char* _Nonnull entryName)
{
    fs_attr_t attr;
    
    if (fs_attr(NULL, path, &attr) != 0) {
        return -1;
    }
    
    itoa(attr.nlink, ctx->buf, 10);
    ctx->nlink_w = __max(ctx->nlink_w, strlen(ctx->buf));
    itoa(attr.uid, ctx->buf, 10);
    ctx->uid_w = __max(ctx->uid_w, strlen(ctx->buf));
    itoa(attr.gid, ctx->buf, 10);
    ctx->gid_w = __max(ctx->gid_w, strlen(ctx->buf));
    lltoa(attr.size, ctx->buf, 10);
    ctx->size_w = __max(ctx->size_w, strlen(ctx->buf));

    return 0;
}

// Returns true if the given date is less than 12 months old. The time is shown
// for such a date; the year otherwise.
static bool is_recent_date(list_ctx_t* _Nonnull ctx, const struct tm* _Nonnull tm)
{
    return (tm->tm_year == ctx->cur_year || (tm->tm_year == ctx->cur_year - 1 && tm->tm_mon > ctx->cur_month)) ? true : false;
}

static void print_filename(list_ctx_t* _Nonnull ctx, const char* _Nonnull filename, const fs_attr_t* _Nonnull attr)
{
    if (ctx->colorize) {
        const ft_color_t* clr;

        switch (attr->file_type) {
            case FS_FTYPE_DEV:  clr = &ft_ansi_yellow;  break;
            case FS_FTYPE_DIR:  clr = &ft_ansi_cyan;    break;
            case FS_FTYPE_FIFO: clr = &ft_ansi_yellow;  break;
            case FS_FTYPE_LNK:  clr = &ft_ansi_magenta; break;

            default:
                if ((attr->permissions & FS_ANY_X) != 0) {
                    clr = &ft_ansi_green;
                } else {
                    clr = &ft_ansi_white;
                }
                break;
        }

        ft_fgcolor(clr);
    }

    fputs(filename, ctx->out);
    
    if (ctx->colorize) {
        ft_resetstyle();
    }
}

static int print_inode(list_ctx_t* _Nonnull ctx, const char* _Nonnull path, const char* _Nonnull entryName)
{
    fs_attr_t attr;
    struct tm date;
    char tc;

    if (fs_attr(NULL, path, &attr) != 0) {
        return -1;
    }
    
    switch (attr.file_type) {
        case FS_FTYPE_DEV:  tc = 'h'; break;
        case FS_FTYPE_DIR:  tc = 'd'; break;
        case FS_FTYPE_FIFO: tc = 'p'; break;
        case FS_FTYPE_LNK:  tc = 'l'; break;
        default:            tc = '-'; break;
    }
    ctx->buf[0] = tc;

    for (int i = 1; i < PERMISSIONS_STRING_LENGTH; i++) {
        ctx->buf[i] = '-';
    }

    file_permissions_to_text(fs_perms_get(attr.permissions, FS_CLS_USR), &ctx->buf[1]);
    file_permissions_to_text(fs_perms_get(attr.permissions, FS_CLS_GRP), &ctx->buf[4]);
    file_permissions_to_text(fs_perms_get(attr.permissions, FS_CLS_OTH), &ctx->buf[7]);
    ctx->buf[PERMISSIONS_STRING_LENGTH - 1] = '\0';

    localtime_r(&attr.mod_time.tv_sec, &date);
        
    fiprintf(ctx->out, "%s %*d  %*u %*u  %*lld  ",
        ctx->buf,
        ctx->nlink_w, attr.nlink,
        ctx->uid_w, attr.uid,
        ctx->gid_w, attr.gid,
        ctx->size_w, attr.size);

    // Both formats produce the same number of characters
    const char* dateFormat = (is_recent_date(ctx, &date)) ? "%b %e %H:%M" : "%b %e  %Y";
    strftime(ctx->buf, sizeof(ctx->buf), dateFormat, &date);
    fiprintf(ctx->out, "%s  ", ctx->buf);

    print_filename(ctx, entryName, &attr);
    fputc('\n', ctx->out);

    return 0;
}


// Stores 'dir/fileName' in 'path_buf'. Returns -1 and sets errno to
// ENAMETOOLONG if the result doesn't fit.
static int concat_path(list_ctx_t* _Nonnull ctx, const char* _Nonnull dir, const char* _Nonnull fileName)
{
    const size_t dirLen = strlen(dir);
    const size_t fileNameLen = strlen(fileName);

    if (dirLen + 1 + fileNameLen + 1 > sizeof(ctx->path_buf)) {
        errno = ENAMETOOLONG;
        return -1;
    }

    strcat_x(strcat_x(strcpy_x(ctx->path_buf, dir), "/"), fileName);
    return 0;
}

static int format_dir_entry(list_ctx_t* _Nonnull ctx, const char* _Nonnull dirPath, const char* _Nonnull entryName)
{
    if (concat_path(ctx, dirPath, entryName) != 0) {
        return -1;
    }

    return format_inode(ctx, ctx->path_buf, entryName);
}

static int print_dir_entry(list_ctx_t* _Nonnull ctx, const char* _Nonnull dirPath, const char* _Nonnull entryName)
{
    if (concat_path(ctx, dirPath, entryName) != 0) {
        return -1;
    }

    return print_inode(ctx, ctx->path_buf, entryName);
}

static int iterate_dir(list_ctx_t* _Nonnull ctx, dir_t _Nonnull dir, const char* _Nonnull path, dir_iter_t _Nonnull cb)
{
    const dir_entry_t* dep;
    int r;

    while ((r = dir_next(dir, &dep)) == 0) {
        if (ctx->print_all || dep->name[0] != '.') {
            if (cb(ctx, path, dep->name) != 0) {
                return -1;
            }
        }
    }

    return (r < 0) ? -1 : 0;
}

static int list_dir(list_ctx_t* _Nonnull ctx, const char* _Nonnull path)
{
    dir_t dir = fs_open_directory(NULL, path);
    int r = -1;

    if (dir) {
        r = iterate_dir(ctx, dir, path, format_dir_entry);

        if (r == 0) {
            dir_rewind(dir);
            r = iterate_dir(ctx, dir, path, print_dir_entry);
        }

        const int saved = errno;
        dir_close(dir);
        errno = saved;
    }

    return r;
}

static int list_file(list_ctx_t* _Nonnull ctx, const char* _Nonnull path)
{
    if (format_inode(ctx, path, path) != 0) {
        return -1;
    }

    return print_inode(ctx, path, path);
}

static int list_path(list_ctx_t* _Nonnull ctx, const char* _Nonnull path)
{
    fs_attr_t attr;

    if (fs_attr(NULL, path, &attr) != 0) {
        return -1;
    }

    return (attr.file_type == FS_FTYPE_DIR) ? list_dir(ctx, path) : list_file(ctx, path);
}


////////////////////////////////////////////////////////////////////////////////

typedef struct args {
    bool        isAll;
    arg_list_t  paths;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("list [-a | --all] [path ...]"),

    ARG_BOOL('a', "all", isAll, "Print entries starting with a '.'"),
    ARG_VARARG_STRINGS(paths)
);


int cmd_list(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};
    struct tm date;

    if (!Frame_ParseArgs(vm, f, params, &args)) {
        return 0;
    }

    // Too big for the stack
    list_ctx_t* ctx = calloc(1, sizeof(list_ctx_t));
    const size_t count = (args.paths.count > 0) ? args.paths.count : 1;
    const time_t now = time(NULL);

    localtime_r(&now, &date);
    ctx->cur_year = date.tm_year;
    ctx->cur_month = date.tm_mon;
    ctx->print_all = args.isAll;
    ctx->colorize = (vm->out == termout) ? true : false;
    ctx->out = vm->out;

    for (size_t i = 0; i < count; i++) {
        const char* path = (args.paths.count > 0) ? Value_GetCharacters(&args.paths.values[i]) : ".";

        if (count > 1) {
            fiprintf(ctx->out, "%s:\n", path);
        }

        // Every listing gets its own column widths
        ctx->nlink_w = 0;
        ctx->uid_w = 0;
        ctx->gid_w = 0;
        ctx->size_w = 0;

        if (list_path(ctx, path) != 0) {
            print_error(f->name, path, errno);
            f->status = EXIT_FAILURE;
        }

        if (i < (count - 1)) {
            fputc('\n', ctx->out);
        }
    }

    free(ctx);
    return 0;
}
