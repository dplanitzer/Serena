//
//  string.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#ifndef _STRING_H
#define _STRING_H 1

#include <_cmndef.h>
#include <_null.h>
#include <_size.h>

__CPP_BEGIN

extern size_t strlen(const char * _Nonnull str);
#ifdef _POSIX_SOURCE
extern size_t strnlen(const char * _Nonnull str, size_t maxlen);
#endif

extern char * _Nonnull strcpy(char * _Nonnull _Restrict dst, const char * _Nonnull _Restrict src);
extern char * _Nonnull strncpy(char * _Nonnull _Restrict dst, const char * _Nonnull _Restrict src, size_t n);

extern char * _Nonnull strcat(char * _Nonnull _Restrict dst, const char * _Nonnull _Restrict src);
extern char * _Nonnull strncat(char * _Nonnull _Restrict dst, const char * _Nonnull _Restrict src, size_t n);

extern int strcmp(const char * _Nonnull lhs, const char * _Nonnull rhs);
extern int strncmp(const char * _Nonnull lhs, const char * _Nonnull rhs, size_t n);

extern char * _Nullable strchr(const char * _Nonnull str, int ch);
extern char * _Nullable strrchr(const char * _Nonnull str, int ch);

extern char * _Nullable strstr(const char * _Nonnull str, const char * _Nonnull sub_str);


#if ___STDC_HOSTED__ == 1
extern int strcoll(const char * _Nonnull s1, const char * _Nonnull s2);
extern size_t strxfrm(char * _Nullable _Restrict s1, const char * _Nonnull _Restrict s2, size_t n);

extern size_t strspn(const char * _Nonnull s1, const char * _Nonnull s2);
extern size_t strcspn(const char * _Nonnull s1, const char * _Nonnull s2);

extern char * _Nullable strpbrk(const char * _Nonnull dst, const char * _Nonnull break_set);
extern char * _Nullable strtok(char * _Nullable _Restrict str, const char * _Nonnull _Restrict delim);

extern char * _Nullable strdup(const char * _Nonnull src);
extern char * _Nullable strndup(const char * _Nonnull src, size_t size);


extern char * _Nonnull strerror(int err_no);
#endif


extern void * _Nullable memchr(const void * _Nonnull ptr, int c, size_t n);
extern int memcmp(const void * _Nonnull lhs, const void * _Nonnull rhs, size_t n);
extern void * _Nonnull memset(void * _Nonnull dst, int c, size_t n);

extern void * _Nonnull memcpy(void * _Nonnull _Restrict dst, const void * _Nonnull _Restrict src, size_t n);
extern void * _Nonnull memmove(void * _Nonnull dst, const void * _Nonnull src, size_t n);

__CPP_END

#endif /* _STRING_H */


// The following definitions depend on a switch that the includer sets before
// including this file. They are also made visible if this file is included by
// <ext/string.h>. Note that this section must stay outside of the _STRING_H
// include guard so that it is re-evaluated every time this file is included.
// This ensures that the declarations become visible no matter whether
// <string.h> or <ext/string.h> is included first.

__CPP_BEGIN

#if __STDC_WANT_LIB_EXT1__ == 1 || defined(_EXT_STRING_H)
extern size_t strnlen_s(const char * _Nullable str, size_t maxlen);
#endif

__CPP_END
