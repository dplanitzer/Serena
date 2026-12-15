//
//  libtool.c
//  libtool
//
//  Created by Dietmar Planitzer on 9/19/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "ar.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <clap.h>


// libtool is built together with the other host tools by tools/Makefile.
// See tools/README.md.


static const char* gArgv_Zero = "";

static void vfatal(const char* fmt, va_list ap)
{
    clap_verror(gArgv_Zero, fmt, ap);

    Archive_DiscardPartialWrite();

    exit(EXIT_FAILURE);
    // NOT REACHED
}

void fatal(const char* fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vfatal(fmt, ap);
    va_end(ap);
}


////////////////////////////////////////////////////////////////////////////////
// Commands
////////////////////////////////////////////////////////////////////////////////

static void cmd_create(const char* libPath, const char** objPaths, size_t nObjPaths, LongNameFormat longNameFormat)
{
    Archive* pArchive = Archive_Create();

    for (size_t i = 0; i < nObjPaths; i++) {
        Archive_AddMember(pArchive, ArchiveMember_CreateFromPath(objPaths[i]));
    }

    Archive_Write(pArchive, libPath, longNameFormat);
    Archive_Destroy(pArchive);
}

static void cmd_list(const char* libPath)
{
    Archive* pArchive = Archive_CreateFromPath(libPath);
    size_t nameLenMax = 0;

    for (size_t i = 0; i < pArchive->count; i++) {
        ArchiveMember* pMember = pArchive->members[i];
        const size_t nameLen = strlen(pMember->name);

        if (nameLen > nameLenMax) {
            nameLenMax = nameLen;
        }
    }

    for (size_t i = 0; i < pArchive->count; i++) {
        ArchiveMember* pMember = pArchive->members[i];
        const size_t nameLen = strlen(pMember->name);
        const size_t nSpaces = nameLenMax - nameLen + 3;

        fputs(pMember->name, stdout);
        for (size_t j = 0; j < nSpaces; j++) {
            fputc(' ', stdout);
        }
        printf("(%zu bytes)\n", pMember->size);
    }

    Archive_Destroy(pArchive);
}


////////////////////////////////////////////////////////////////////////////////
// main
////////////////////////////////////////////////////////////////////////////////

static clap_string_array_t paths = {NULL, 0};
static const char* cmd_id = "";

CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("libtool <command> ..."),

    CLAP_REQUIRED_COMMAND("create", &cmd_id, "<lib_path> <obj_path ...>", "Builds a new static library from a list of object files. Replaces the library file at 'lib_path' if it already exists."),
        CLAP_VARARG(&paths),
    CLAP_REQUIRED_COMMAND("list", &cmd_id, "<lib_path>", "Lists all object files stored in the library file."),
        CLAP_VARARG(&paths)
);


int main(int argc, char* argv[])
{
    gArgv_Zero = argv[0];
    clap_parse(0, params, argc, (const char**)argv);

    if (!strcmp("create", cmd_id)) {
        if (paths.count < 2) {
            fatal("expected a library name and at least one object file");
            // not reached
        }
        cmd_create(paths.strings[0], &paths.strings[1], paths.count - 1, kLongNameFormat_BSD);
    }
    else if (!strcmp("list", cmd_id)) {
        if (paths.count < 1) {
            fatal("expected at least one library file");
            // not reached
        }
        for (size_t i = 0; i < paths.count; i++) {
            if (paths.count > 1) {
                if (i > 0) {
                    putchar('\n');
                }
                printf("%s:\n", paths.strings[i]);
            }
            cmd_list(paths.strings[i]);
        }
    }

    return EXIT_SUCCESS;
}
