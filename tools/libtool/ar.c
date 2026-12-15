//
//  ar.c
//  libtool
//
//  Created by Dietmar Planitzer on 12/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "ar.h"
#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/types.h>  // Must come before sys/stat.h on Windows
#include <sys/stat.h>
#if defined(_WIN32)
#include <sys/utime.h>
#else
#include <utime.h>
#endif


////////////////////////////////////////////////////////////////////////////////
// Utilities
////////////////////////////////////////////////////////////////////////////////

// Path and stream of the library file while it is being written
static const char* gOutPath = NULL;
static FILE* gOutFile = NULL;


void Archive_DiscardPartialWrite(void)
{
    if (gOutPath) {
        if (gOutFile) {
            fclose(gOutFile);
            gOutFile = NULL;
        }
        remove(gOutPath);
        gOutPath = NULL;
    }
}


static void* malloc_require(size_t size, bool doClear)
{
    // Never ask for 0 bytes: malloc(0) may legally return NULL
    void* p = malloc((size > 0) ? size : 1);

    if (p == NULL) {
        fatal("Out of memory");
        // NOT REACHED
    }

    if (doClear) {
        memset(p, 0, size);
    }

    return p;
}

static char* stralloc_require(const char* str, size_t len)
{
    char* p = (char*) malloc(len + 1);

    if (p == NULL) {
        fatal("Out of memory");
        // NOT REACHED
    }

    memcpy(p, str, len);
    p[len] = '\0';

    return p;
}

// Writes 'val' in the given radix (8 or 10) to 'buffer' without a terminating
// NUL. 'bufsiz' is the width of the ar header field.
static void utoa_unterminated(size_t val, int radix, char* buffer, size_t bufsiz)
{
    char digits[24];
    const int ndigits = snprintf(digits, sizeof(digits), (radix == 8) ? "%zo" : "%zu", val);

    if (ndigits < 0 || (size_t)ndigits > bufsiz) {
        fatal("Value %zu does not fit into an archive header field", val);
        // NOT REACHED
    }

    memcpy(buffer, digits, (size_t)ndigits);
}

// Copies the fixed width, not NUL terminated archive header field 'field' of
// width 'len' to a NUL terminated buffer and parses it as a number in the
// given radix. Trailing spaces are ignored. Returns false if the field doesn't
// hold a valid number. A field that is all spaces is accepted and returns 0 if
// 'allowBlank' is true.
static bool parse_number_field(const char* field, size_t len, int radix, bool allowBlank, unsigned long long* pOutVal)
{
    char buf[AR_MAX_MEMBER_NAME_LENGTH + 1];
    char* ep;

    assert(len < sizeof(buf));
    memcpy(buf, field, len);
    buf[len] = '\0';

    // Trim trailing spaces
    while (len > 0 && buf[len - 1] == ' ') {
        buf[--len] = '\0';
    }
    if (len == 0 && allowBlank) {
        *pOutVal = 0;
        return true;
    }
    if (len == 0 || !isdigit((unsigned char)buf[0])) {
        return false;
    }

    errno = 0;
    const unsigned long long val = strtoull(buf, &ep, radix);
    if (*ep != '\0' || errno == ERANGE) {
        return false;
    }

    *pOutVal = val;
    return true;
}

// Parses a decimal size field. Returns false if the field doesn't hold a valid
// number or the number doesn't fit into a size_t.
static bool parse_field(const char* field, size_t len, size_t* pOutVal)
{
    unsigned long long val;

    if (!parse_number_field(field, len, 10, false, &val) || val > SIZE_MAX) {
        return false;
    }

    *pOutVal = (size_t)val;
    return true;
}

// Parses an uid, gid or mode field. Blank fields are treated as 0.
static bool parse_uint_field(const char* field, size_t len, int radix, unsigned int* pOutVal)
{
    unsigned long long val;

    if (!parse_number_field(field, len, radix, true, &val) || val > UINT_MAX) {
        return false;
    }

    *pOutVal = (unsigned int)val;
    return true;
}

static FILE* open_require(const char* filename, const char* mode)
{
    FILE* s = fopen(filename, mode);

    if (s == NULL) {
        fatal("Unable to open '%s': %s", filename, strerror(errno));
        // NOT REACHED
    }
    return s;
}

static void fread_require(void* data, size_t size, FILE* s, const char* path)
{
    if (size > 0 && fread(data, size, 1, s) < 1) {
        if (feof(s)) {
            fatal("%s: unexpected end of file", path);
        }
        else {
            fatal("%s: read error: %s", path, strerror(errno));
        }
        // NOT REACHED
    }
}

static void fwrite_require(const void* data, size_t size, FILE* s, const char* path)
{
    if (size > 0 && fwrite(data, size, 1, s) < 1) {
        fatal("%s: write error: %s", path, strerror(errno));
        // NOT REACHED
    }
}

// Largest uid/gid that fits into the 6 digit wide ar header fields
#define AR_MAX_ID   999999u

// Sets the modification time, user id and group id of 'pMember' to the ones of
// the file at 'path'. The modification time is in seconds since 1970-01-01
// 00:00:00 UTC and 0 for times before 1970. The user and group ids are always 0
// on Windows since it has no POSIX ids. An id that doesn't fit into the ar
// header field is recorded as 0.
static void setAttributesFromFile(ArchiveMember* pMember, const char* path)
{
#if defined(_WIN32)
    struct _stat64 st;

    if (_stat64(path, &st) != 0) {
        fatal("%s: %s", path, strerror(errno));
        // NOT REACHED
    }

    pMember->uid = 0;
    pMember->gid = 0;
#else
    struct stat st;

    if (stat(path, &st) != 0) {
        fatal("%s: %s", path, strerror(errno));
        // NOT REACHED
    }

    pMember->uid = (st.st_uid <= AR_MAX_ID) ? (unsigned int)st.st_uid : 0;
    pMember->gid = (st.st_gid <= AR_MAX_ID) ? (unsigned int)st.st_gid : 0;
#endif

    pMember->mtime = (st.st_mtime > 0) ? (unsigned long long)st.st_mtime : 0;
}

// Sets the access and modification time of the file at 'path' to 'mtime'
// (seconds since 1970-01-01 00:00:00 UTC)
static void setFileModificationTime(const char* path, unsigned long long mtime)
{
#if defined(_WIN32)
    struct __utimbuf64 tb;

    tb.actime = (__time64_t)mtime;
    tb.modtime = (__time64_t)mtime;
    if (_utime64(path, &tb) != 0) {
#else
    struct utimbuf tb;

    tb.actime = (time_t)mtime;
    tb.modtime = (time_t)mtime;
    if (utime(path, &tb) != 0) {
#endif
        fatal("%s: unable to set the modification time: %s", path, strerror(errno));
        // NOT REACHED
    }
}

static char* createFilenameFromPath(const char* path)
{
    const char* pathFilename = strrchr(path, '/');
    if (pathFilename == NULL) pathFilename = strrchr(path, '\\');
    pathFilename = (pathFilename) ? pathFilename + 1 : path;
    const size_t filenameLength = strlen(pathFilename);
    char* filename = malloc_require(filenameLength + 1, false);
    memcpy(filename, pathFilename, filenameLength);
    filename[filenameLength] = '\0';

    return filename;
}


////////////////////////////////////////////////////////////////////////////////
// Archive
////////////////////////////////////////////////////////////////////////////////

ArchiveMember* ArchiveMember_CreateFromPath(const char* objPath)
{
    ArchiveMember* pMember = (ArchiveMember*) malloc_require(sizeof(ArchiveMember), true);
    
    pMember->name = createFilenameFromPath(objPath);
    pMember->longStringOffset = 0;
    pMember->mode = AR_DEFAULT_MODE;
    setAttributesFromFile(pMember, objPath);

    FILE* s = open_require(objPath, "rb");
    const int r0 = fseek(s, 0, SEEK_END);
    const long size = (r0 == 0) ? ftell(s) : -1;
    if (size < 0 || fseek(s, 0, SEEK_SET) != 0) {
        fatal("%s: I/O error: %s", objPath, strerror(errno));
        // NOT REACHED
    }

    pMember->size = (size_t)size;
    pMember->data = malloc_require(pMember->size, false);
    fread_require(pMember->data, pMember->size, s, objPath);
    fclose(s);

    return pMember;
}

// Parses the member header 'hdr'. Returns the size of the member as recorded
// in the header (including a BSD long name but without the padding byte).
static size_t _ArchiveMember_ParseHeader(ArchiveMember* pMember, Archive* pArchive, const ArMemberHeader* hdr, FILE* s, const char* path)
{
    size_t nameLen;
    const char* pName;
    size_t hdrSize;

    // Get the data size
    if (!parse_field(hdr->size, AR_SIZE_LENGTH, &hdrSize)) {
        fatal("%s: corrupt library file", path);
        // NOT REACHED
    }
    pMember->size = hdrSize;


    // Get the meta data. Some ar implementations leave these fields blank for
    // the special members
    if (!parse_number_field(hdr->mtime, AR_MTIME_LENGTH, 10, true, &pMember->mtime)
        || !parse_uint_field(hdr->uid, AR_UID_LENGTH, 10, &pMember->uid)
        || !parse_uint_field(hdr->gid, AR_GID_LENGTH, 10, &pMember->gid)
        || !parse_uint_field(hdr->mode, AR_MODE_LENGTH, 8, &pMember->mode)) {
        fatal("%s: corrupt library file", path);
        // NOT REACHED
    }


    // Get the member name. Note that the pMember->size may have to be reduced
    // by the member name length in some cases
    if (pArchive->longStrings && hdr->name[0] == '/' && isdigit((unsigned char)hdr->name[1])) {
        // System V.4 long name
        const ArchiveMember* ls = pArchive->longStrings;

        if (!parse_field(&hdr->name[1], AR_MAX_MEMBER_NAME_LENGTH - 1, &pMember->longStringOffset)
            || pMember->longStringOffset >= ls->size) {
            fatal("%s: corrupt library file", path);
            // NOT REACHED
        }

        // System V.4 terminates a name with '/\n' and Windows (COFF) with '\0'
        const char* p = &ls->data[pMember->longStringOffset];
        const char* pEnd = &ls->data[ls->size];
        const char* ep = p;
        while (ep < pEnd && *ep != '\0' && !(*ep == '/' && ep + 1 < pEnd && *(ep + 1) == '\012')) {
            ep++;
        }
        nameLen = ep - p;
        pName = p;
    }
    else if (hdr->name[0] == '#' && hdr->name[1] == '1' && hdr->name[2] == '/' && isdigit((unsigned char)hdr->name[3])) {
        // BSD long name
        if (!parse_field(&hdr->name[3], AR_MAX_MEMBER_NAME_LENGTH - 3, &nameLen)
            || nameLen == 0 || nameLen > pMember->size) {
            fatal("%s: corrupt library file", path);
            // NOT REACHED
        }

        pMember->name = (char*) malloc_require(nameLen + 1, false);
        fread_require(pMember->name, nameLen, s, path);
        pMember->name[nameLen] = '\0';
        pMember->longStringOffset = 0;
        pMember->size -= nameLen;

        nameLen = 0;
        pName = NULL;
    }
    else {
        // Short name or one of the special names
        pMember->longStringOffset = 0;
        nameLen = AR_MAX_MEMBER_NAME_LENGTH;
        for (int i = AR_MAX_MEMBER_NAME_LENGTH - 1; i >= 0; i--) {
            if (hdr->name[i] != ' ') {
                if (hdr->name[i] == '/') {
                    if (i == 0 || (i == 1 && hdr->name[0] == '/')) {
                        // Preserve the special names '/' and '//' because we need more needless complexity for the sake of complexity
                        ;
                    } else {
                        nameLen--;
                    }
                }
                break;
            }
            nameLen--;
        }
        pName = hdr->name;
    }

    if (pName) {
        if (nameLen == 0) {
            fatal("%s: corrupt library file", path);
            // NOT REACHED
        }

        pMember->name = stralloc_require(pName, nameLen);
    }

    return hdrSize;
}

static ArchiveMember* ArchiveMember_CreateFromArchive(Archive* pArchive, FILE* s, const char* path)
{
    ArMemberHeader  hdr;

    const size_t nRead = fread(&hdr, sizeof(hdr), 1, s);
    if (nRead == 0) {
        if (feof(s)) {
            return NULL;
        } else {
            fatal("%s: read error: %s", path, strerror(errno));
            // NOT REACHED
        }
    }
    if (strncmp(hdr.eol, AR_EOL, 2)) {
        fatal("%s: corrupt library file", path);
        // NOT REACHED
    }

    ArchiveMember* pMember = (ArchiveMember*) malloc_require(sizeof(ArchiveMember), true);


    // Parse the meta information from the archive member header.
    const size_t hdrSize = _ArchiveMember_ParseHeader(pMember, pArchive, &hdr, s, path);


    // Get the data
    pMember->data = malloc_require(pMember->size, false);
    fread_require(pMember->data, pMember->size, s, path);


    // Skip the padding byte that follows a member with an odd size
    if (AR_PADDED_SIZE(hdrSize) > hdrSize) {
        if (fgetc(s) == EOF && ferror(s)) {
            fatal("%s: read error: %s", path, strerror(errno));
            // NOT REACHED
        }
    }

    return pMember;
}

static bool ArchiveMember_IsLongStrings(ArchiveMember* pMember)
{
    return !strcmp(pMember->name, AR_LONG_STRINGS_MEMBER_NAME);
}

static bool ArchiveMember_IsSymbolTable(ArchiveMember* pMember)
{
    return !strcmp(pMember->name, AR_SYMBOLS_MEMBER_NAME_BSD) || !strcmp(pMember->name, AR_SYMBOLS_MEMBER_NAME_ELF);
}

void ArchiveMember_Destroy(ArchiveMember* pMember)
{
    if (pMember) {
        free(pMember->name);
        pMember->name = NULL;
        free(pMember->data);
        pMember->data = NULL;
        free(pMember);
    }
}


static void Archive_InsertMemberAt(Archive* pArchive, ArchiveMember* pMember, size_t idx)
{
    if (pArchive->count == pArchive->capacity) {
        size_t newCapacity = pArchive->capacity * 2;
        ArchiveMember** newMembers = malloc_require(sizeof(void*) * newCapacity, false);

        memcpy(newMembers, pArchive->members, pArchive->count * sizeof(void*));
        free(pArchive->members);
        pArchive->members = newMembers;
        pArchive->capacity = newCapacity;
    }

    if (idx < pArchive->count) {
        memmove(&pArchive->members[idx + 1], &pArchive->members[idx], (pArchive->count - idx) * sizeof(void*));
    }
    pArchive->members[idx] = pMember;
    pArchive->count++;
}

void Archive_AddMember(Archive* pArchive, ArchiveMember* pMember)
{
    Archive_InsertMemberAt(pArchive, pMember, pArchive->count);
}

void Archive_AddOrReplaceMember(Archive* pArchive, ArchiveMember* pMember)
{
    for (size_t i = 0; i < pArchive->count; i++) {
        if (!strcmp(pArchive->members[i]->name, pMember->name)) {
            ArchiveMember_Destroy(pArchive->members[i]);
            pArchive->members[i] = pMember;
            return;
        }
    }

    Archive_AddMember(pArchive, pMember);
}

bool Archive_RemoveMemberForPath(Archive* pArchive, const char* objPath)
{
    char* name = createFilenameFromPath(objPath);
    bool found = false;

    for (size_t i = 0; i < pArchive->count; i++) {
        if (!strcmp(pArchive->members[i]->name, name)) {
            ArchiveMember_Destroy(pArchive->members[i]);
            memmove(&pArchive->members[i], &pArchive->members[i + 1], (pArchive->count - i - 1) * sizeof(void*));
            pArchive->count--;
            found = true;
            break;
        }
    }

    free(name);
    return found;
}

ArchiveMember* Archive_FindMember(Archive* pArchive, const char* name)
{
    for (size_t i = 0; i < pArchive->count; i++) {
        if (!strcmp(pArchive->members[i]->name, name)) {
            return pArchive->members[i];
        }
    }

    return NULL;
}

Archive* Archive_Create(void)
{
    Archive* pArchive = malloc_require(sizeof(Archive), true);

    pArchive->count = 0;
    pArchive->capacity = 8;
    pArchive->members = malloc_require(sizeof(void*) * pArchive->capacity, false);

    return pArchive;
}

Archive* Archive_CreateFromPath(const char* path)
{
    FILE* s = open_require(path, "rb");
    ArFileHeader hdr;

    // Read the header
    fread_require(&hdr, sizeof(hdr), s, path);
    if (strncmp(hdr.magic, AR_MAGIC, 8)) {
        fatal("%s: not a library file", path);
        // NOT REACHED
    }

    Archive* pArchive = Archive_Create();


    // Read the archive members
    for (;;) {
        ArchiveMember* pMember = ArchiveMember_CreateFromArchive(pArchive, s, path);

        if (pMember == NULL) {
            break;
        }
        else if (ArchiveMember_IsLongStrings(pMember)) {
            pArchive->longStrings = pMember;
        }
        else if (ArchiveMember_IsSymbolTable(pMember)) {
            pArchive->symbolTable = pMember;
        }
        else {
            Archive_AddMember(pArchive, pMember);
        }
    }

    fclose(s);

    return pArchive;
}

void Archive_Destroy(Archive* pArchive)
{
    if (pArchive) {
        for (size_t i = 0; i < pArchive->count; i++) {
            ArchiveMember_Destroy(pArchive->members[i]);
            pArchive->members[i] = NULL;
        }
        free(pArchive->members);
        pArchive->members = NULL;
        ArchiveMember_Destroy(pArchive->longStrings);
        pArchive->longStrings = NULL;
        ArchiveMember_Destroy(pArchive->symbolTable);
        pArchive->symbolTable = NULL;
        free(pArchive);
    }
}

static void Archive_GenerateLongStrings(Archive* pArchive)
{
    char* pLongStrings = NULL;
    size_t count = 0;
    size_t capacity = 0;

    for (size_t i = 0; i < pArchive->count; i++) {
        ArchiveMember* pMember = pArchive->members[i];
        const size_t nameLen = strlen(pMember->name);

        if (nameLen > AR_MAX_MEMBER_NAME_LENGTH) {
            if (count == capacity) {
                const size_t newCapacity = (capacity + nameLen + 2 < capacity * 2) ? capacity * 2 : capacity + nameLen + 2;
                char* pNewStrings = (char*) malloc_require(newCapacity, false);

                if (count > 0) {
                    memcpy(pNewStrings, pLongStrings, count);
                }
                free(pLongStrings);
                pLongStrings = pNewStrings;
                capacity = newCapacity;
            }

            memcpy(&pLongStrings[count], pMember->name, nameLen);
            memcpy(&pLongStrings[count + nameLen], "/\012", 2);
            pMember->longStringOffset = count;
            count += nameLen;
            count += 2;
        }
    }

    if (count > 0) {
        ArchiveMember* pMember = (ArchiveMember*) malloc_require(sizeof(ArchiveMember), true);
        pMember->name = stralloc_require(AR_LONG_STRINGS_MEMBER_NAME, strlen(AR_LONG_STRINGS_MEMBER_NAME));
        pMember->longStringOffset = 0;
        pMember->mode = AR_DEFAULT_MODE;
        pMember->data = pLongStrings;
        pMember->size = count;
        pArchive->longStrings = pMember;
    }
}

static void ArchiveMember_Write(ArchiveMember* pMember, FILE* s, const char* path, LongNameFormat longNameFormat)
{
    ArMemberHeader hdr;
    const size_t nameLen = strlen(pMember->name);
    size_t memberSize = pMember->size;
    bool isExtendedName = false; 

    memset(&hdr, ' ', sizeof(hdr));
    
    switch (longNameFormat) {
        case kLongNameFormat_SystemV4:
            if (nameLen > AR_MAX_MEMBER_NAME_LENGTH) {
                hdr.name[0] = '/';
                utoa_unterminated(pMember->longStringOffset, 10, &hdr.name[1], AR_MAX_MEMBER_NAME_LENGTH - 1);
            } else {
                memcpy(&hdr.name, pMember->name, nameLen);
                if (nameLen < AR_MAX_MEMBER_NAME_LENGTH) {
                    hdr.name[nameLen] = '/';
                }
            }
            break;

        case kLongNameFormat_BSD: {
            bool hasSpace = false;
            for (size_t i = 0; i < nameLen; i++) {
                if (isspace((unsigned char)pMember->name[i])) {
                    hasSpace = true;
                    break;
                }
            }
            if (hasSpace || nameLen > AR_MAX_MEMBER_NAME_LENGTH) {
                memcpy(hdr.name, "#1/", 3);
                utoa_unterminated(nameLen, 10, &hdr.name[3], AR_MAX_MEMBER_NAME_LENGTH - 3);
                memberSize += nameLen;
                isExtendedName = true;
            } else {
                memcpy(&hdr.name, pMember->name, nameLen);
            }
            break;
        }

        default:
            abort();
            break;
    }

    utoa_unterminated((size_t)pMember->mtime, 10, hdr.mtime, AR_MTIME_LENGTH);
    utoa_unterminated(pMember->uid, 10, hdr.uid, AR_UID_LENGTH);
    utoa_unterminated(pMember->gid, 10, hdr.gid, AR_GID_LENGTH);
    utoa_unterminated(pMember->mode, 8, hdr.mode, AR_MODE_LENGTH);   // The mode is stored as an octal number
    utoa_unterminated(memberSize, 10, hdr.size, AR_SIZE_LENGTH);
    memcpy(hdr.eol, AR_EOL, AR_EOL_LENGTH);

    fwrite_require(&hdr, sizeof(hdr), s, path);

    if (longNameFormat == kLongNameFormat_BSD && isExtendedName) {
        fwrite_require(pMember->name, nameLen, s, path);
    }

    fwrite_require(pMember->data, pMember->size, s, path);
    if (AR_PADDED_SIZE(memberSize) > memberSize) {
        fwrite_require("\012", 1, s, path);
    }
}

// Write a System V.4 style archive 
void Archive_Write(Archive* pArchive, const char* libPath, LongNameFormat longNameFormat)
{
    FILE* s = open_require(libPath, "wb");
    ArFileHeader hdr;

    gOutPath = libPath;
    gOutFile = s;

    memcpy(hdr.magic, AR_MAGIC, 8);
    fwrite_require(&hdr, sizeof(hdr), s, libPath);

    // XXX add support for symbol tables one day

    if (longNameFormat == kLongNameFormat_SystemV4) {
        if (pArchive->longStrings == NULL) {
            Archive_GenerateLongStrings(pArchive);
        }

        if (pArchive->longStrings) {
            ArchiveMember_Write(pArchive->longStrings, s, libPath, longNameFormat);
        }
    }

    for (size_t i = 0; i < pArchive->count; i++) {
        ArchiveMember_Write(pArchive->members[i], s, libPath, longNameFormat);
    }

    gOutFile = NULL;
    if (fclose(s) != 0) {
        fatal("%s: write error: %s", libPath, strerror(errno));
        // NOT REACHED
    }
    gOutPath = NULL;
}

bool ArchiveMember_IsSafeFilename(const ArchiveMember* pMember)
{
    const char* name = pMember->name;

    if (*name == '\0' || !strcmp(name, ".") || !strcmp(name, "..")) {
        return false;
    }
    if (strchr(name, '/') || strchr(name, '\\') || strchr(name, ':')) {
        return false;
    }
    return true;
}

void ArchiveMember_Extract(const ArchiveMember* pMember, bool restoreModificationTime)
{
    const char* path = pMember->name;

    if (!ArchiveMember_IsSafeFilename(pMember)) {
        fatal("'%s': member name is not a plain filename", path);
        // NOT REACHED
    }

    FILE* s = open_require(path, "wb");

    gOutPath = path;
    gOutFile = s;

    fwrite_require(pMember->data, pMember->size, s, path);

    gOutFile = NULL;
    if (fclose(s) != 0) {
        fatal("%s: write error: %s", path, strerror(errno));
        // NOT REACHED
    }
    gOutPath = NULL;

    // Restore the modification time that was recorded in the archive if
    // requested. Otherwise the file keeps its creation time
    if (restoreModificationTime) {
        setFileModificationTime(path, pMember->mtime);
    }
}
