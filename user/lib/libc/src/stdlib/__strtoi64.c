//
//  __strtoi64.c
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <__itoa.h>
#include <ctype.h>
#include <limits.h>
#include <stddef.h>
#include <kpi/_errno.h>


int __strtoi64(const char * _Nonnull _Restrict str, char * _Nonnull * _Nullable _Restrict str_end, int base, long long * _Nonnull _Restrict result)
{
    const char* orig_str = str;
    int r = 0;

    if ((base < 2 && base != 0) || base > 36) {
        // No conversion. Make sure that the caller doesn't see an undefined end pointer
        if (str_end) {
            *str_end = (char*)str;
        }
        *result = 0ll;
        return EINVAL;
    }


    // Skip whitespace
    while (isspace(*str)) {
        str++;
    }


    // Detect the sign
    const char sig_ch = *str;
    if (sig_ch == '-' || sig_ch == '+') {
        str++;
    }


    // Handle optional octal/hex prefix and base == 0. 'zero_end' points past
    // the '0' of a "0x"/"0b" prefix. It is the end of the subject sequence if no
    // digits follow the prefix: "0xg" converts to 0 and ends at the 'x'. A
    // leading '0' for octal is not skipped. It is converted as an octal digit
    // so that "0" ends after the '0'.
    const char* zero_end = NULL;
    if ((base == 0 || base == 16) && (str[0] == '0' && (str[1] == 'x' || str[1] == 'X'))) {
        zero_end = str + 1;
        str += 2;
        base = 16;
    }
    else if ((base == 0 || base == 2) && (str[0] == '0' && (str[1] == 'b' || str[1] == 'B'))) {
        // C23 binary prefix. C99 doesn't know it and would end at the 'b'
        zero_end = str + 1;
        str += 2;
        base = 2;
    }
    else if ((base == 0 || base == 8) && *str == '0') {
        base = 8;
    }
    else if (base == 0) {
        base = 10;
    }


    // Convert digits
    unsigned long long num = 0;
    const unsigned long b = (unsigned long) base;
    const unsigned long long up_bound = (sig_ch == '-') ? -(unsigned long long)LLONG_MIN : LLONG_MAX;
    const unsigned long long ovf_num = up_bound / b;
    const unsigned long ovf_d = up_bound % b;
    bool overflowed = false, has_some_digits = false;

    for (;;) {
        const char ch = *str++;
        unsigned long d;

        if (isdigit(ch)) {
            d = ch - '0';
        }
        else if (isupper(ch)) {
            d = ch - 'A' + 10;
        }
        else if (islower(ch)) {
            d = ch - 'a' + 10;
        }
        else {
            break;
        }

        if (d >= b) {
            break;
        }

        if (num > ovf_num || (num == ovf_num && d > ovf_d)) {
            overflowed = true;
        }
        else if (!overflowed) {
            num = num * b + d;
            has_some_digits = true;
        }
    }

    if (str_end) {
        if (has_some_digits) {
            *str_end = (char*)(str - 1);
        }
        else if (zero_end) {
            *str_end = (char*)zero_end;
        }
        else {
            *str_end = (char*)orig_str;
        }
    }

    if (overflowed) {
        *result = (sig_ch == '-') ? LLONG_MIN : LLONG_MAX;
        r = ERANGE;
    }
    else {
        *result = (sig_ch == '-') ? -num : num;
    }

    return r;
}
