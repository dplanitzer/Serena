//
//  strtok.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <stdlib.h>
#include <string.h>


static void __strmakset(const char* _Nonnull src, char ch_set[256])
{
    memset(ch_set, 0, 256);

    while (*src != '\0') {
        ch_set[(unsigned char)*src++] = 1;
    }
}

static char * _Nonnull __str_first_not_in(const char * _Nonnull dst, char * _Nonnull ch_set)
{
    ch_set[0] = 0;
    while (ch_set[(unsigned char)*dst]) {
        dst++;
    }


    // the '\0' marking the end of 'dst' is the first character not-in-set if
    // we end up scanning to the end of the string because the string ends in
    // characters from the 'ch_set' set.
    return (char*)dst;
}

static char * _Nonnull __str_first_in(const char * _Nonnull dst, char * _Nonnull ch_set)
{
    ch_set[0] = 1;
    while (!ch_set[(unsigned char)*dst]) {
        dst++;
    }

    return (char*)dst;
}


size_t strspn(const char * _Nonnull dst, const char * _Nonnull src)
{
    // 'src' is really a set
    // We iterate 'dst' from the front until the check 'src contains dst[i]' fails.
    // Should change the bool array to a bit array one day. Don't feel like doing
    // this right now
    char keep_set[256];
    __strmakset(src, keep_set);

    return __str_first_not_in(dst, keep_set) - dst;
}

size_t strcspn(const char * _Nonnull dst, const char * _Nonnull src)
{
    char break_set[256];
    __strmakset(src, break_set);

    return __str_first_in(dst, break_set) - dst;
}

char * _Nullable strpbrk(const char * _Nonnull dst, const char * _Nonnull break_set)
{
    char break_set_opt[256];

    __strmakset(break_set, break_set_opt);
    char* p = __str_first_in(dst, break_set_opt);

    // __str_first_in() stops at the '\0' if no character from the set appears
    return (*p != '\0') ? p : NULL;
}

char * _Nullable strtok(char * _Nullable _Restrict str, const char * _Nonnull _Restrict delim)
{
    static char* prev_tok_end_p;
    char delim_set[256];

    if (str == NULL) {
        str = prev_tok_end_p;
        if (str == NULL) {
            // strtok(NULL, ...) without a prior strtok(s, ...)
            return NULL;
        }
    }
    __strmakset(delim, delim_set);

    // skip over the delimiters
    str = __str_first_not_in(str, delim_set);
    if (*str == '\0') {
        prev_tok_end_p = str;
        return NULL;
    }

    // skip over the word until we hit a delimiter again
    char* word_start_p = str;
    str = __str_first_in(str, delim_set);
    if (*str != '\0') {
        *str = '\0';
        prev_tok_end_p = str + 1;
    } else {
        // stay on the '\0' so that the next call returns NULL
        prev_tok_end_p = str;
    }

    return word_start_p;
}
