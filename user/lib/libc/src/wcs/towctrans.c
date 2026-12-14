//
//  towctrans.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <string.h>
#include <wctype.h>

#define WCTRANS_TOLOWER 1
#define WCTRANS_TOUPPER 2


// The "C" locale only maps ASCII letters. All other code points map to
// themselves
wint_t towlower(wint_t wc)
{
    return (wc >= 'A' && wc <= 'Z') ? wc + ('a' - 'A') : wc;
}

wint_t towupper(wint_t wc)
{
    return (wc >= 'a' && wc <= 'z') ? wc - ('a' - 'A') : wc;
}

wctrans_t wctrans(const char * _Nonnull property)
{
    if (strcmp(property, "tolower") == 0) {
        return WCTRANS_TOLOWER;
    }
    if (strcmp(property, "toupper") == 0) {
        return WCTRANS_TOUPPER;
    }
    return 0;
}

wint_t towctrans(wint_t wc, wctrans_t desc)
{
    switch (desc) {
        case WCTRANS_TOLOWER:   return towlower(wc);
        case WCTRANS_TOUPPER:   return towupper(wc);
        default:                return wc;
    }
}
