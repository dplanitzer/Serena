// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include <errno.h>
#include <stdlib.h>
#include <stddef.h>
#include <serena/file.h>
#include <serena/proc_waitchild.h>
#include <serena/proc_spawn.h>


static const char* __shellPath = "/System/Commands/shell";


static int __has_shell(void)
{
    fs_attr_t attr;

    if (fs_attr(NULL, __shellPath, &attr) == 0) {
        if ((attr.file_type == FS_FTYPE_REG) && (attr.permissions & (FS_USR_X|FS_GRP_X|FS_OTH_X)) != 0) {
            return -1;
        }
    }
    
    return 0;
}

static int __system(const char *string)
{
    int r = 0;
    proc_spawnattr_t sa;
    proc_spawnres_t sres;
    const char* argv[4];
    proc_childstate_t ps;

    proc_spawnattr_init(&sa);
    proc_spawnattr_setobserved(&sa, true);

    argv[0] = __shellPath;
    argv[1] = "-c";
    argv[2] = string;
    argv[3] = NULL;

    r = proc_spawn(NULL, __shellPath, argv, NULL, &sa, NULL, &sres);
    if (r == 0) {
        r = proc_waitchild(PROC_STATE_TERMINATED, PROC_CHILD_PID, sres.pid, 0, &ps);
    }
    proc_spawnattr_destroy(&sa);

    return (r == 0) ? (ps.reason == PROC_REASON_EXITED) ? ps.u.status : EXIT_FAILURE : -1;
}

int system(const char * _Nullable string)
{
    if (string) {
        return __system(string);
    }
    else {
        return __has_shell();
    }
}
