// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Args.h"
#include "Utilities.h"
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <serena/process.h>

#define STR_BUF_SIZE    256


enum {
    kProc_Name,
    kProc_Cwd,
    kProc_Uid,
    kProc_Gid,
    kProc_Umask,
    kProc_CmdLine,
    kProc_Environ
};

typedef struct args {
    int     cmd;
    int     pid;        // This process by default (PROC_SELF)
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("proc <command> [pid]"),

    ARG_COMMAND("name", cmd, kProc_Name, "[pid]", "Returns the name of the process 'pid'."),
        ARG_POSITIONAL_INT(pid),

    ARG_COMMAND("cwd", cmd, kProc_Cwd, "[pid]", "Returns the current working directory of the process 'pid'."),
        ARG_POSITIONAL_INT(pid),

    ARG_COMMAND("uid", cmd, kProc_Uid, "[pid]", "Returns the user id of the process 'pid'."),
        ARG_POSITIONAL_INT(pid),

    ARG_COMMAND("gid", cmd, kProc_Gid, "[pid]", "Returns the group id of the process 'pid'."),
        ARG_POSITIONAL_INT(pid),

    ARG_COMMAND("umask", cmd, kProc_Umask, "[pid]", "Returns the umask of the process 'pid'."),
        ARG_POSITIONAL_INT(pid),

    ARG_COMMAND("cmdline", cmd, kProc_CmdLine, "[pid]", "Returns the command line arguments of the process 'pid'."),
        ARG_POSITIONAL_INT(pid),

    ARG_COMMAND("environ", cmd, kProc_Environ, "[pid]", "Returns the environment of the process 'pid'."),
        ARG_POSITIONAL_INT(pid)
);


static int print_com_strings(FILE* _Nonnull out, pid_t pid, const proc_basic_info_t* _Nonnull info, int property)
{
    size_t blksiz;

    switch (property) {
        case PROC_PROP_CMDLINE:     blksiz = info->cmdline_size; break;
        case PROC_PROP_ENVIRON:     blksiz = info->env_size; break;
        default:                    return -1;
    }

    char* buf = malloc(blksiz);
    if (buf == NULL) {
        return -1;
    }

    if (proc_property(pid, property, buf, blksiz) != 0) {
        free(buf);
        return -1;
    }


    // The strings are stored back-to-back and the list is terminated by an
    // empty string. Never look past the end of the buffer
    const char* p = buf;
    const char* ep = buf + blksiz;
    while (p < ep) {
        const size_t len = strnlen(p, ep - p);

        // Stop at the terminating empty string or at a string that is not
        // terminated inside the buffer
        if (len == 0 || len == (size_t)(ep - p)) {
            break;
        }

        fputs(p, out);
        fputc('\n', out);
        p += (len + 1);
    }

    free(buf);
    return 0;
}

// Returns the requested process property as the result of the command. Returns false if
// the property can not be retrieved.
static bool proc_op(VM* _Nonnull vm, Frame* _Nonnull f, int cmd, pid_t pid)
{
    proc_basic_info_t basic;
    char buf[STR_BUF_SIZE];

    if (proc_info(pid, PROC_INFO_BASIC, &basic) != 0) {
        return false;
    }

    switch (cmd) {
        case kProc_Name:
        case kProc_Cwd:
            if (proc_property(pid, (cmd == kProc_Name) ? PROC_PROP_NAME : PROC_PROP_CWD, buf, STR_BUF_SIZE) != 0) {
                return false;
            }
            Frame_SetCStringResult(f, buf);
            break;

        case kProc_Uid:
            Frame_SetIntegerResult(f, basic.uid);
            break;

        case kProc_Gid:
            Frame_SetIntegerResult(f, basic.gid);
            break;

        case kProc_Umask:
            Frame_SetIntegerResult(f, basic.umask);
            break;

        case kProc_CmdLine:
            //XXX this should return an array once this is supported by the shell
            return (print_com_strings(vm->out, pid, &basic, PROC_PROP_CMDLINE) == 0) ? true : false;

        case kProc_Environ:
            //XXX this should return an array once this is supported by the shell
            return (print_com_strings(vm->out, pid, &basic, PROC_PROP_ENVIRON) == 0) ? true : false;

        default:
            abort();
            break;
    }

    return true;
}

int cmd_proc(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};

    if (!Frame_ParseArgs(vm, f, params, &args)) {
        return 0;
    }

    if (!proc_op(vm, f, args.cmd, args.pid)) {
        command_error(f->name, "%d: %s", args.pid, shell_strerror(errno));
        f->status = EXIT_FAILURE;
    }

    return 0;
}
