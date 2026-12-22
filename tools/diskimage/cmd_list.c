// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "diskimage.h"
#include <dd/dd.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <kpi/fs_perms.h>


// Buffer used for various conversions
#define BUF_SIZE    32

// Max length of a permission string
#define PERMISSIONS_STRING_LENGTH  11


typedef struct list_ctx {
    dd_disk_t _Nonnull  disk;

    int                 linkCountWidth;
    int                 uidWidth;
    int                 gidWidth;
    int                 sizeWidth;

    struct Flags {
        unsigned int printAll:1;
        unsigned int reserved:31;
    }                   flags;

    char                buf[BUF_SIZE];
    char                pathbuf[DD_PATH_MAX];
} list_ctx_t;


typedef int (*dir_iter_t)(list_ctx_t* _Nonnull self, const char* _Nonnull dirPath, const char* _Nonnull entryName);

static int  g_cur_year;
static int  g_cur_month;


static void file_permissions_to_text(fs_perms_t perms, char* _Nonnull buf)
{
    if ((perms & FS_PRM_R) == FS_PRM_R) {
        buf[0] = 'r';
    }
    if ((perms & FS_PRM_W) == FS_PRM_W) {
        buf[1] = 'w';
    }
    if ((perms & FS_PRM_X) == FS_PRM_X) {
        buf[2] = 'x';
    }
}

// Returns 'width' or the width of the formatted value, whichever is larger
static int max_width(int width, int valueWidth)
{
    return (valueWidth > width) ? valueWidth : width;
}

// Returns the number of characters that "%llu" produces for 'val'. Computed by
// hand since this file is compiled with _ANSI_SOURCE, which hides snprintf()
// on some hosts.
static int ull_width(unsigned long long val)
{
    int width = 1;

    while (val >= 10ull) {
        val /= 10ull;
        width++;
    }
    return width;
}

// Returns the number of characters that "%lld" produces for 'val'
static int ll_width(long long val)
{
    // 0 - val in unsigned arithmetic also works for LLONG_MIN
    return (val < 0ll) ? 1 + ull_width(0ull - (unsigned long long)val) : ull_width((unsigned long long)val);
}

// The attribute values are explicitly converted to the types that the format
// strings expect since the host's attribute types may differ from Serena's
static int format_inode(list_ctx_t* _Nonnull self, const char* _Nonnull path, const char* _Nonnull entryName)
{
    fs_attr_t attr;

    if (dd_attr(self->disk, path, &attr) < 0) {
        return -1;
    }
    
    self->linkCountWidth = max_width(self->linkCountWidth, ll_width((long long)attr.nlink));
    self->uidWidth = max_width(self->uidWidth, ull_width((unsigned long long)attr.uid));
    self->gidWidth = max_width(self->gidWidth, ull_width((unsigned long long)attr.gid));
    self->sizeWidth = max_width(self->sizeWidth, ll_width((long long)attr.size));

    return 0;
}

// Returns true if the given date is less than 12 months old. The time is shown
// for such a date; the year otherwise.
static bool is_recent_date(const struct tm* _Nonnull tm)
{
    return (tm->tm_year == g_cur_year || (tm->tm_year == g_cur_year - 1 && tm->tm_mon > g_cur_month)) ? true : false;
}

static void print_filename(const char* _Nonnull filename, const fs_attr_t* _Nonnull attr)
{
    #if 0
    if (colorize) {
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
        #endif

    fputs(filename, stdout);
    
//    if (colorize) {
//        ft_resetstyle();
//    }
}

static int print_inode(list_ctx_t* _Nonnull self, const char* _Nonnull path, const char* _Nonnull entryName)
{
    fs_attr_t attr;
    char tc;

    if (dd_attr(self->disk, path, &attr) < 0) {
        return -1;
    }


    switch (attr.file_type) {
        case FS_FTYPE_DEV:  tc = 'h'; break;
        case FS_FTYPE_DIR:  tc = 'd'; break;
        case FS_FTYPE_FIFO: tc = 'p'; break;
        case FS_FTYPE_LNK:  tc = 'l'; break;
        default:            tc = '-'; break;
    }
    self->buf[0] = tc;

    for (int i = 1; i < PERMISSIONS_STRING_LENGTH; i++) {
        self->buf[i] = '-';
    }

    file_permissions_to_text(fs_perms_get(attr.permissions, FS_CLS_USR), &self->buf[1]);
    file_permissions_to_text(fs_perms_get(attr.permissions, FS_CLS_GRP), &self->buf[4]);
    file_permissions_to_text(fs_perms_get(attr.permissions, FS_CLS_OTH), &self->buf[7]);
    self->buf[PERMISSIONS_STRING_LENGTH - 1] = '\0';

    struct tm *date = localtime(&attr.mod_time.tv_sec);
        
    printf("%s %*d  %*u %*u  %*lld  ",
        self->buf,
        self->linkCountWidth, attr.nlink,
        self->uidWidth, attr.uid,
        self->gidWidth, attr.gid,
        self->sizeWidth, attr.size);

    // Both formats produce the same number of characters
    const char* dateFormat = (is_recent_date(date)) ? "%b %e %H:%M" : "%b %e  %Y";
    strftime(self->buf, sizeof(self->buf), dateFormat, date);
    printf("%s  ", self->buf);

    print_filename(entryName, &attr);
    fputc('\n', stdout);

    return 0;
}


// Fails with ENAMETOOLONG if the combined path doesn't fit in 'pathbuf'
static int concat_path(list_ctx_t* _Nonnull self, const char* _Nonnull dir, const char* _Nonnull fileName)
{
    self->pathbuf[0] = '\0';
    if (dd_path_append(self->pathbuf, sizeof(self->pathbuf), dir) < 0
        || dd_path_append(self->pathbuf, sizeof(self->pathbuf), fileName) < 0) {
        return -1;
    }
    return 0;
}

static int format_dir_entry(list_ctx_t* _Nonnull self, const char* _Nonnull dirPath, const char* _Nonnull entryName)
{
    if (concat_path(self, dirPath, entryName) < 0) {
        return -1;
    }

    return format_inode(self, self->pathbuf, entryName);
}

static int print_dir_entry(list_ctx_t* _Nonnull self, const char* _Nonnull dirPath, const char* _Nonnull entryName)
{
    if (concat_path(self, dirPath, entryName) < 0) {
        return -1;
    }

    return print_inode(self, self->pathbuf, entryName);
}

static int iterate_dir(list_ctx_t* _Nonnull self, dd_dir_t _Nonnull dir, const char* _Nonnull path, dir_iter_t _Nonnull cb)
{
    errno = 0;

    for (;;) {
        const dir_entry_t* dep = dd_dirnext(dir);
        
        if (dep == NULL) {
            break;
        }

        if (self->flags.printAll || dep->name[0] != '.') {
            if (cb(self, path, dep->name) != 0) {
                break;
            }
        }
    }

    return (errno == 0) ? 0 : -1;
}

static int list_dir(list_ctx_t* _Nonnull self, const char* _Nonnull path)
{
    dd_dir_t dir = dd_opendir(self->disk, path);
    int r = -1;

    if (dir) {
        r = iterate_dir(self, dir, path, format_dir_entry);

        if (!r) {
            dd_rewinddir(dir);
            r = iterate_dir(self, dir, path, print_dir_entry);
        }
    
        dd_closedir(dir);
    }

    return r;
}

static int list_file(list_ctx_t* _Nonnull self, const char* _Nonnull path)
{
    if (!format_inode(self, path, path)) {
        print_inode(self, path, path);
        return 0;
    }

    return -1;
}

static bool is_dir(list_ctx_t* _Nonnull self, const char* _Nonnull path)
{
    return (dd_path_kind(self->disk, path) == DD_KIND_DIRECTORY) ? true : false;
}


////////////////////////////////////////////////////////////////////////////////

static list_ctx_t g_list_ctx;

int cmd_list(const char* _Nonnull dmgPath, bool printAll, const clap_string_array_t* _Nonnull paths)
{
    int r;

    if (paths->count < 1) {
        errno = ERANGE;
        return -1;
    }

    const time_t now = time(NULL);
    struct tm *date = localtime(&now);

    g_cur_year = date->tm_year;
    g_cur_month = date->tm_mon;


    dd_disk_t disk = dd_open_disk(dmgPath, DDO_RDONLY|DDO_MOUNT, NULL);
    if (disk == NULL) {
        return -1;
    }

    for (size_t i = 0; i < paths->count; i++) {
        const char* cur_path = paths->strings[i];

        r = dd_validate_path(cur_path);
        if (r < 0) {
            break;
        }

        memset(&g_list_ctx, 0, sizeof(list_ctx_t));
        g_list_ctx.disk = disk;
        g_list_ctx.flags.printAll = (printAll) ? 1 : 0;

        if (is_dir(&g_list_ctx, cur_path)) {
            r = list_dir(&g_list_ctx, cur_path);
        }
        else {
            r = list_file(&g_list_ctx, cur_path);
        }

        if (r < 0) {
            break;
        }
    }

    dd_close_disk(disk, 0);
    
    return r;
}
