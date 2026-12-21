//
//  libtool.c
//  libtool
//
//  Created by Dietmar Planitzer on 9/19/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "ar.h"
#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <clap.h>
#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#endif


// libtool is built together with the other host tools by tools/CMakeLists.txt.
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
// Object file lists
////////////////////////////////////////////////////////////////////////////////

typedef struct PathList {
    const char**    paths;
    size_t          count;
    size_t          capacity;
} PathList;

static void PathList_Append(PathList* pList, const char* path)
{
    if (pList->count == pList->capacity) {
        const size_t newCapacity = (pList->capacity > 0) ? pList->capacity * 2 : 64;
        const char** newPaths = realloc(pList->paths, newCapacity * sizeof(const char*));

        if (newPaths == NULL) {
            fatal("out of memory");
            // NOT REACHED
        }
        pList->paths = newPaths;
        pList->capacity = newCapacity;
    }

    pList->paths[pList->count++] = path;
}

// Reads the object file paths stored in the file at 'listPath' and appends them
// to 'pList'. The paths are separated by whitespace (spaces, tabs or line
// breaks). A path that contains whitespace may be enclosed in double quotes.
// This is the format of the response files that build systems like CMake/Ninja
// generate when a command line would get too long. The path strings stay valid
// until the process exits.
static void PathList_AppendFromFile(PathList* pList, const char* listPath)
{
    FILE* s = fopen(listPath, "rb");
    size_t size = 0;
    size_t capacity = 4096;
    char* buf = malloc(capacity);

    if (s == NULL) {
        fatal("Unable to open '%s': %s", listPath, strerror(errno));
        // NOT REACHED
    }
    if (buf == NULL) {
        fatal("out of memory");
        // NOT REACHED
    }

    // Read the whole file and NUL terminate it
    for (;;) {
        if (size + 1 >= capacity) {
            char* newBuf = realloc(buf, capacity * 2);

            if (newBuf == NULL) {
                fatal("out of memory");
                // NOT REACHED
            }
            buf = newBuf;
            capacity *= 2;
        }

        const size_t nRead = fread(&buf[size], 1, capacity - size - 1, s);
        if (nRead == 0) {
            break;
        }
        size += nRead;
    }
    if (ferror(s)) {
        fatal("Unable to read '%s': %s", listPath, strerror(errno));
        // NOT REACHED
    }
    fclose(s);
    buf[size] = '\0';


    // Split the file contents into paths
    char* p = buf;

    for (;;) {
        char* path;

        while (*p != '\0' && isspace((unsigned char)*p)) {
            p++;
        }
        if (*p == '\0') {
            break;
        }

        if (*p == '"') {
            path = ++p;
            while (*p != '\0' && *p != '"') {
                p++;
            }
            if (*p == '\0') {
                fatal("%s: missing closing '\"'", listPath);
                // NOT REACHED
            }
        }
        else {
            path = p;
            while (*p != '\0' && !isspace((unsigned char)*p)) {
                p++;
            }
        }

        const bool isAtEnd = (*p == '\0');
        *p = '\0';
        PathList_Append(pList, path);

        if (isAtEnd) {
            break;
        }
        p++;
    }
}

// Returns the object file paths from the command line followed by the paths
// from the object list file, if one was specified with -F. A '-F <file>' pair
// may also appear in the list of object file paths (clap stops interpreting
// options once the variable argument list has started). CMake/Ninja place
// the pair there. Fails if there are no object file paths at all.
static PathList get_obj_paths(const char** cmdLinePaths, size_t nCmdLinePaths, const char* listPath)
{
    PathList list = {NULL, 0, 0};

    for (size_t i = 0; i < nCmdLinePaths; i++) {
        if (!strcmp(cmdLinePaths[i], "-F")) {
            if (i + 1 >= nCmdLinePaths) {
                fatal("expected a file name after -F");
                // NOT REACHED
            }
            PathList_AppendFromFile(&list, cmdLinePaths[++i]);
        }
        else {
            PathList_Append(&list, cmdLinePaths[i]);
        }
    }
    if (listPath) {
        PathList_AppendFromFile(&list, listPath);
    }

    if (list.count == 0) {
        fatal("expected at least one object file");
        // NOT REACHED
    }

    return list;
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

// Adds the object files to the library at 'libPath'. A member with the same
// name as an object file is replaced; otherwise the object file is appended.
// Creates the library if it doesn't exist yet.
static void cmd_add(const char* libPath, const char** objPaths, size_t nObjPaths, LongNameFormat longNameFormat)
{
    Archive* pArchive = NULL;
    FILE* s = fopen(libPath, "rb");

    if (s) {
        fclose(s);
        pArchive = Archive_CreateFromPath(libPath);
    }
    else if (errno == ENOENT) {
        pArchive = Archive_Create();
    }
    else {
        fatal("Unable to open '%s': %s", libPath, strerror(errno));
        // NOT REACHED
    }

    for (size_t i = 0; i < nObjPaths; i++) {
        Archive_AddOrReplaceMember(pArchive, ArchiveMember_CreateFromPath(objPaths[i]));
    }

    Archive_Write(pArchive, libPath, longNameFormat);
    Archive_Destroy(pArchive);
}

// Like cmd_add() but replaces an existing member only if the object file is
// newer than the member. Object files with a member that is as new or newer
// are ignored. Object files without a member are appended. The library is only
// rewritten if at least one member was added or replaced.
static void cmd_update(const char* libPath, const char** objPaths, size_t nObjPaths, LongNameFormat longNameFormat)
{
    Archive* pArchive = NULL;
    bool isChanged = false;
    FILE* s = fopen(libPath, "rb");

    if (s) {
        fclose(s);
        pArchive = Archive_CreateFromPath(libPath);
    }
    else if (errno == ENOENT) {
        pArchive = Archive_Create();
        isChanged = true;
    }
    else {
        fatal("Unable to open '%s': %s", libPath, strerror(errno));
        // NOT REACHED
    }

    for (size_t i = 0; i < nObjPaths; i++) {
        ArchiveMember* pNewMember = ArchiveMember_CreateFromPath(objPaths[i]);
        const ArchiveMember* pOldMember = Archive_FindMember(pArchive, pNewMember->name);

        if (pOldMember == NULL || pNewMember->mtime > pOldMember->mtime) {
            Archive_AddOrReplaceMember(pArchive, pNewMember);
            isChanged = true;
        }
        else {
            ArchiveMember_Destroy(pNewMember);
        }
    }

    if (isChanged) {
        Archive_Write(pArchive, libPath, longNameFormat);
    }
    Archive_Destroy(pArchive);
}

// Writes the contents of 'pMember' to stdout
static void print_member(const ArchiveMember* pMember)
{
    if (pMember->size > 0 && fwrite(pMember->data, pMember->size, 1, stdout) != 1) {
        fatal("write error: %s", strerror(errno));
        // NOT REACHED
    }
}

// Writes the raw contents of the named members, or of all members if 'nNames'
// is 0, of the library at 'libPath' to stdout. Fails before writing anything if
// a named member doesn't exist.
static void cmd_print(const char* libPath, const char** names, size_t nNames)
{
    Archive* pArchive = Archive_CreateFromPath(libPath);

    for (size_t i = 0; i < nNames; i++) {
        if (Archive_FindMember(pArchive, names[i]) == NULL) {
            fatal("%s: no such member in '%s'", names[i], libPath);
            // NOT REACHED
        }
    }

#if defined(_WIN32)
    // Don't let the C runtime translate '\n' to '\r\n' in the binary data
    (void)_setmode(_fileno(stdout), _O_BINARY);
#endif

    if (nNames > 0) {
        for (size_t i = 0; i < nNames; i++) {
            print_member(Archive_FindMember(pArchive, names[i]));
        }
    }
    else {
        for (size_t i = 0; i < pArchive->count; i++) {
            print_member(pArchive->members[i]);
        }
    }

    if (fflush(stdout) != 0) {
        fatal("write error: %s", strerror(errno));
        // NOT REACHED
    }

    Archive_Destroy(pArchive);
}

// Extracts the named members, or all members if 'nNames' is 0, from the library
// at 'libPath' into the current directory. Fails before writing any file if a
// named member doesn't exist or a member name isn't a plain filename. The
// extracted files get the member modification times if 'restoreModificationTime'
// is true.
static void cmd_extract(const char* libPath, const char** names, size_t nNames, bool restoreModificationTime)
{
    Archive* pArchive = Archive_CreateFromPath(libPath);

    if (nNames > 0) {
        for (size_t i = 0; i < nNames; i++) {
            const ArchiveMember* pMember = Archive_FindMember(pArchive, names[i]);

            if (pMember == NULL) {
                fatal("%s: no such member in '%s'", names[i], libPath);
                // NOT REACHED
            }
            if (!ArchiveMember_IsSafeFilename(pMember)) {
                fatal("'%s': member name is not a plain filename", pMember->name);
                // NOT REACHED
            }
        }

        for (size_t i = 0; i < nNames; i++) {
            ArchiveMember_Extract(Archive_FindMember(pArchive, names[i]), restoreModificationTime);
        }
    }
    else {
        for (size_t i = 0; i < pArchive->count; i++) {
            if (!ArchiveMember_IsSafeFilename(pArchive->members[i])) {
                fatal("'%s': member name is not a plain filename", pArchive->members[i]->name);
                // NOT REACHED
            }
        }

        for (size_t i = 0; i < pArchive->count; i++) {
            ArchiveMember_Extract(pArchive->members[i], restoreModificationTime);
        }
    }

    Archive_Destroy(pArchive);
}

// Removes the members with the filenames of the given object file paths from
// the library at 'libPath'. Fails without changing the library if one of the
// object files isn't a member of the library.
static void cmd_remove(const char* libPath, const char** objPaths, size_t nObjPaths, LongNameFormat longNameFormat)
{
    Archive* pArchive = Archive_CreateFromPath(libPath);

    for (size_t i = 0; i < nObjPaths; i++) {
        if (!Archive_RemoveMemberForPath(pArchive, objPaths[i])) {
            fatal("%s: no such member in '%s'", objPaths[i], libPath);
            // NOT REACHED
        }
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
static bool use_original_mtime = false;
static const char* obj_list_path = NULL;

CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("libtool <command> ..."),

    CLAP_REQUIRED_COMMAND("create", &cmd_id, "<lib_path> <obj_path ...>", "Builds a new static library from a list of object files. Replaces the library file at 'lib_path' if it already exists."),
        CLAP_STRING('F', "files", &obj_list_path, "Read additional object file paths from the given file. The paths are separated by whitespace and may be enclosed in double quotes"),
        CLAP_VARARG(&paths),
    CLAP_REQUIRED_COMMAND("add", &cmd_id, "<lib_path> <obj_path ...>", "Adds object files to the library file. Replaces a member with the same name as an object file or appends the object file. Creates the library file if it doesn't exist yet."),
        CLAP_STRING('F', "files", &obj_list_path, "Read additional object file paths from the given file. The paths are separated by whitespace and may be enclosed in double quotes"),
        CLAP_VARARG(&paths),
    CLAP_REQUIRED_COMMAND("remove", &cmd_id, "<lib_path> <obj_path ...>", "Removes object files from the library file. Only the filename of an object file path is used to find the member to remove."),
        CLAP_VARARG(&paths),
    CLAP_REQUIRED_COMMAND("update", &cmd_id, "<lib_path> <obj_path ...>", "Like add but replaces a member only if the object file is newer than the member. Older or equally old object files are ignored."),
        CLAP_VARARG(&paths),
    CLAP_REQUIRED_COMMAND("extract", &cmd_id, "<lib_path> <member_name ...>", "Extracts the named members, or all members if none are named, from the library file into the current directory. Replaces existing files."),
        CLAP_BOOL('o', "original", &use_original_mtime, "Give the extracted files the modification times stored in the library instead of the current time"),
        CLAP_VARARG(&paths),
    CLAP_REQUIRED_COMMAND("print", &cmd_id, "<lib_path> <member_name ...>", "Writes the raw contents of the named members, or of all members if none are named, to standard output."),
        CLAP_VARARG(&paths),
    CLAP_REQUIRED_COMMAND("list", &cmd_id, "<lib_path>", "Lists all object files stored in the library file."),
        CLAP_VARARG(&paths)
);


int main(int argc, char* argv[])
{
    gArgv_Zero = argv[0];
    clap_parse(0, params, argc, (const char**)argv);

    if (!strcmp("create", cmd_id)) {
        if (paths.count < 1) {
            fatal("expected a library name and at least one object file");
            // not reached
        }
        PathList objPaths = get_obj_paths(&paths.strings[1], paths.count - 1, obj_list_path);
        cmd_create(paths.strings[0], objPaths.paths, objPaths.count, kLongNameFormat_BSD);
    }
    else if (!strcmp("add", cmd_id)) {
        if (paths.count < 1) {
            fatal("expected a library name and at least one object file");
            // not reached
        }
        PathList objPaths = get_obj_paths(&paths.strings[1], paths.count - 1, obj_list_path);
        cmd_add(paths.strings[0], objPaths.paths, objPaths.count, kLongNameFormat_BSD);
    }
    else if (!strcmp("remove", cmd_id)) {
        if (paths.count < 2) {
            fatal("expected a library name and at least one object file");
            // not reached
        }
        cmd_remove(paths.strings[0], &paths.strings[1], paths.count - 1, kLongNameFormat_BSD);
    }
    else if (!strcmp("update", cmd_id)) {
        if (paths.count < 2) {
            fatal("expected a library name and at least one object file");
            // not reached
        }
        cmd_update(paths.strings[0], &paths.strings[1], paths.count - 1, kLongNameFormat_BSD);
    }
    else if (!strcmp("extract", cmd_id)) {
        if (paths.count < 1) {
            fatal("expected a library name");
            // not reached
        }
        cmd_extract(paths.strings[0], &paths.strings[1], paths.count - 1, use_original_mtime);
    }
    else if (!strcmp("print", cmd_id)) {
        if (paths.count < 1) {
            fatal("expected a library name");
            // not reached
        }
        cmd_print(paths.strings[0], &paths.strings[1], paths.count - 1);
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
