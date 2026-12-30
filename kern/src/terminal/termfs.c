// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "termfs.h"
#include <filemanager/FilesystemManager.h>
#include <filesystem/kernfs/KernFS.h>
#include <handler/TerminalHandler.h>
#include <kern/kernlib.h>
#include <kpi/filesystem.h>
#include <sched/mtx.h>
#include <string.h>


static FilesystemRef _Nonnull   g_fs;
static mtx_t                    g_mtx;
static ino_t                    g_node[TERMFS_MAX_TERMINALS];       // Node of a published terminal or 0
static bool                     g_is_used[TERMFS_MAX_TERMINALS];


// Publishes the application end of the terminal 'term'. The node has its final owner and
// permissions from the moment that it becomes visible.
static errno_t _add_node(const char* _Nonnull name, TerminalRef _Nonnull term, fs_perms_t perms, uid_t uid, gid_t gid, InodeRef _Nullable * _Nonnull pOutNode)
{
    decl_try_err();
    InodeRef dir = NULL;
    PathComponent pc;
    KfsHandlerNodeArgs args;

    *pOutNode = NULL;

    pc.name = name;
    pc.count = strlen(name);

    args.resource = (ObjectRef)term;
    args.func = TerminalHandler_Create;
    args.fileType = FS_FTYPE_TTY;
    args.perms = perms;
    args.uid = uid;
    args.gid = gid;

    try(Filesystem_AcquireRootDirectory(g_fs, &dir));

    Inode_Lock(dir);
    err = KernFS_CreateHandlerNode((KernFSRef)g_fs, dir, &pc, &args, pOutNode);
    Inode_Unlock(dir);

catch:
    Inode_Relinquish(dir);

    return err;
}

static void _remove_node(ino_t id)
{
    InodeRef dir = NULL;
    InodeRef node = NULL;

    if (Filesystem_AcquireRootDirectory(g_fs, &dir) == EOK
        && Filesystem_AcquireNodeWithId(g_fs, id, &node) == EOK) {
        Inode_Lock(dir);
        Inode_Lock(node);
        (void)Filesystem_Unlink(g_fs, node, dir);
        Inode_Unlock(node);
        Inode_Unlock(dir);
    }

    Inode_Relinquish(node);
    Inode_Relinquish(dir);
}


errno_t termfs_init(void)
{
    decl_try_err();

    mtx_init(&g_mtx);

    try(KernFS_Create(FS_CATALOG_TTY, (KernFSRef*)&g_fs));
    try(FilesystemManager_RegisterFilesystem(gFilesystemManager, g_fs));
    try(Filesystem_Start(g_fs, ""));

catch:
    return err;
}

FilesystemRef _Nonnull termfs_get_fs(void)
{
    return g_fs;
}

errno_t termfs_create_terminal(fs_perms_t perms, uid_t uid, gid_t gid, TerminalRef _Nullable * _Nonnull pOutTerm, InodeRef _Nullable * _Nonnull pOutNode)
{
    decl_try_err();
    TerminalRef term = NULL;
    InodeRef node = NULL;
    int num = 0;
    char name[3];

    mtx_lock(&g_mtx);
    while (num < TERMFS_MAX_TERMINALS && g_is_used[num]) {
        num++;
    }
    if (num < TERMFS_MAX_TERMINALS) {
        g_is_used[num] = true;
    }
    mtx_unlock(&g_mtx);

    if (num == TERMFS_MAX_TERMINALS) {
        *pOutTerm = NULL;
        *pOutNode = NULL;
        return EBUSY;
    }


    if (num < 10) {
        name[0] = '0' + num;
        name[1] = '\0';
    }
    else {
        name[0] = '0' + num / 10;
        name[1] = '0' + num % 10;
        name[2] = '\0';
    }

    err = Terminal_Create(num, &term);
    if (err == EOK) {
        err = _add_node(name, term, perms, uid, gid, &node);
    }

    if (err == EOK) {
        g_node[num] = Inode_GetId(node);
    }
    else {
        Object_Release(term);
        term = NULL;

        mtx_lock(&g_mtx);
        g_is_used[num] = false;
        mtx_unlock(&g_mtx);
    }

    *pOutTerm = term;
    *pOutNode = node;
    return err;
}

void termfs_remove_terminal(TerminalRef _Nonnull term)
{
    const int num = Terminal_GetNumber(term);

    Terminal_Hangup(term);
    _remove_node(g_node[num]);

    // The number may be reused from now on
    mtx_lock(&g_mtx);
    g_node[num] = 0;
    g_is_used[num] = false;
    mtx_unlock(&g_mtx);
}
