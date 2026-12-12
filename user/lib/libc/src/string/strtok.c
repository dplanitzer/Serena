//
//  strtok.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <stdlib.h>
#include <string.h>


static void __strmakset(const char* _Nonnull s2, char ch_set[256])
{
    memset(ch_set, 0, 256);

    while (*s2 != '\0') {
        ch_set[(unsigned char)*s2++] = 1;
    }
}

static char * _Nonnull __str_first_not_in(const char * _Nonnull s1, char * _Nonnull ch_set)
{
    ch_set[0] = 0;
    while (ch_set[(unsigned char)*s1]) {
        s1++;
    }


    // the '\0' marking the end of 's1' is the first character not-in-set if
    // we end up scanning to the end of the string because the string ends in
    // characters from the 'ch_set' set.
    return (char*)s1;
}

static char * _Nonnull __str_first_in(const char * _Nonnull s1, char * _Nonnull ch_set)
{
    ch_set[0] = 1;
    while (!ch_set[(unsigned char)*s1]) {
        s1++;
    }

    return (char*)s1;
}


size_t strspn(const char * _Nonnull s1, const char * _Nonnull s2)
{
    // 's2' is really a set
    // We iterate 's1' from the front until the check 's2 contains s1[i]' fails.
    // Should change the bool array to a bit array one day. Don't feel like doing
    // this right now
    char keep_set[256];
    __strmakset(s2, keep_set);

    return __str_first_not_in(s1, keep_set) - s1;
}

size_t strcspn(const char * _Nonnull s1, const char * _Nonnull s2)
{
    char break_set[256];
    __strmakset(s2, break_set);

    return __str_first_in(s1, break_set) - s1;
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
