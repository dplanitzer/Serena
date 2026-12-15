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
#include <time.h>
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

// Formats 't' like "Mon Dec 15 10:35:20 2026". Returns 'buf' or NULL on failure.
static char* format_time(time_t t, char* buf, size_t bufsiz)
{
    static const char* const days[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    static const char* const months[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                            "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    const struct tm* tm = localtime(&t);

    if (tm == NULL || tm->tm_wday < 0 || tm->tm_wday > 6 || tm->tm_mon < 0 || tm->tm_mon > 11) {
        return NULL;
    }

    const int n = snprintf(buf, bufsiz, "%s %s %2d %02d:%02d:%02d %d",
                           days[tm->tm_wday], months[tm->tm_mon], tm->tm_mday,
                           tm->tm_hour, tm->tm_min, tm->tm_sec, tm->tm_year + 1900);

    return (n > 0 && (size_t)n < bufsiz) ? buf : NULL;
}

// Formats the permission bits of 'mode' like "rwxr-xr-x"
static void format_permissions(unsigned int mode, char buf[10])
{
    static const char chars[3] = { 'r', 'w', 'x' };

    for (int i = 0; i < 9; i++) {
        buf[i] = (mode & (0400u >> i)) ? chars[i % 3] : '-';
    }
    buf[9] = '\0';
}

// Returns the number of decimal digits of 'val'
static int ndigits(unsigned long long val)
{
    int n = 1;

    while (val >= 10ull) {
        val /= 10ull;
        n++;
    }
    return n;
}

static void cmd_list(const char* libPath)
{
    Archive* pArchive = Archive_CreateFromPath(libPath);
    int uid_w = 1, gid_w = 1, size_w = 1;

    // Calculate the column widths so that numbers are right aligned
    for (size_t i = 0; i < pArchive->count; i++) {
        const ArchiveMember* pMember = pArchive->members[i];
        int w;

        w = ndigits(pMember->uid);
        if (w > uid_w) uid_w = w;
        w = ndigits(pMember->gid);
        if (w > gid_w) gid_w = w;
        w = ndigits(pMember->size);
        if (w > size_w) size_w = w;
    }

    for (size_t i = 0; i < pArchive->count; i++) {
        const ArchiveMember* pMember = pArchive->members[i];
        char perms[10];
        char date[32];

        // The mtime field holds at most 12 decimal digits which fits into the
        // 64 bit time_t of all supported hosts. localtime() fails for values
        // that it can not represent
        format_permissions(pMember->mode, perms);
        if (format_time((time_t)pMember->mtime, date, sizeof(date)) == NULL) {
            strcpy(date, "??? ??? ?? ??:??:?? ????");
        }

        printf("%s  %*u %*u  %*zu  %s  %s\n",
            perms,
            uid_w, pMember->uid,
            gid_w, pMember->gid,
            size_w, pMember->size,
            date,
            pMember->name);
    }

    printf("Members: %zu\n", pArchive->count);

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
