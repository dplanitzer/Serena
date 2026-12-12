//
//  __string.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 12/30/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#ifndef ___STRING_H
#define ___STRING_H 1

#include <stdint.h>
#include <string.h>

#if defined(__ILP32__)
typedef uint32_t uword_t;
#define WORD_SIZE       4
#define WORD_SIZMASK    3
#define WORD_SHIFT      2
#define HALFWORD_FROM_BYTE(b)   (((uword_t)(uint8_t)(b) << 8) | (uword_t)(uint8_t)(b))
#define WORD_FROM_BYTE(b)       ((HALFWORD_FROM_BYTE(b) << 16) | HALFWORD_FROM_BYTE(b))
#elif defined(__LLP64__) || defined(__LP64__)
typedef uint64_t uword_t;
#define WORD_SIZE       8
#define WORD_SIZMASK    7
#define WORD_SHIFT      3
#define HALFWORD_FROM_BYTE(b)   (((uword_t)(uint8_t)(b) << 8) | (uword_t)(uint8_t)(b))
#define LONGWORD_FROM_BYTE(b)   ((HALFWORD_FROM_BYTE(b) << 16) | HALFWORD_FROM_BYTE(b))
#define WORD_FROM_BYTE(b)       ((LONGWORD_FROM_BYTE(b) << 32) | LONGWORD_FROM_BYTE(b))
#else
#error "unknown data model"
#endif

#if defined(__M68K__) || defined(__x86_64__) || defined(__i386__)
// CPU just requires that a word/long word move is done with a 16bit aligned address
#define __SIMPLE_ALIGNMENT_MODEL 1
#endif


// Copies 'n' bytes from 'src' to 'dst', front to back. Works exactly like
// memcpy() except that 'dst' and 'src' are not declared restrict. This allows
// memmove() to use it for overlapping regions with 'dst' < 'src'.
extern void __memcpy_fwd(void* _Nonnull dst, const void* _Nonnull src, size_t n);

#endif /* ___STRING_H */
