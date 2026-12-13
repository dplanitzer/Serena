//
//  putenv.c
//  libc
//
//  Created by Dietmar Planitzer on 9/15/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <ext/string.h>
#include <__stdlib.h>

// XXX We currently leak environment table entries because of the broken putenv() semantics

// The environment table that libc allocated. Only this table is ever modified,
// reallocated or freed. 'environ' may also point to the table that was passed to
// the process or to a table that the program assigned to 'environ' (POSIX allows
// this). Those tables are copied before they are modified.
static char** _Nullable __gOwnedEnviron;


// Returns true if the environment table entry 'entry' belongs to the variable
// 'name' with 'nameLen' characters. A broken entry without a value (e.g. "bla"
// instead of "bla=foo") matches too, so that it can be removed.
static bool __envmatch(const char* _Nonnull entry, const char* _Nonnull name, size_t nameLen)
{
    return strncmp(name, entry, nameLen) == 0 && (entry[nameLen] == '=' || entry[nameLen] == '\0');
}

// Returns the number of entries in the environment table without the
// terminating NULL entry.
static size_t __envcount(void)
{
    size_t n = 0;

    while (environ[n]) {
        n++;
    }
    return n;
}

// Makes sure that 'environ' points to the table that libc owns and that the table
// has room for 'nExtra' more entries. Copies the current table if libc doesn't own
// it. Returns the number of entries or -1 with errno set to ENOMEM.
static ssize_t __ownenv(size_t nExtra)
{
    const size_t n = __envcount();
    char** p;

    if (environ == __gOwnedEnviron) {
        if (nExtra == 0) {
            return n;
        }

        p = (char**) realloc(__gOwnedEnviron, sizeof(char*) * (n + nExtra + 1));
    }
    else {
        p = (char**) malloc(sizeof(char*) * (n + nExtra + 1));
        if (p) {
            memcpy(p, environ, sizeof(char*) * (n + 1));    // entries + NULL entry
        }
        // A previously owned table isn't freed here because the program replaced
        // it and may still hold a pointer to it.
    }

    if (p == NULL) {
        errno = ENOMEM;
        return -1;
    }

    __gOwnedEnviron = p;
    environ = p;

    return n;
}

// Removes all entries of the variable 'name' starting at the entry with index
// 'startIdx'. The table must be owned by libc.
static void __removeenv(const char * _Nonnull name, size_t nameLen, size_t startIdx)
{
    char** p = &environ[startIdx];

    // Keep in mind that a name may appear more than once in the environment
    while (*p) {
        if (__envmatch(*p, name, nameLen)) {
            // Move the following entries including the NULL entry down by one
            for (char** cp = p; *cp; cp++) {
                cp[0] = cp[1];
            }
        }
        else {
            p++;
        }
    }
}

// Like unsetenv() except that it does not validate 'name'. Note that at most
// 'nameLen' characters of 'name' are considered.
static int __unsetenv(const char * _Nonnull name, size_t nameLen)
{
    for (size_t i = 0; environ[i]; i++) {
        if (__envmatch(environ[i], name, nameLen)) {
            if (__ownenv(0) < 0) {
                return -1;
            }

            __removeenv(name, nameLen, i);
            break;
        }
    }

    return 0;
}

// Appends the given entry to the environment table.
static int __addenv(char* _Nonnull entry)
{
    const ssize_t n = __ownenv(1);

    if (n < 0) {
        return -1;
    }

    environ[n + 0] = entry;
    environ[n + 1] = NULL;

    return 0;
}

// Makes 'entry' the entry of the variable 'name' with 'nameLen' characters. It
// replaces the first existing entry of 'name' and removes all others. Otherwise
// it is appended to the table.
static int __setenventry(char* _Nonnull entry, const char* _Nonnull name, size_t nameLen)
{
    ssize_t idx;

    (void) __getenv(name, nameLen, &idx);
    if (idx < 0) {
        return __addenv(entry);
    }

    if (__ownenv(0) < 0) {
        return -1;
    }

    environ[idx] = entry;
    __removeenv(name, nameLen, idx + 1);

    return 0;
}

// Creates a environment conforming key-value pair of the form 'name=value'. The
// key-value paired is malloc()'d.
static char* _Nullable __createenventry(const char* _Nonnull name, const char* _Nonnull value)
{
    char* p = (char*) malloc(strlen(name) + strlen(value) + 2);

    if (p) {
        strcat_x(strcat_x(strcpy_x(p, name), "="), value);
    }
    return p;
}



int setenv(const char * _Nonnull name, const char * _Nonnull value, int overwrite)
{
    if (name == NULL || *name == '\0' || strchr(name, '=') || value == NULL) {
        errno = EINVAL;
        return -1;
    }


    // Done if changing an existing entry isn't allowed
    const size_t nameLen = strlen(name);
    ssize_t idx;
    (void) __getenv(name, nameLen, &idx);
    if (overwrite == 0 && idx >= 0) {
        return 0;
    }


    // An empty 'value' sets the variable to the empty string
    char* entry = __createenventry(name, value);
    if (entry == NULL) {
        errno = ENOMEM;
        return -1;
    }

    if (__setenventry(entry, name, nameLen) != 0) {
        free(entry);
        return -1;
    }

    return 0;
}

int putenv(char * _Nonnull str)
{
    if (str == NULL || *str == '\0' || *str == '=') {
        errno = EINVAL;
        return -1;
    }

    // Just remove the entry if there's no value associated with it
    char* sep = strchr(str, '=');
    if (sep == NULL) {
        return __unsetenv(str, strlen(str));
    }


    // Frankly, we don't care about performance here. In fact slow is good because
    // the design of this API is broken beyond repair. It's not concurrency safe
    // and there's no easy way to free strings added by this function because we
    // don't know who owns 'str' and what the lifetime of the string is.
    // People who don't like this should fix their code and stop relying on trash
    // as an API.

    // The name ends at the first '='. The value may contain more '=' characters
    return __setenventry(str, str, sep - str);
}

int unsetenv(const char * _Nonnull name)
{
    if (name == NULL || *name == '\0' || strchr(name, '=')) {
        errno = EINVAL;
        return -1;
    }

    return __unsetenv(name, strlen(name));
}
