//
//  iswctype.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <ctype.h>
#include <string.h>
#include <wctype.h>


// The class bits of a wide character in the "C" locale. Only ASCII is
// classified
static unsigned int _wclass(wint_t wc)
{
    return (wc >= 0 && wc < 0x80) ? __C_LOCALE_CC[wc] : 0;
}

int iswctype(wint_t wc, wctype_t desc)
{
    return ((_wclass(wc) & desc) != 0) ? 1 : 0;
}

int iswalnum(wint_t wc)  { return iswctype(wc, __IS_UPPER|__IS_LOWER|__IS_DIGIT); }
int iswalpha(wint_t wc)  { return iswctype(wc, __IS_UPPER|__IS_LOWER); }
int iswblank(wint_t wc)  { return iswctype(wc, __IS_BLANK); }
int iswcntrl(wint_t wc)  { return iswctype(wc, __IS_CNTRL); }
int iswdigit(wint_t wc)  { return iswctype(wc, __IS_DIGIT); }
int iswgraph(wint_t wc)  { return iswctype(wc, __IS_GRAPH); }
int iswlower(wint_t wc)  { return iswctype(wc, __IS_LOWER); }
int iswprint(wint_t wc)  { return iswctype(wc, __IS_PRINT); }
int iswpunct(wint_t wc)  { return iswctype(wc, __IS_PUNCT); }
int iswspace(wint_t wc)  { return iswctype(wc, __IS_SPACE); }
int iswupper(wint_t wc)  { return iswctype(wc, __IS_UPPER); }
int iswxdigit(wint_t wc) { return iswctype(wc, __IS_XDIGIT); }


static const struct {
    const char* name;
    wctype_t    desc;
} gClasses[] = {
    {"alnum", __IS_UPPER|__IS_LOWER|__IS_DIGIT},
    {"alpha", __IS_UPPER|__IS_LOWER},
    {"blank", __IS_BLANK},
    {"cntrl", __IS_CNTRL},
    {"digit", __IS_DIGIT},
    {"graph", __IS_GRAPH},
    {"lower", __IS_LOWER},
    {"print", __IS_PRINT},
    {"punct", __IS_PUNCT},
    {"space", __IS_SPACE},
    {"upper", __IS_UPPER},
    {"xdigit", __IS_XDIGIT}
};

wctype_t wctype(const char * _Nonnull property)
{
    for (size_t i = 0; i < sizeof(gClasses) / sizeof(gClasses[0]); i++) {
        if (strcmp(property, gClasses[i].name) == 0) {
            return gClasses[i].desc;
        }
    }
    return 0;
}
