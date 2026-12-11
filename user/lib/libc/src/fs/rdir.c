//
//  rdir.c
//  libc
//
//  Created by Dietmar Planitzer on 12/10/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <ext/path.h>
#include <kpi/syslimits.h>
#include <serena/directory.h>
#include <serena/file.h>
#include <serena/rdir.h>


// One open directory on the descent stack.
typedef struct rdir_frame {
    dir_t _Nonnull  dir;
    size_t          path_len;   // length of this directory's full path in 'path'
    size_t          name_off;   // offset of the directory's name in 'path'
} rdir_frame;

struct rdir {
    rdir_frame* _Nullable   stack;
    size_t                  depth;
    size_t                  stack_cap;

    int                     error;      // errno of the error that ended the iteration, or 0
    int                     done;       // the iteration is complete

    size_t                  root_len;   // length of the root's path in 'path'
    size_t                  rel_off;    // where relative paths start in 'path'

    rdir_entry_t            entry;      // returned by rdir_next()
    char                    path[PATH_MAX];         // full path of the current entry
};


static int push_frame(rdir_t _Nonnull it, dir_t _Nonnull d, size_t path_len, size_t name_off)
{
    if (it->depth == it->stack_cap) {
        const size_t new_cap = (it->stack_cap) ? it->stack_cap * 2 : 16;
        rdir_frame* s = realloc(it->stack, new_cap * sizeof(*s));

        if (s == NULL) {
            errno = ENOMEM;
            return -1;
        }
        it->stack = s;
        it->stack_cap = new_cap;
    }

    it->stack[it->depth].dir = d;
    it->stack[it->depth].path_len = path_len;
    it->stack[it->depth].name_off = name_off;
    it->depth++;
    return 0;
}

static void pop_frame(rdir_t _Nonnull it)
{
    it->depth--;
    dir_close(it->stack[it->depth].dir);
}

// Ends the iteration with 'err', releasing the open subdirectories right away.
// The root stays open for rdir_rewind().
static const rdir_entry_t* _Nullable fail(rdir_t _Nonnull it, int err)
{
    while (it->depth > 1) {
        pop_frame(it);
    }
    it->error = err;
    errno = err;
    return NULL;
}

static const rdir_entry_t* _Nonnull set_entry(rdir_t _Nonnull it, size_t name_off, rdir_type_t type, int depth)
{
    it->entry.full_path = it->path;
    it->entry.rel_path = it->path + it->rel_off;
    it->entry.name = it->path + name_off;
    it->entry.type = type;
    it->entry.depth = depth;
    return &it->entry;
}

// Puts the root into 'path' and finds where relative paths will start.
// pathjoin_r() decides whether a separator goes between the root and a name
// (none if the root already ends in '/' or is empty), so let it append one.
static int set_root_path(rdir_t _Nonnull it, const char* _Nonnull root)
{
    const size_t len = strlen(root);

    if (len + 1 > sizeof(it->path)) {
        errno = ENAMETOOLONG;
        return -1;
    }
    memcpy(it->path, root, len + 1);
    it->root_len = len;

    if (pathjoin_r(it->path, sizeof(it->path), "x") < 0) {
        return -1;
    }
    it->rel_off = strlen(it->path) - 1;
    it->path[len] = '\0';
    return 0;
}

// Serena directory entries do not carry a file type. Look it up relative to
// the parent directory instead.
static rdir_type_t entry_type(dir_t _Nonnull parent, const char* _Nonnull name)
{
    fs_attr_t attr;

    if (fs_attr(parent, name, &attr) != 0) {
        return RDIR_TYPE_OTHER;     // vanished or inaccessible: report it, but don't descend
    }

    switch (attr.file_type) {
        case FS_FTYPE_DIR:  return RDIR_TYPE_BEGIN_DIRECTORY;
        case FS_FTYPE_REG:  return RDIR_TYPE_FILE;
        case FS_FTYPE_LNK:  return RDIR_TYPE_SYMLINK;
        default:            return RDIR_TYPE_OTHER;
    }
}


rdir_t _Nullable rdir_open(const char* _Nonnull root_path)
{
    if (root_path == NULL) {
        errno = EINVAL;
        return NULL;
    }

    rdir_t it = calloc(1, sizeof(*it));
    if (it == NULL) {
        errno = ENOMEM;
        return NULL;
    }
    if (set_root_path(it, root_path) != 0) {
        goto fail;
    }

    dir_t root = fs_open_directory(NULL, root_path);
    if (root == NULL) {
        goto fail;
    }
    if (push_frame(it, root, it->root_len, it->root_len) != 0) {
        dir_close(root);
        errno = ENOMEM;
        goto fail;
    }
    return it;

fail:
    {
        const int saved = errno;
        rdir_close(it);
        errno = saved;
    }
    return NULL;
}

void rdir_close(rdir_t _Nullable it)
{
    if (it == NULL) {
        return;
    }

    while (it->depth > 0) {
        pop_frame(it);
    }
    free(it->stack);
    free(it);
}

void rdir_rewind(rdir_t _Nonnull it)
{
    // The root is always open, and dir_rewind() can't fail.
    while (it->depth > 1) {
        pop_frame(it);
    }
    dir_rewind(it->stack[0].dir);
    it->path[it->root_len] = '\0';
    it->error = 0;
    it->done = 0;
}

const rdir_entry_t* _Nullable rdir_next(rdir_t _Nonnull it)
{
    if (it == NULL) {
        errno = EINVAL;
        return NULL;
    }
    if (it->error != 0) {
        errno = it->error;
        return NULL;
    }
    if (it->done) {
        errno = 0;
        return NULL;
    }

    while (it->depth > 0) {
        rdir_frame* top = &it->stack[it->depth - 1];

        errno = 0;
        const dir_entry_t* ent = dir_next(top->dir);
        if (ent == NULL) {
            if (errno != 0) {
                return fail(it, errno);
            }

            // The directory is finished. The stack index is its entries' depth - 1.
            const size_t level = it->depth - 1;
            if (level == 0) {
                it->done = 1;   // the root: the iteration is complete; it stays open
                break;
            }
            const size_t path_len = top->path_len;
            const size_t name_off = top->name_off;
            pop_frame(it);
            it->path[path_len] = '\0';
            return set_entry(it, name_off, RDIR_TYPE_END_DIRECTORY, (int)level);
        }

        const char* name = ent->name;
        if (name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0'))) {
            continue;
        }

        // Replace the previous entry's name with this one.
        it->path[top->path_len] = '\0';
        if (pathjoin_r(it->path, sizeof(it->path), name) < 0) {
            return fail(it, (errno != 0) ? errno : ENAMETOOLONG);
        }
        const size_t path_len = strlen(it->path);
        const size_t name_off = path_len - strlen(name);
        const int level = (int)it->depth;

        const rdir_type_t type = entry_type(top->dir, name);
        if (type == RDIR_TYPE_BEGIN_DIRECTORY) {
            // Entered right away, so BEGIN is only reported for directories that can be read.
            dir_t d = fs_open_directory(top->dir, name);
            if (d == NULL) {
                return fail(it, errno);
            }
            if (push_frame(it, d, path_len, name_off) != 0) {
                dir_close(d);
                return fail(it, ENOMEM);
            }
        }
        return set_entry(it, name_off, type, level);
    }

    errno = 0;
    return NULL;
}
