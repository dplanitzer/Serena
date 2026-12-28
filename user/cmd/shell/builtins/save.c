// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "VM.h"
#include "Utilities.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <clap.h>


static clap_string_array_t parts = {NULL, 0};
static bool is_append = false;
static bool is_raw = false;

static CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("save [-a|--append] [-r|--raw] <text> to <path>"),

    CLAP_BOOL('a', "append", &is_append, "append to the end of the file"),
    CLAP_BOOL('r', "raw", &is_raw, "save file as a raw binary"),
    CLAP_REQUIRED_VARARG(&parts, "")
);


static int do_save(const char* _Nonnull text, const char* _Nonnull path, const char* _Nonnull proc_name)
{
    const size_t textLen = strlen(text);
    // Unlocked stream ('u') because no other vcpu uses it
    char mode[4] = {'w', 'u', '\0', '\0'};

    if (is_append) {
        mode[0] = 'a';
    }
    if (is_raw) {
        mode[2] = 'b';
    }

    FILE* fp = fopen(path, mode);
    if (fp == NULL) {
        print_error(proc_name, path, errno);
        return EXIT_FAILURE;
    }

    const bool isWriteOk = (fwrite(text, 1, textLen, fp) == textLen) ? true : false;
    const int writeErr = errno;

    if (fclose(fp) != 0 || !isWriteOk) {
        print_error(proc_name, path, (isWriteOk) ? errno : writeErr);
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

int cmd_save(VM* _Nonnull vm, Frame* _Nonnull f)
{
    char** argv;
    const int argc = Frame_GetArgv(f, &argv);

    is_append = false;
    is_raw = false;

    const int status = clap_parse(clap_option_no_exit, params, argc, argv);
    int exitCode;

    if (!clap_should_exit(status)) {
        // save "test" to my_file.txt
        if (parts.count != 3 || strcmp(parts.strings[1], "to")) {
            clap_error(argv[0], "expected 'save <text> to <path>");
            exitCode = EXIT_FAILURE;
        }
        else {
            exitCode = do_save(parts.strings[0], parts.strings[2], argv[0]);
        }
    }
    else {
        exitCode = clap_exit_code(status);
    }    
    
    f->status = exitCode;
    return 0;
}
