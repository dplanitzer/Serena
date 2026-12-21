//
//  cmd_fsid.c
//  cmd/disk
//
//  Created by Dietmar Planitzer on 12/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "cmds.h"
#include <errno.h>
#include <limits.h>
#include <ext/stdio.h>
#include <serena/file.h>
#include <serena/process.h>


static char path_buf[PATH_MAX];


// Returns the fsid of the current working directory if 'path' is an empty string
// and of the filesystem that owns path otherwise.
int get_fsid(const char* _Nonnull path, fsid_t* _Nonnull pOutFsid)
{
    fs_attr_t attr;
    const char* p = path;

    if (*p == '\0') {
        if (proc_cwd(path_buf, PATH_MAX) != 0) {
            return -1;
        }
        p = path_buf;
    }


    if (fs_attr(NULL, p, &attr) != 0) {
        return -1;
    }

    *pOutFsid = attr.fsid;
    return 0;
}

int cmd_fsid(const char* _Nonnull path)
{
    fsid_t fsid;

    if (get_fsid(path, &fsid) != 0) {
        return -1;
    }

    iprintf("%u\n", fsid);
    return 0;
}
