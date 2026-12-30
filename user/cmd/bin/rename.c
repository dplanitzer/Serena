// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "destination.h"
#include <clap.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


static char new_path_buf[PATH_MAX];
static clap_string_array_t paths = {NULL, 0};

CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("rename <old_path ...> <new_path>"),

    CLAP_REQUIRED_VARARG(&paths, "expected a path to an existing file")
);


int main(int argc, char* argv[])
{
    bool isDir, hasError = false;

    clap_parse(0, params, argc, argv);

    if (paths.count < 2) {
        clap_error(argv[0], "expected a new location path");
        return EXIT_FAILURE;
    }

    const size_t count = paths.count - 1;
    const char* new_path = paths.strings[count];

    if (destination_check(argv[0], paths.strings, count, new_path, &isDir) != 0) {
        return EXIT_FAILURE;
    }

    for (size_t i = 0; i < count; i++) {
        const char* old_path = paths.strings[i];
        const char* path = new_path;
        int r = 0;

        if (isDir) {
            r = destination_make_path(new_path_buf, sizeof(new_path_buf), new_path, old_path);
            path = new_path_buf;
        }
        if (r != 0 || rename(old_path, path) != 0) {
            clap_error(argv[0], "%s: %s", old_path, strerror(errno));
            hasError = true;
        }
    }

    return (hasError) ? EXIT_FAILURE : EXIT_SUCCESS;
}
