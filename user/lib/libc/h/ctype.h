//
//  ctype.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#ifndef _CTYPE_H
#define _CTYPE_H 1

#include <_cmndef.h>

__CPP_BEGIN

extern int isalnum(int ch);
extern int isalpha(int ch);
extern int islower(int ch);
extern int isupper(int ch);
extern int isdigit(int ch);
extern int isxdigit(int ch);
extern int iscntrl(int ch);
extern int isgraph(int ch);
extern int isspace(int ch);
extern int isblank(int ch);
extern int isprint(int ch);
extern int ispunct(int ch);

extern int tolower(int ch);
extern int toupper(int ch);


// Character class table for the "C" locale. It has an entry for every
// unsigned char value. Entries 128 - 255 are 0 because the "C" locale doesn't
// classify these characters.
extern const unsigned short __C_LOCALE_CC[256];

#define __IS_UPPER  ((unsigned short) 0x001)
#define __IS_LOWER  ((unsigned short) 0x002)
#define __IS_DIGIT  ((unsigned short) 0x004)
#define __IS_XDIGIT ((unsigned short) 0x008)
#define __IS_CNTRL  ((unsigned short) 0x010)
#define __IS_SPACE  ((unsigned short) 0x020)
#define __IS_BLANK  ((unsigned short) 0x040)
#define __IS_PRINT  ((unsigned short) 0x080)
#define __IS_PUNCT  ((unsigned short) 0x100)
#define __IS_GRAPH  ((unsigned short) 0x200)


// The classification macros evaluate 'ch' exactly once as required by C99
// 7.1.4. Converting 'ch' to unsigned char maps EOF and all other values to an
// index inside of the table.
#define __CTYPE_CLASS(ch) __C_LOCALE_CC[(unsigned char)(ch)]

#define __isalnum(ch) ((__CTYPE_CLASS(ch) & (__IS_UPPER|__IS_LOWER|__IS_DIGIT)) != 0)
#define __isalpha(ch) ((__CTYPE_CLASS(ch) & (__IS_UPPER|__IS_LOWER)) != 0)
#define __islower(ch) ((__CTYPE_CLASS(ch) & __IS_LOWER) != 0)
#define __isupper(ch) ((__CTYPE_CLASS(ch) & __IS_UPPER) != 0)
#define __isdigit(ch) ((__CTYPE_CLASS(ch) & __IS_DIGIT) != 0)
#define __isxdigit(ch) ((__CTYPE_CLASS(ch) & __IS_XDIGIT) != 0)
#define __iscntrl(ch) ((__CTYPE_CLASS(ch) & __IS_CNTRL) != 0)
#define __isgraph(ch) ((__CTYPE_CLASS(ch) & __IS_GRAPH) != 0)
#define __isspace(ch) ((__CTYPE_CLASS(ch) & __IS_SPACE) != 0)
#define __isblank(ch) ((__CTYPE_CLASS(ch) & __IS_BLANK) != 0)
#define __isprint(ch) ((__CTYPE_CLASS(ch) & __IS_PRINT) != 0)
#define __ispunct(ch) ((__CTYPE_CLASS(ch) & __IS_PUNCT) != 0)

__CPP_END

#endif /* _CTYPE_H */


// The following definitions depend on a switch that the includer sets before
// including this file.

__CPP_BEGIN

#ifndef _CTYPE_NO_MACROS
#define isalnum(ch) __isalnum(ch)
#define isalpha(ch) __isalpha(ch)
#define islower(ch) __islower(ch)
#define isupper(ch) __isupper(ch)
#define isdigit(ch) __isdigit(ch)
#define isxdigit(ch) __isxdigit(ch)
#define iscntrl(ch) __iscntrl(ch)
#define isgraph(ch) __isgraph(ch)
#define isspace(ch) __isspace(ch)
#define isblank(ch) __isblank(ch)
#define isprint(ch) __isprint(ch)
#define ispunct(ch) __ispunct(ch)

// tolower() and toupper() are not provided as macros because they would have
// to evaluate 'ch' more than once to return it unchanged if it isn't a letter.
#endif /* _CTYPE_NO_MACROS */

__CPP_END
