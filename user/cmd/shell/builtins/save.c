// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Args.h"
#include "Utilities.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


#define SYNTAX_ERROR    "expected 'save <text> to <path>'"

typedef struct args {
    bool        isAppend;
    bool        isRaw;
    const char* text;
    const char* to;
    const char* path;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("save [-a | --append] [-r | --raw] <text> to <path>"),

    ARG_BOOL('a', "append", isAppend, "append to the end of the file"),
    ARG_BOOL('r', "raw", isRaw, "save file as a raw binary"),
    ARG_REQUIRED_POSITIONAL_STRING(text, SYNTAX_ERROR),
    ARG_REQUIRED_POSITIONAL_STRING(to, SYNTAX_ERROR),
    ARG_REQUIRED_POSITIONAL_STRING(path, SYNTAX_ERROR)
);


static int do_save(const args_t* _Nonnull args, const char* _Nonnull proc_name)
{
    const char* path = args->path;
    const size_t textLen = strlen(args->text);
    // Unlocked stream ('u') because no other vcpu uses it
    char mode[4] = {'w', 'u', '\0', '\0'};

    if (args->isAppend) {
        mode[0] = 'a';
    }
    if (args->isRaw) {
        mode[2] = 'b';
    }

    FILE* fp = fopen(path, mode);
    if (fp == NULL) {
        print_error(proc_name, path, errno);
        return EXIT_FAILURE;
    }

    const bool isWriteOk = (fwrite(args->text, 1, textLen, fp) == textLen) ? true : false;
    const int writeErr = errno;

    if (fclose(fp) != 0 || !isWriteOk) {
        print_error(proc_name, path, (isWriteOk) ? errno : writeErr);
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

int cmd_save(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};

    if (!Frame_ParseArgs(vm, f, params, &args)) {
        return 0;
    }

    // save "test" to my_file.txt
    if (strcmp(args.to, "to")) {
        command_error(f->name, "%s", SYNTAX_ERROR);
        f->status = EXIT_FAILURE;
        return 0;
    }

    f->status = do_save(&args, f->name);
    return 0;
}
