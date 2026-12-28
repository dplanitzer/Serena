// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "VM.h"
#include "Utilities.h"
#include <errno.h>
#include <string.h>
#include <clap.h>
#include <serena/file.h>


static const char* cmd_id = "";
static const char* path;

static CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("file <command> <path>"),

    CLAP_REQUIRED_COMMAND("size", &cmd_id, "<path>", "Returns the size of the file at 'path'."),
        CLAP_POSITIONAL_STRING(&path),

    CLAP_REQUIRED_COMMAND("uid", &cmd_id, "<path>", "Returns the user id of the file at 'path'."),
        CLAP_POSITIONAL_STRING(&path),

    CLAP_REQUIRED_COMMAND("gid", &cmd_id, "<path>", "Returns the group id of the file at 'path'."),
        CLAP_POSITIONAL_STRING(&path),

    CLAP_REQUIRED_COMMAND("permissions", &cmd_id, "<path>", "Returns the permissions of the file at 'path'."),
        CLAP_POSITIONAL_STRING(&path),

    CLAP_REQUIRED_COMMAND("type", &cmd_id, "<path>", "Returns the file type of the file at 'path'."),
        CLAP_POSITIONAL_STRING(&path),

    CLAP_REQUIRED_COMMAND("fsid", &cmd_id, "<path>", "Returns the filesystem id of the file at 'path'."),
        CLAP_POSITIONAL_STRING(&path)
);


// Returns the requested file attribute as the result of the command. Returns false if
// the attribute can not be retrieved.
static bool file_op(Frame* _Nonnull f, const char* _Nonnull cmd, const char* _Nonnull path)
{
    fs_attr_t attr;

    if (fs_attr(NULL, path, &attr) != 0) {
        return false;
    }


    if (!strcmp(cmd, "size")) {
        Frame_SetIntegerResult(f, (int32_t)attr.size);
    }
    else if (!strcmp(cmd, "uid")) {
        Frame_SetIntegerResult(f, attr.uid);
    }
    else if (!strcmp(cmd, "gid")) {
        Frame_SetIntegerResult(f, attr.gid);
    }
    else if (!strcmp(cmd, "permissions")) {
        Frame_SetIntegerResult(f, attr.permissions);
    }
    else if (!strcmp(cmd, "type")) {
        Frame_SetIntegerResult(f, attr.file_type);
    }
    else if (!strcmp(cmd, "fsid")) {
        Frame_SetIntegerResult(f, attr.fsid);
    }
    else {
        errno = EINVAL;
        return false;
    }

    return true;
}

int cmd_file(VM* _Nonnull vm, Frame* _Nonnull f)
{
    char** argv;
    const int argc = Frame_GetArgv(f, &argv);

    cmd_id = "";
    path = "";
    
    const int status = clap_parse(clap_option_no_exit, params, argc, argv);
    int r = EXIT_SUCCESS;

    if (!clap_should_exit(status)) {
        if (!file_op(f, cmd_id, path)) {
            print_error(argv[0], path, errno);
            r = EXIT_FAILURE;
        }
    }
    else {
        r = clap_exit_code(status);
    }
    
    f->status = r;
    return 0;
}
