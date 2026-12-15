//
//  ar.h
//  libtool
//
//  Created by Dietmar Planitzer on 12/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef AR_H
#define AR_H 1

#include <stdbool.h>
#include <stddef.h>

// An 'ar' without all the legacy stuff and things that aren't relevant to the
// use case of creating and maintaining static libraries.

#define AR_MAGIC                    "!<arch>\012"
#define AR_EOL                      "`\012"
#define AR_LONG_STRINGS_MEMBER_NAME "//"
#define AR_SYMBOLS_MEMBER_NAME_BSD  "__.SYMDEF"
#define AR_SYMBOLS_MEMBER_NAME_ELF  "/"
#define AR_PADDED_SIZE(s)   (((s) + 1ul) & ~1ul)

#define AR_MAX_MEMBER_NAME_LENGTH   16
#define AR_MTIME_LENGTH             12
#define AR_UID_LENGTH               6
#define AR_GID_LENGTH               6
#define AR_MODE_LENGTH              8
#define AR_SIZE_LENGTH              10
#define AR_EOL_LENGTH               2

// Mode of the members that libtool creates
#define AR_DEFAULT_MODE             0644

// How to write long names
typedef enum LongNameFormat {
    kLongNameFormat_SystemV4 = 0,
    kLongNameFormat_BSD
} LongNameFormat;

typedef struct ArFileHeader {
    char    magic[8];
} ArFileHeader;

typedef struct ArMemberHeader {
    char    name[AR_MAX_MEMBER_NAME_LENGTH];
    char    mtime[AR_MTIME_LENGTH];
    char    uid[AR_UID_LENGTH];
    char    gid[AR_GID_LENGTH];
    char    mode[AR_MODE_LENGTH];
    char    size[AR_SIZE_LENGTH];
    char    eol[AR_EOL_LENGTH];
} ArMemberHeader;


typedef struct ArchiveMember {
    char*   name;
    size_t  longStringOffset;   // Offset to the member name in the long_strings table if the name is a long string. Only valid if the archive has a long_strings table
    
    char*   data;               // Without padding \n
    size_t  size;

    unsigned long long  mtime;  // Modification time in seconds since 1970-01-01 00:00:00 UTC
    unsigned int        uid;
    unsigned int        gid;
    unsigned int        mode;   // Unix file type and permission bits
} ArchiveMember;

typedef struct Archive {
    ArchiveMember** members;
    size_t          capacity;
    size_t          count;
    ArchiveMember*  longStrings;    // Holds the long strings separated by '/\n'
    ArchiveMember*  symbolTable;
} Archive;


// Creates an archive member from the contents of the file at 'objPath'. The
// member name is the filename of 'objPath'. The member modification time, user
// id and group id are taken from the file (the ids are 0 on Windows).
extern ArchiveMember* ArchiveMember_CreateFromPath(const char* objPath);

// Frees a member that isn't owned by an archive
extern void ArchiveMember_Destroy(ArchiveMember* pMember);

// Creates an empty archive
extern Archive* Archive_Create(void);

// Reads the archive (static library) at 'path'
extern Archive* Archive_CreateFromPath(const char* path);

extern void Archive_Destroy(Archive* pArchive);

// Appends 'pMember' to the archive. The archive takes ownership of the member
extern void Archive_AddMember(Archive* pArchive, ArchiveMember* pMember);

// Replaces the member with the same name as 'pMember' or appends 'pMember' if
// the archive has no member with this name. The archive takes ownership of the
// member
extern void Archive_AddOrReplaceMember(Archive* pArchive, ArchiveMember* pMember);

// Removes the member whose name is the filename of 'objPath'. Returns true if
// the member was found and removed and false if the archive has no such member
extern bool Archive_RemoveMemberForPath(Archive* pArchive, const char* objPath);

// Returns the first member with the name 'name' or NULL if there is none
extern ArchiveMember* Archive_FindMember(Archive* pArchive, const char* name);

// Writes the archive to the file at 'libPath', replacing an existing file
extern void Archive_Write(Archive* pArchive, const char* libPath, LongNameFormat longNameFormat);

// Returns true if the member name is a plain filename that can be safely used
// to create a file in the current directory: not empty, not '.' or '..' and
// without path separators or drive letters.
extern bool ArchiveMember_IsSafeFilename(const ArchiveMember* pMember);

// Writes the contents of the member to a file in the current directory whose
// name is the member name. Replaces an existing file. The file gets the member
// modification time as its access and modification time if
// 'restoreModificationTime' is true. Otherwise it keeps the time at which it
// was written.
extern void ArchiveMember_Extract(const ArchiveMember* pMember, bool restoreModificationTime);

// Deletes a partially written file if Archive_Write() or ArchiveMember_Extract()
// is in progress.
// Called by fatal() so that a failed run doesn't leave a partial library
// behind that make would consider up to date.
extern void Archive_DiscardPartialWrite(void);


// Implemented by the tool: prints an error message and exits with a failure
// status. Calls Archive_DiscardPartialWrite() before exiting.
extern void fatal(const char* fmt, ...);

#endif /* AR_H */
