// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "Args.h"
#include "Utilities.h"
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <serena/process.h>


typedef struct args {
    const char* path;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("pushcd [directory]"),

    ARG_POSITIONAL_STRING(path)
);


static int do_pushcd(VM* _Nonnull vm, const char* path, const char* proc_name)
{
    char* buf = malloc(PATH_MAX);
    
    if (proc_cwd(buf, PATH_MAX) != 0) {
        print_error(proc_name, NULL, errno);
        free(buf);
        return EXIT_FAILURE;
    }

    if (*path != '\0') {
        if (proc_setcwd(path) != 0) {
            print_error(proc_name, path, errno);
            free(buf);
            return EXIT_FAILURE;
        }
    }

    CDEntry* entry = calloc(1, sizeof(CDEntry));
    entry->path = strdup(buf);
    entry->prev = vm->cdStackTos;
    vm->cdStackTos = entry;

    free(buf);

    return EXIT_SUCCESS;
}

int cmd_pushcd(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {""};

    if (Frame_ParseArgs(vm, f, params, &args)) {
        f->status = do_pushcd(vm, args.path, f->name);
    }

    return 0;
}
