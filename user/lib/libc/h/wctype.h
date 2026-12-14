//
//  wctype.h
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef _WCTYPE_H
#define _WCTYPE_H 1

#if ___STDC_HOSTED__ != 1
#error "not supported in freestanding mode"
#endif

#include <_cmndef.h>
#include <_wint.h>

__CPP_BEGIN

// Wide character classification and mapping (C99 7.25). The "C" locale only
// classifies and maps the ASCII range U+0000 - U+007F like the <ctype.h>
// functions do. All other code points belong to no class and map to
// themselves. C99 permits this.

typedef unsigned int wctype_t;
typedef unsigned int wctrans_t;

extern int iswalnum(wint_t wc);
extern int iswalpha(wint_t wc);
extern int iswblank(wint_t wc);
extern int iswcntrl(wint_t wc);
extern int iswdigit(wint_t wc);
extern int iswgraph(wint_t wc);
extern int iswlower(wint_t wc);
extern int iswprint(wint_t wc);
extern int iswpunct(wint_t wc);
extern int iswspace(wint_t wc);
extern int iswupper(wint_t wc);
extern int iswxdigit(wint_t wc);

// Returns the class for the name 'property' ("alnum", "alpha", "blank",
// "cntrl", "digit", "graph", "lower", "print", "punct", "space", "upper",
// "xdigit") or 0 if there is no such class
extern wctype_t wctype(const char * _Nonnull property);
extern int iswctype(wint_t wc, wctype_t desc);

extern wint_t towlower(wint_t wc);
extern wint_t towupper(wint_t wc);

// Returns the mapping for the name 'property' ("tolower", "toupper") or 0 if
// there is no such mapping
extern wctrans_t wctrans(const char * _Nonnull property);
extern wint_t towctrans(wint_t wc, wctrans_t desc);

__CPP_END

#endif /* _WCTYPE_H */
