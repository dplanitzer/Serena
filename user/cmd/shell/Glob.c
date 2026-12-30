// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Glob.h"
#include "Utilities.h"
#include "VM.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>
#include <uchar.h>
#include <serena/dir.h>
#include <serena/file.h>

#define INITIAL_MATCHES_CAPACITY    16


////////////////////////////////////////////////////////////////////////////////
// MARK: Matching a Name
////////////////////////////////////////////////////////////////////////////////

typedef struct CharacterClass {
    const char* _Nonnull    name;
    int                     (*contains)(int ch);
} CharacterClass;

static const CharacterClass gCharacterClasses[] = {
    {"alnum", isalnum},
    {"alpha", isalpha},
    {"blank", isblank},
    {"digit", isdigit},
    {"lower", islower},
    {"punct", ispunct},
    {"space", isspace},
    {"upper", isupper},
    {"xdigit", isxdigit},
    {NULL, NULL}
};


// Returns the character at '*pStr' and moves '*pStr' behind it. The string must not be
// empty. A byte that isn't valid UTF-8 counts as a character that is only equal to itself.
static uint32_t next_char(const char* _Nonnull * _Nonnull pStr)
{
    const char* str = *pStr;
    const unsigned char b = (unsigned char)*str;
    mbstate_t mbs = {0};
    char32_t ch;

    if (b < 0x80) {
        *pStr = str + 1;
        return b;
    }

    // Doesn't read past the end of the string because a nul is never part of a character
    const size_t len = mbrtoc32(&ch, str, MB_LEN_MAX, &mbs);
    if (len == 0 || len > MB_LEN_MAX) {
        *pStr = str + 1;
        return 0x80000000ul | b;
    }

    *pStr = str + len;
    return ch;
}

// Same as next_char(), but for a character of a pattern that may be escaped.
static uint32_t next_pattern_char(const char* _Nonnull * _Nonnull pStr, const char* _Nonnull end)
{
    if (**pStr == '\\' && *pStr + 1 < end) {
        (*pStr)++;
    }
    return next_char(pStr);
}

// Returns the class if there is something like '[:digit:]' at 'str' and NULL otherwise.
static const CharacterClass* _Nullable get_class(const char* _Nonnull str, const char* _Nonnull end, size_t* _Nonnull pOutLength)
{
    const size_t avail = end - str;

    if (avail < 4 || str[0] != '[' || str[1] != ':') {
        return NULL;
    }

    for (const CharacterClass* cp = gCharacterClasses; cp->name; cp++) {
        const size_t len = strlen(cp->name);

        if (avail >= len + 4 && !memcmp(&str[2], cp->name, len) && str[len + 2] == ':' && str[len + 3] == ']') {
            *pOutLength = len + 4;
            return cp;
        }
    }
    return NULL;
}

// Returns the ']' that ends a set or NULL if there is none. 'str' points to the first
// character behind the '['. A ']' at the beginning of a set belongs to the set.
static const char* _Nullable get_set_end(const char* _Nonnull str, const char* _Nonnull end)
{
    bool isFirst = true;

    if (str < end && (*str == '!' || *str == '^')) {
        str++;
    }

    while (str < end) {
        size_t len = 1;

        if (*str == ']' && !isFirst) {
            return str;
        }
        if (*str == '\\' && str + 1 < end) {
            len = 2;
        }
        else {
            (void)get_class(str, end, &len);
        }

        str += len;
        isFirst = false;
    }
    return NULL;
}

// 'str' points to the first character behind the '[' and 'end' to the ']'.
static bool set_matches(const char* _Nonnull str, const char* _Nonnull end, uint32_t ch)
{
    const bool isNegated = (*str == '!' || *str == '^') ? true : false;
    bool isFound = false;

    if (isNegated) {
        str++;
    }

    while (str < end && !isFound) {
        size_t len;
        const CharacterClass* cp = get_class(str, end, &len);

        if (cp) {
            isFound = (ch < 0x80 && cp->contains((int)ch)) ? true : false;
            str += len;
            continue;
        }

        const uint32_t first = next_pattern_char(&str, end);
        uint32_t last = first;

        // A '-' at the end is an ordinary character
        if (str + 1 < end && *str == '-') {
            str++;
            last = next_pattern_char(&str, end);
        }
        isFound = (ch >= first && ch <= last) ? true : false;
    }

    return (isFound != isNegated) ? true : false;
}

bool Glob_MatchesName(const char* _Nonnull pattern, size_t patternLength, const char* _Nonnull name)
{
    const char* pat = pattern;
    const char* end = pattern + patternLength;
    const char* starPat = NULL;     // Pattern behind the most recent '*'
    const char* starName = NULL;    // Text behind the part of the name that this '*' covers

    while (*name != '\0') {
        const char* nextPat = pat;
        const char* nextName = name;
        const uint32_t ch = next_char(&nextName);
        bool isMatch = false;

        if (pat < end) {
            const char* setEnd = (*pat == '[') ? get_set_end(pat + 1, end) : NULL;

            if (*pat == '*') {
                pat++;
                starPat = pat;
                starName = name;
                continue;
            }

            if (*pat == '?') {
                nextPat++;
                isMatch = true;
            }
            else if (setEnd) {
                nextPat = setEnd + 1;
                isMatch = set_matches(pat + 1, setEnd, ch);
            }
            else {
                isMatch = (next_pattern_char(&nextPat, end) == ch) ? true : false;
            }
        }

        if (isMatch) {
            pat = nextPat;
            name = nextName;
        }
        else if (starPat) {
            // Try again with a '*' that covers one more character. There is no need to go
            // back to an earlier '*'
            (void)next_char(&starName);
            name = starName;
            pat = starPat;
        }
        else {
            return false;
        }
    }

    while (pat < end && *pat == '*') {
        pat++;
    }
    return (pat == end) ? true : false;
}

// Returns false if the pattern only matches a single text.
static bool has_wildcard(const char* _Nonnull pattern, size_t len)
{
    const char* end = pattern + len;

    for (const char* pat = pattern; pat < end; pat++) {
        if (*pat == '\\') {
            pat++;
        }
        else if (*pat == '*' || *pat == '?' || (*pat == '[' && get_set_end(pat + 1, end))) {
            return true;
        }
    }
    return false;
}


bool Glob_HasWildcard(const char* _Nonnull pattern)
{
    // A set can't contain a '/'. So look at the components one by one
    while (*pattern != '\0') {
        const size_t len = strcspn(pattern, "/");

        if (has_wildcard(pattern, len)) {
            return true;
        }
        pattern += len;
        pattern += strspn(pattern, "/");
    }
    return false;
}

char* _Nonnull Glob_CopyEscaped(const char* _Nonnull text, bool isQuoted)
{
    const char* special = (isQuoted) ? "\\*?[]!^-" : "\\";
    char* pattern = malloc(2 * strlen(text) + 1);
    char* dst = pattern;

    for (const char* src = text; *src != '\0'; src++) {
        if (strchr(special, *src)) {
            *dst++ = '\\';
        }
        *dst++ = *src;
    }
    *dst = '\0';

    return pattern;
}

void Glob_RemoveEscapes(char* _Nonnull pattern)
{
    const char* src = pattern;
    char* dst = pattern;

    while (*src != '\0') {
        if (src[0] == '\\' && src[1] != '\0') {
            src++;
        }
        *dst++ = *src++;
    }
    *dst = '\0';
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Matches
////////////////////////////////////////////////////////////////////////////////

void GlobMatches_Init(GlobMatches* _Nonnull self)
{
    self->values = NULL;
    self->count = 0;
    self->capacity = 0;
}

void GlobMatches_Deinit(GlobMatches* _Nonnull self)
{
    for (size_t i = 0; i < self->count; i++) {
        Value_Deinit(&self->values[i]);
    }
    free(self->values);
    GlobMatches_Init(self);
}

static int GlobMatches_Add(GlobMatches* _Nonnull self, const char* _Nonnull path)
{
    if (self->count == self->capacity) {
        const size_t newCapacity = (self->capacity > 0) ? self->capacity * 2 : INITIAL_MATCHES_CAPACITY;
        Value* newValues = realloc(self->values, newCapacity * sizeof(Value));

        if (newValues == NULL) {
            return ENOMEM;
        }
        self->values = newValues;
        self->capacity = newCapacity;
    }

    Value_InitCString(&self->values[self->count++], path, 0);
    return 0;
}

static int compare_paths(const void* _Nonnull lhs, const void* _Nonnull rhs)
{
    return strcmp(Value_GetCharacters(lhs), Value_GetCharacters(rhs));
}

// Sorts the matches from 'first' on and removes duplicates. A pattern with more than one
// '**' may find a file more than once.
static void GlobMatches_Sort(GlobMatches* _Nonnull self, size_t first)
{
    size_t count = first;

    if (self->count - first < 2) {
        return;
    }

    qsort(&self->values[first], self->count - first, sizeof(Value), compare_paths);

    for (size_t i = first; i < self->count; i++) {
        if (count > first && compare_paths(&self->values[count - 1], &self->values[i]) == 0) {
            Value_Deinit(&self->values[i]);
        }
        else {
            self->values[count++] = self->values[i];
        }
    }
    self->count = count;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Finding Files
////////////////////////////////////////////////////////////////////////////////

typedef struct Glob {
    VM* _Nonnull            vm;
    GlobMatches* _Nonnull   matches;
    int                     skipError;  // Why a directory was skipped. 0 if this hasn't happened
    size_t                  length;
    char                    path[PATH_MAX];     // The part of the path that was already found. Ends with a '/' if a name should follow
} Glob;

static int Glob_FindComponents(Glob* _Nonnull self, const char* _Nonnull pattern);


static void Glob_Truncate(Glob* _Nonnull self, size_t length)
{
    self->length = length;
    self->path[length] = '\0';
}

static int Glob_AppendChar(Glob* _Nonnull self, char ch)
{
    if (self->length + 1 >= sizeof(self->path)) {
        return ENAMETOOLONG;
    }
    self->path[self->length] = ch;
    Glob_Truncate(self, self->length + 1);
    return 0;
}

static int Glob_AppendName(Glob* _Nonnull self, const char* _Nonnull name)
{
    const size_t len = strlen(name);

    if (self->length + len >= sizeof(self->path)) {
        return ENAMETOOLONG;
    }
    memcpy(&self->path[self->length], name, len);
    Glob_Truncate(self, self->length + len);
    return 0;
}

// Decides what to do if the file system has returned the error 'err'. Returns 0 if the
// search should go on with the next file.
static int Glob_SkipError(Glob* _Nonnull self, int err)
{
    switch (err) {
        case ENOENT:
        case ENOTDIR:
            // Not a match. E.g. we have looked for 'a/b' and 'a' is a file
            return 0;

        case EACCESS:
        case EPERM:
            self->skipError = err;
            return 0;

        default:
            return err;
    }
}

// Opens the directory at the current path. The directory is NULL if it should be skipped.
static int Glob_OpenDirectory(Glob* _Nonnull self, dir_t _Nullable * _Nonnull pOutDir)
{
    *pOutDir = NULL;

    if (Interrupt_IsRaised(&self->vm->interrupt)) {
        return EINTERRUPTED;
    }

    *pOutDir = fs_open_directory(self->vm->wd, (self->length > 0) ? self->path : ".");
    return (*pOutDir) ? 0 : Glob_SkipError(self, errno);
}

static int Glob_AddMatch(Glob* _Nonnull self)
{
    // No command should mistake the path for an option
    if (self->path[0] == '-') {
        if (self->length + 2 >= sizeof(self->path)) {
            return ENAMETOOLONG;
        }

        char* path = malloc(self->length + 3);
        if (path == NULL) {
            return ENOMEM;
        }
        strcpy(path, "./");
        strcat(path, self->path);

        const int err = GlobMatches_Add(self->matches, path);
        free(path);
        return err;
    }

    return GlobMatches_Add(self->matches, self->path);
}

// Adds the current path if it exists.
static int Glob_AddMatchIfExists(Glob* _Nonnull self)
{
    fs_attr_t attr;

    if (self->length == 0) {
        return 0;
    }
    return (fs_attr(self->vm->wd, self->path, &attr) == 0) ? Glob_AddMatch(self) : Glob_SkipError(self, errno);
}

static int Glob_IsDirectory(Glob* _Nonnull self, bool* _Nonnull pOutResult)
{
    fs_attr_t attr;

    *pOutResult = false;
    if (fs_attr(self->vm->wd, self->path, &attr) != 0) {
        return Glob_SkipError(self, errno);
    }

    *pOutResult = (attr.file_type == FS_FTYPE_DIR) ? true : false;
    return 0;
}

// Finds the names in the current directory that match the first component of 'pattern', which
// is 'len' bytes long.
static int Glob_FindNames(Glob* _Nonnull self, const char* _Nonnull pattern, size_t len)
{
    const size_t savedLength = self->length;
    const char* rest = pattern + len;
    const dir_entry_t* dep;
    dir_t dir;
    int r = 0;

    int err = Glob_OpenDirectory(self, &dir);
    if (dir == NULL) {
        return err;
    }

    while (err == 0 && (r = dir_next(dir, &dep)) == 0) {
        const char* name = dep->name;

        if (name[0] == '.' && (pattern[0] != '.' || !strcmp(name, ".") || !strcmp(name, ".."))) {
            continue;
        }
        if (!Glob_MatchesName(pattern, len, name)) {
            continue;
        }

        err = Glob_AppendName(self, name);
        if (err == 0) {
            err = (*rest == '\0') ? Glob_AddMatch(self) : Glob_FindComponents(self, rest);
        }
        Glob_Truncate(self, savedLength);
    }
    if (err == 0 && r < 0) {
        err = errno;
    }

    dir_close(dir);
    return err;
}

// Looks for 'pattern' in the current directory and in all directories below it.
static int Glob_FindInTree(Glob* _Nonnull self, const char* _Nonnull pattern)
{
    const size_t savedLength = self->length;
    const dir_entry_t* dep;
    dir_t dir;
    int r = 0;

    if (is_stack_low(self->vm->stackLimit)) {
        return ETOODEEP;
    }

    int err = Glob_FindComponents(self, pattern);
    if (err != 0) {
        return err;
    }

    err = Glob_OpenDirectory(self, &dir);
    if (dir == NULL) {
        return err;
    }

    while (err == 0 && (r = dir_next(dir, &dep)) == 0) {
        bool isDir;

        if (dep->name[0] == '.') {
            continue;
        }

        err = Glob_AppendName(self, dep->name);
        if (err == 0) {
            // Note that a symbolic link is not a directory. So we can't end up in a cycle
            err = Glob_IsDirectory(self, &isDir);
        }
        if (err == 0 && isDir) {
            err = Glob_AppendChar(self, '/');
            if (err == 0) {
                err = Glob_FindInTree(self, pattern);
            }
        }
        Glob_Truncate(self, savedLength);
    }
    if (err == 0 && r < 0) {
        err = errno;
    }

    dir_close(dir);
    return err;
}

// Adds a component without wildcards to the path and continues with the next one.
static int Glob_FindPlainName(Glob* _Nonnull self, const char* _Nonnull pattern, size_t len)
{
    const size_t savedLength = self->length;
    int err = 0;

    for (size_t i = 0; i < len && err == 0; i++) {
        if (pattern[i] == '\\' && i + 1 < len) {
            i++;
        }
        err = Glob_AppendChar(self, pattern[i]);
    }
    if (err == 0) {
        err = Glob_FindComponents(self, pattern + len);
    }

    Glob_Truncate(self, savedLength);
    return err;
}

// Finds everything that matches 'pattern', starting at the current path. This is what is left
// of the whole pattern.
static int Glob_FindComponents(Glob* _Nonnull self, const char* _Nonnull pattern)
{
    const size_t savedLength = self->length;
    int err;

    if (is_stack_low(self->vm->stackLimit)) {
        return ETOODEEP;
    }

    if (*pattern == '\0') {
        return Glob_AddMatchIfExists(self);
    }

    if (*pattern == '/') {
        const char* rest = pattern + strspn(pattern, "/");

        if (*rest == '\0' && self->length > 0) {
            bool isDir;

            err = Glob_IsDirectory(self, &isDir);
            if (err != 0 || !isDir) {
                return err;
            }
        }

        err = Glob_AppendChar(self, '/');
        if (err == 0) {
            err = (*rest == '\0') ? Glob_AddMatch(self) : Glob_FindComponents(self, rest);
        }
        Glob_Truncate(self, savedLength);
        return err;
    }


    const size_t len = strcspn(pattern, "/");

    if (len == 2 && pattern[0] == '*' && pattern[1] == '*') {
        const char* rest = pattern + len;
        const char* next = rest + strspn(rest, "/");

        if (*next == '\0') {
            // A '**' at the end stands for everything inside of the directories
            next = (*rest == '/') ? "*/" : "*";
        }
        return Glob_FindInTree(self, next);
    }

    return (has_wildcard(pattern, len)) ? Glob_FindNames(self, pattern, len) : Glob_FindPlainName(self, pattern, len);
}

int Glob_Find(VM* _Nonnull vm, const char* _Nonnull pattern, GlobMatches* _Nonnull matches)
{
    const size_t first = matches->count;

    // Too big for the stack
    Glob* self = malloc(sizeof(Glob));
    if (self == NULL) {
        return ENOMEM;
    }

    self->vm = vm;
    self->matches = matches;
    self->skipError = 0;
    Glob_Truncate(self, 0);

    int err = Glob_FindComponents(self, pattern);
    if (err == 0 && matches->count == first) {
        err = self->skipError;
    }
    GlobMatches_Sort(matches, first);

    free(self);
    return err;
}
