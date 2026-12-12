//
//  assert.h
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <_cmndef.h>

// Serena extension: compile-time assertion for C99 (which has no
// _Static_assert). Fails to compile if 'cond' is false because the array size
// becomes -1. 'cond' must be an integer constant expression. 'tag' must be a
// unique identifier in the current scope. Not affected by NDEBUG.
#define __STATIC_ASSERT(cond, tag) typedef char __static_assert_##tag[(cond) ? 1 : -1]


// No include guard: C99 requires that assert is redefined according to the
// current state of NDEBUG every time this header is included.
#undef assert

#ifdef NDEBUG

#define assert(ignore) ((void)0)

#else

__CPP_BEGIN

// __ASSERT_LOD selects how much information a failed assertion prints:
// 3 (default): file, line, function and expression (C99 conforming)
// 2:           line, function and expression
// 1:           line and function
// 0:           nothing; just abort
#if !defined(__ASSERT_LOD) || __ASSERT_LOD >= 3
extern void _Assert_failed3(const char* _Nonnull _Restrict filename, int lineno, const char* _Nonnull _Restrict funcname, const char* _Nonnull _Restrict expr);
#define assert(cond) ((cond) ? (void)0 : _Assert_failed3(__FILE__, __LINE__, __func__, #cond))
#elif __ASSERT_LOD == 2
extern void _Assert_failed2(int lineno, const char* _Nonnull _Restrict funcname, const char* _Nonnull _Restrict expr);
#define assert(cond) ((cond) ? (void)0 : _Assert_failed2(__LINE__, __func__, #cond))
#elif __ASSERT_LOD == 1
extern void _Assert_failed1(int lineno, const char* _Nonnull _Restrict funcname);
#define assert(cond) ((cond) ? (void)0 : _Assert_failed1(__LINE__, __func__))
#else
extern void _Assert_failed0(void);
#define assert(cond) ((cond) ? (void)0 : _Assert_failed0())
#endif

__CPP_END

#endif /* NDEBUG */
