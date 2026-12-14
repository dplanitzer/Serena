//
//  __scn_fp.c
//  libc
//
//  Created by Dietmar Planitzer on 3/7/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <ctype.h>
#include <ext/__scn.h>
#include <ext/limits.h>
#include <ext/math.h>
#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>


// Lexer state
typedef struct lexfp {
    scn_t* _Nonnull self;
    int             ch;     // lookahead character; EOF or __NO_CHAR
    int             n;      // number of characters consumed
    int             max_n;  // field width
} lexfp_t;

#define __NO_CHAR       (-2)    /* the field width is exhausted. Nothing to push back */
#define __MAX_SIG_DEC   60      /* significant decimal digits kept */
#define __MAX_SIG_HEX   20      /* significant hex digits kept */
#define __MAX_EXP       99999L  /* exponents are clamped to this. Way beyond the range of a double */


// Consumes the lookahead character and reads the next one if the field width
// permits.
static void _accept(lexfp_t* _Nonnull lx)
{
    lx->n++;
    lx->ch = (lx->n < lx->max_n) ? __scn_getc(lx->self) : __NO_CHAR;
}

// Consumes the lookahead character if it is 'lc' (lower case) ignoring case.
static bool _accept_ci(lexfp_t* _Nonnull lx, char lc)
{
    if (lx->ch >= 0 && tolower(lx->ch) == lc) {
        _accept(lx);
        return true;
    }
    return false;
}

static int _digit_value(int ch, bool isHex)
{
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (isHex) {
        if (ch >= 'a' && ch <= 'f') {
            return ch - 'a' + 10;
        }
        if (ch >= 'A' && ch <= 'F') {
            return ch - 'A' + 10;
        }
    }
    return -1;
}

// Scans a floating point number in the format that strtod() accepts (C99
// 7.19.6.2p12: a, e, f and g all accept the same input):
// [+|-]ddd[.ddd][(e|E)[+|-]ddd]
// [+|-](0x|0X)hhh[.hhh][(p|P)[+|-]ddd]
// [+|-](inf|infinity)
// [+|-](nan|nan(n-char-sequence))
// Case is ignored for the letters. The number is stored in a normalized form in
// the digit buffer: the significant digits as an integer followed by an exponent.
// This keeps the value intact no matter how many digits the input has. Digits
// beyond the precision kept are folded into a sticky digit so that rounding
// stays correct. Returns true if the consumed characters form a valid number.
static bool _lex_ieeefp(scn_t* _Nonnull self)
{
    char* p = (char*)self->u.digits;
    lexfp_t lx;
    bool isHex = false, sawDigit = false, started = false, sticky = false, hasPoint = false, ok = true;
    long xadj = 0, xval = 0;
    int nsig = 0;

    lx.self = self;
    lx.n = 0;
    lx.max_n = (self->spec.max_field_width < 0) ? INT_MAX : self->spec.max_field_width;
    lx.ch = __scn_getc(self);


    // Sign
    if (lx.ch == '-' || lx.ch == '+') {
        if (lx.ch == '-') {
            *p++ = '-';
        }
        _accept(&lx);
    }


    // inf, infinity
    if (_accept_ci(&lx, 'i')) {
        ok = _accept_ci(&lx, 'n') && _accept_ci(&lx, 'f');
        if (ok && _accept_ci(&lx, 'i')) {
            ok = _accept_ci(&lx, 'n') && _accept_ci(&lx, 'i') && _accept_ci(&lx, 't') && _accept_ci(&lx, 'y');
        }
        strcpy(p, "inf");
        goto done;
    }


    // nan, nan(n-char-sequence)
    if (_accept_ci(&lx, 'n')) {
        ok = _accept_ci(&lx, 'a') && _accept_ci(&lx, 'n');
        if (ok && lx.ch == '(') {
            _accept(&lx);
            while (lx.ch >= 0 && (isalnum(lx.ch) || lx.ch == '_')) {
                _accept(&lx);
            }
            ok = (lx.ch == ')');
            if (ok) {
                _accept(&lx);
            }
        }
        strcpy(p, "nan");
        goto done;
    }


    // 0x prefix. A leading 0 is a digit otherwise
    if (lx.ch == '0') {
        _accept(&lx);
        sawDigit = true;
        if (lx.ch == 'x' || lx.ch == 'X') {
            _accept(&lx);
            isHex = true;
            sawDigit = false;   // the prefix needs at least one hex digit
            *p++ = '0';
            *p++ = 'x';
        }
    }


    // Mantissa. The stored digits form an integer. 'xadj' is the exponent
    // adjustment in decimal digits or bits that this requires
    const int maxSig = (isHex) ? __MAX_SIG_HEX : __MAX_SIG_DEC;
    const int unit = (isHex) ? 4 : 1;

    for (;;) {
        if (lx.ch == '.' && !hasPoint) {
            hasPoint = true;
            _accept(&lx);
            continue;
        }

        const int d = (lx.ch >= 0) ? _digit_value(lx.ch, isHex) : -1;
        if (d < 0) {
            break;
        }

        sawDigit = true;
        if (d == 0 && !started) {
            // Leading zero
            if (hasPoint) {
                xadj -= unit;
            }
        }
        else {
            started = true;
            if (nsig < maxSig) {
                *p++ = (char)lx.ch;
                nsig++;
                if (hasPoint) {
                    xadj -= unit;
                }
            }
            else {
                // Beyond the kept precision
                if (!hasPoint) {
                    xadj += unit;
                }
                if (d != 0) {
                    sticky = true;
                }
            }
        }
        _accept(&lx);
    }
    ok = sawDigit;


    // Exponent. It must have at least one digit
    if (ok && lx.ch >= 0 && tolower(lx.ch) == ((isHex) ? 'p' : 'e')) {
        bool isNeg = false, hasExpDigit = false;

        _accept(&lx);
        if (lx.ch == '-' || lx.ch == '+') {
            isNeg = (lx.ch == '-');
            _accept(&lx);
        }
        while (lx.ch >= '0' && lx.ch <= '9') {
            if (xval < __MAX_EXP) {
                xval = xval * 10 + (lx.ch - '0');
            }
            hasExpDigit = true;
            _accept(&lx);
        }
        ok = hasExpDigit;
        if (isNeg) {
            xval = -xval;
        }
    }


    // Normalized number: digits, sticky digit, exponent
    if (nsig == 0) {
        *p++ = '0';
    }
    else if (sticky) {
        *p++ = '1';
        xadj -= unit;
    }

    long xtotal = xval + xadj;
    if (xtotal > __MAX_EXP) {
        xtotal = __MAX_EXP;
    }
    else if (xtotal < -__MAX_EXP) {
        xtotal = -__MAX_EXP;
    }

    *p++ = (isHex) ? 'p' : 'e';
    if (xtotal < 0) {
        *p++ = '-';
        xtotal = -xtotal;
    }
    char tmp[8];
    int k = 0;
    do {
        tmp[k++] = (char)('0' + (int)(xtotal % 10));
        xtotal /= 10;
    } while (xtotal > 0);
    while (k > 0) {
        *p++ = tmp[--k];
    }
    *p = '\0';

done:
    if (lx.ch >= 0) {
        __scn_ungetc(self, lx.ch);
    }
    return ok;
}

static void _scan_ieeefp(scn_t* _Nonnull _Restrict self, va_list* _Nonnull _Restrict ap)
{
    __scn_skip_ws(self);
    const size_t start = self->chars_read;

    const bool ok = _lex_ieeefp(self);
    if (scn_failed(self)) {
        return;
    }
    if (!ok) {
        __scn_fail(self, start);
        return;
    }

    self->conversions++;
    if (SCN_SUPPRESSED(self->spec.flags)
        || self->spec.lm == SCN_LM_h || self->spec.lm == SCN_LM_hh || self->spec.lm == SCN_LM_ll) {
        return;
    }


    //XXX create a __strtod() variant similar to __strtoi32() which returns the error code and doesn't touch errno 
    const int saved_errno = errno;
    const double d64 = strtod((const char*)self->u.digits, NULL);
    errno = saved_errno;

    
    void* p = scn_arg(ap, void*);
    switch (self->spec.lm) {
        case SCN_LM_none:   *(float*)p = (float)d64; break;
        case SCN_LM_l:      *(double*)p = d64; break;
        case SCN_LM_L:      *(long double*)p = d64; break;   // long double == double
    }

    self->fields_assigned++;
}

static const char* _Nonnull __scn_scan_fp(scn_t* _Nonnull _Restrict self, const char* _Nonnull _Restrict format, va_list* _Nonnull _Restrict ap)
{
    switch (*format++) {
        case 'a':
        case 'A':
        case 'e':
        case 'E':
        case 'f':
        case 'F':
        case 'g':
        case 'G':
            _scan_ieeefp(self, ap);
            break;

        default:
            // Unknown conversion
            self->flags |= __SCN_MATCHFAIL;
            break;
    }

    return format;
}

void __scn_init_fp(scn_t* _Nonnull _Restrict self, void* _Nullable _Restrict s, scn_getc_t _Nonnull getc_f, scn_ungetc_t _Nonnull ungetc_f)
{
    __scn_common_init(self, s, getc_f, ungetc_f);
    self->scan_cb = __scn_scan_fp;
}
