// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Args.h"
#include "Utilities.h"
#include <errno.h>
#include <stdlib.h>
#include <serena/file.h>


enum {
    kFile_Size,
    kFile_Uid,
    kFile_Gid,
    kFile_Permissions,
    kFile_Type,
    kFile_Fsid
};

typedef struct args {
    int         cmd;
    const char* path;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("file <command> <path>"),

    ARG_COMMAND("size", cmd, kFile_Size, "<path>", "Returns the size of the file at 'path'."),
        ARG_REQUIRED_POSITIONAL_STRING(path, "expected a path"),

    ARG_COMMAND("uid", cmd, kFile_Uid, "<path>", "Returns the user id of the file at 'path'."),
        ARG_REQUIRED_POSITIONAL_STRING(path, "expected a path"),

    ARG_COMMAND("gid", cmd, kFile_Gid, "<path>", "Returns the group id of the file at 'path'."),
        ARG_REQUIRED_POSITIONAL_STRING(path, "expected a path"),

    ARG_COMMAND("permissions", cmd, kFile_Permissions, "<path>", "Returns the permissions of the file at 'path'."),
        ARG_REQUIRED_POSITIONAL_STRING(path, "expected a path"),

    ARG_COMMAND("type", cmd, kFile_Type, "<path>", "Returns the file type of the file at 'path'."),
        ARG_REQUIRED_POSITIONAL_STRING(path, "expected a path"),

    ARG_COMMAND("fsid", cmd, kFile_Fsid, "<path>", "Returns the filesystem id of the file at 'path'."),
        ARG_REQUIRED_POSITIONAL_STRING(path, "expected a path")
);


// Returns the requested file attribute as the result of the command.
int cmd_file(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};
    fs_attr_t attr;

    if (!Frame_ParseArgs(vm, f, params, &args)) {
        return 0;
    }

    if (fs_attr(NULL, args.path, &attr) != 0) {
        print_error(f->name, args.path, errno);
        f->status = EXIT_FAILURE;
        return 0;
    }

    switch (args.cmd) {
        case kFile_Size:
            Frame_SetIntegerResult(f, (int32_t)attr.size);
            break;

        case kFile_Uid:
            Frame_SetIntegerResult(f, attr.uid);
            break;

        case kFile_Gid:
            Frame_SetIntegerResult(f, attr.gid);
            break;

        case kFile_Permissions:
            Frame_SetIntegerResult(f, attr.permissions);
            break;

        case kFile_Type:
            Frame_SetIntegerResult(f, attr.file_type);
            break;

        case kFile_Fsid:
            Frame_SetIntegerResult(f, attr.fsid);
            break;

        default:
            abort();
            break;
    }

    return 0;
}
