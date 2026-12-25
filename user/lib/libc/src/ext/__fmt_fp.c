/*
 * Copyright (c) 1990 The Regents of the University of California.
 * All rights reserved.
 *
 * This code is derived from software contributed to Berkeley by
 * Chris Torek.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <ext/__fmt.h>
#include <ext/limits.h>
#include <ext/math.h>
#include <ieeefp/dtoa.h>
#include <ieeefp/ieeefp.h>
#include <stdint.h>
#include <string.h>

//#define _WANT_IO_C99_FORMATS 1

/* For %La, an exponent of 15 bits occupies the exponent character, a
   sign, and up to 5 digits.  */
#define MAXEXPLEN   7
#define DEFPREC     6

#define to_char(n)  ((n) + '0')
#define _LONG_DOUBLE long double

#ifdef _NO_LONGDBL
#define _PRINTF_FLOAT_TYPE double
#define _DTOA_R dtoa
#define FREXP frexp         //XXX add an implementation of frexp() for the 'A' format
#else /* !_NO_LONGDBL */
#define _PRINTF_FLOAT_TYPE _LONG_DOUBLE
#define _DTOA_R _ldtoa_r
#define FREXP frexpl
#endif /* !_NO_LONGDBL */

 #define PRINTANDPAD(self, p, ep, len, pad) { \
    int n = (ep) - (p); \
    if (n > (len)) \
        n = (len); \
    if (n > 0) \
        __fmt_write_string((self), (p), n); \
    __fmt_write_char_rep((self), (pad), (len) - (n > 0 ? n : 0)); \
}


// These functions work on the bits of a double. The 68040 and 68060 trap if a
// denormal is loaded into a FPU register
static int __fmt_isinf(uint64_t u)
{
    return ((unsigned)(u >> 32) & 0x7fffffff) == 0x7ff00000 &&
           ((unsigned)u == 0);
}

static int __fmt_isnan(uint64_t u)
{
    return ((unsigned)(u >> 32) & 0x7fffffff) +
           ((unsigned)u != 0) > 0x7ff00000;
}

static int __fmt_signbit(uint64_t u)
{
    return ((unsigned)(u >> 32) & 0x80000000) ? 1 : 0;
}


/* Using reentrant DATA, convert finite VALUE into a string of digits
   with no decimal point, using NDIGITS precision and FLAGS as guides
   to whether trailing zeros must be included.  Set *SIGN to nonzero
   if VALUE was negative.  Set *DECPT to the exponent plus one.  Set
   *LENGTH to the length of the returned string.  CH must be one of
   [aAeEfFgG]; if it is [aA], then the return string lives in BUF,
   otherwise the return value shares the mprec reentrant storage.  */
static char *
cvt(_PRINTF_FLOAT_TYPE value, int ndigits, unsigned char flags,
    char *sign, int *decpt, int ch, int *length, char *buf)
{
    int mode, dsgn;
    char *digits, *bp, *rve;
#ifdef _NO_LONGDBL
    union double_union tmp;

    tmp.d = value;
    if (word0 (tmp) & Sign_bit) { /* this will check for < 0 and -0.0 */
        value = -value;
        *sign = '-';
    } else {
        *sign = '\000';
    }
#else /* !_NO_LONGDBL */
    union
    {
        struct ldieee ieee;
        long double val;
    } ld;

    ld.val = value;
    if (ld.ieee.sign) { /* this will check for < 0 and -0.0 */
        value = -value;
        *sign = '-';
    } else {
        *sign = '\000';
    }
#endif /* !_NO_LONGDBL */

#ifdef _WANT_IO_C99_FORMATS
    if (ch == 'a' || ch == 'A') {
        /* This code assumes FLT_RADIX is a power of 2.  The initial
           division ensures the digit before the decimal will be less
           than FLT_RADIX (unless it is rounded later).  There is no
           loss of precision in these calculations.  */
        value = FREXP (value, decpt) / 8;
        if (!value) {
            *decpt = 1;
        }
        digits = ch == 'a' ? "0123456789abcdef" : "0123456789ABCDEF";
        bp = buf;
        do {
            value *= 16;
            mode = (int) value;
            value -= mode;
            *bp++ = digits[mode];
        } while (ndigits-- && value);
        if (value > 0.5 || (value == 0.5 && mode & 1)) {
            /* round to even */
            rve = bp;
            while (*--rve == digits[0xf]) {
                *rve = '0';
            }
            *rve = *rve == '9' ? digits[0xa] : *rve + 1;
        } else {
            while (ndigits-- >= 0) {
                *bp++ = '0';
            }
        }
        *length = bp - buf;
        return buf;
    }
#endif /* _WANT_IO_C99_FORMATS */
    if (ch == 'f' || ch == 'F') {
        mode = 3;               /* ndigits after the decimal point */
    } else {
        /* To obtain ndigits after the decimal point for the 'e'
         * and 'E' formats, round to ndigits + 1 significant
         * figures.
         */
        if (ch == 'e' || ch == 'E') {
            ndigits++;
        }
        mode = 2;               /* ndigits significant digits */
    }

    digits = _DTOA_R (value, mode, ndigits, decpt, &dsgn, &rve); // XXX use __dtoa_r() instead

    if ((ch != 'g' && ch != 'G') || (flags & __FMT_ALTFORM) != 0) {  /* Print trailing zeros */
        bp = digits + ndigits;
        if (ch == 'f' || ch == 'F') {
            if (*digits == '0' && value) {
                *decpt = -ndigits + 1;
            }
            bp += *decpt;
        }
        if (value == 0) { /* kludge for __dtoa irregularity */
            rve = bp;
        }
        while (rve < bp) {
            *rve++ = '0';
        }
    }
    *length = rve - digits;

    return digits;
}

static int
exponent(char *p0, int exp, int fmtch)
{
    register char *p, *t;
    char expbuf[MAXEXPLEN];
    const int isa = (fmtch == 'a' || fmtch == 'A');

    p = p0;
    *p++ = isa ? 'p' - 'a' + fmtch : fmtch;
    if (exp < 0) {
        exp = -exp;
        *p++ = '-';
    }
    else {
        *p++ = '+';
    }
    
    t = expbuf + MAXEXPLEN;
    if (exp > 9) {
        do {
            *--t = to_char (exp % 10);
        } while ((exp /= 10) > 9);
        *--t = to_char (exp);
        for (; t < expbuf + MAXEXPLEN; *p++ = *t++);
    }
    else {
        if (!isa) {
            *p++ = '0';
        }
        *p++ = to_char (exp);
    }

    return p - p0;
}

// Converts a finite value to the digits of the C99 %a/%A format. 'u' are the bits
// of the value. The function doesn't need dtoa() or the FPU, which makes
// it exact. 'buf' receives the leading digit followed by the fraction digits.
// 'prec' is the number of fraction digits or -1 for the exact number of digits
// (trailing zeros removed). A rounded fraction is rounded to nearest, ties to
// even. A carry may turn the leading 1 into a 2 (allowed by C99). Fraction
// digits beyond the 13 that a double has are returned in '*pTrailingZeros'
// instead of being stored in 'buf' (16 bytes). '*pexp' receives the binary
// exponent and '*psign' a '-' if the value is negative and '\0' otherwise.
// Returns the number of digits in 'buf'.
static int __fmt_hexfloat(uint64_t u, int prec, bool isUppercase, char* _Nonnull buf, int* _Nonnull pexp, char* _Nonnull psign, int* _Nonnull pTrailingZeros)
{
    const char* digits = (isUppercase) ? "0123456789ABCDEF" : "0123456789abcdef";
    const uint64_t fracMask = 0x000fffffffffffffull;
    int e, lead, nfrac = 13;

    *psign = ((u >> 63) != 0) ? '-' : '\0';
    *pTrailingZeros = 0;

    e = (int)((u >> 52) & 0x7ff);
    uint64_t m = u & fracMask;        // 52 fraction bits = 13 hex digits

    if (e == 0) {
        if (m == 0) {
            // Zero: 0x0p+0
            lead = 0;
        }
        else {
            // Denormal: normalize it so that the leading digit is 1
            e = -1022;
            while ((m & (fracMask + 1)) == 0) {
                m <<= 1;
                e--;
            }
            m &= fracMask;
            lead = 1;
        }
    }
    else {
        lead = 1;
        e -= 1023;
    }


    if (prec >= 0 && prec < 13) {
        const int shift = (13 - prec) * 4;
        const uint64_t rem = m & ((1ull << shift) - 1);
        const uint64_t half = 1ull << (shift - 1);

        m >>= shift;
        const bool isOdd = (prec > 0) ? ((m & 1) != 0) : ((lead & 1) != 0);
        if (rem > half || (rem == half && isOdd)) {
            m++;
            if ((m >> (prec * 4)) != 0) {
                // Carry into the leading digit
                m &= (1ull << (prec * 4)) - 1;
                lead++;
            }
        }
        nfrac = prec;
    }
    else if (prec < 0) {
        while (nfrac > 0 && (m & 0xf) == 0) {
            m >>= 4;
            nfrac--;
        }
    }
    else {
        *pTrailingZeros = prec - 13;
    }


    char* p = buf;
    *p++ = digits[lead];
    for (int i = nfrac - 1; i >= 0; i--) {
        *p++ = digits[(int)((m >> (i * 4)) & 0xf)];
    }

    *pexp = (lead == 0) ? 0 : e;
    return 1 + nfrac;
}

static const char* _Nonnull __fmt_format_fp(fmt_t* _Nonnull _Restrict self, const char* _Nonnull _Restrict format, va_list* _Nonnull _Restrict ap)
{
    register char *cp = NULL; /* handy char pointer (short term usage) */
    _PRINTF_FLOAT_TYPE _fpvalue = 0;    /* not set for inf, nan and %a/%A */
    union { uint64_t u; double f; } fpbits;     /* the value as a double */
    char sign = '\0';       /* sign prefix (' ', '+', '-', or \0) */
    char softsign;          /* temporary negative sign for floats */
    int expt = 0;           /* integer value of exponent */
    bool isSpecial = false; /* infinity or NaN: 'cp' is printed as is */
    char hexbuf[16];        /* digits of the %a/%A format */
    int trailingZeros = 0;  /* %a/%A: zeros that follow the digits in 'hexbuf' */
    char *dtoaBuf = NULL;   /* result of dtoa(). Must be freed with freedtoa() */
    int expsize = 0;        /* character count for expstr */
    char expstr[MAXEXPLEN]; /* buffer for exponent string */
    int lead = 0;           /* sig figs before decimal or group sep */
    char *decimal_point = "."; //_localeconv_r (data)->decimal_point;
    size_t decp_len = strlen (decimal_point);
    int ndig = 0;           /* actual number of digits returned by cvt */
    int realsz;             /* field size expanded by dprec */
    int size;               /* size of converted field or string */
    int dprec = 0;          /* a copy of prec if [diouxX], 0 otherwise */
    char ox[2];             /* space for 0x hex-prefix */
    char doHexPrefix = 0;
#if defined (_WANT_IO_C99_FORMATS)
                                 /* locale specific numeric grouping */
    char *thousands_sep = "";
    size_t thsnd_len = 0;
    const char *grouping = "";
    int nseps;              /* number of group separators with ' */
    int nrepeats;           /* number of repeats of the last group */
#endif
    char ch = *format++;

    switch (ch) {
        case 'f':
        case 'F':
        case 'e':
        case 'E':
        case 'a':
        case 'A':
        case 'g':
        case 'G':
#ifdef _NO_LONGDBL
            /* long double is the same as double. Get the bits of the value
               since it may be a denormal (see __fmt_isinf()) */
            fpbits.u = fmt_arg(ap, uint64_t);

            /* do this before tricky precision changes
               If the output is infinite or NaN, leading
               zeros are not permitted.  Otherwise, scanf
               could not read what printf wrote.
            */
            if (__fmt_isinf (fpbits.u)) {
                if (__fmt_signbit (fpbits.u))
                    sign = '-';
                if (ch <= 'G') /* 'A', 'E', 'F', or 'G' */
                    cp = "INF";
                else
                    cp = "inf";
                size = 3;
                isSpecial = true;
                self->spec.flags &= ~__FMT_PADZEROS;
                break;
            }
            if (__fmt_isnan (fpbits.u)) {
                if (__fmt_signbit (fpbits.u))
                    sign = '-';
                if (ch <= 'G') /* 'A', 'E', 'F', or 'G' */
                    cp = "NAN";
                else
                    cp = "nan";
                size = 3;
                isSpecial = true;
                self->spec.flags &= ~__FMT_PADZEROS;
                break;
            }

#else /* !_NO_LONGDBL */

            if (self->spec.lm == FMT_LM_L) {
                _fpvalue = fmt_arg(ap, _LONG_DOUBLE);
            } else {
                _fpvalue = (_LONG_DOUBLE)fmt_arg(ap, double);
            }

            /* do this before tricky precision changes */
            expt = _ldcheck (&_fpvalue);
            if (expt == 2) {
                if (_fpvalue < 0)
                    sign = '-';
                if (ch <= 'G') /* 'A', 'E', 'F', or 'G' */
                    cp = "INF";
                else
                    cp = "inf";
                size = 3;
                isSpecial = true;
                self->spec.flags &= ~__FMT_PADZEROS;
                break;
            }
            if (expt == 1) {
                if (signbit (_fpvalue))
                    sign = '-';
                if (ch <= 'G') /* 'A', 'E', 'F', or 'G' */
                    cp = "NAN";
                else
                    cp = "nan";
                size = 3;
                isSpecial = true;
                self->spec.flags &= ~__FMT_PADZEROS;
                break;
            }
            fpbits.f = (double)_fpvalue;
#endif /* !_NO_LONGDBL */

            if (ch == 'a' || ch == 'A') {
                /* C99 hexadecimal floating point: [-]0xh.hhhp+d */
                ox[0] = '0';
                ox[1] = (ch == 'a') ? 'x' : 'X';
                doHexPrefix = 1;
                ndig = __fmt_hexfloat(fpbits.u, FMT_IS_HASPREC(self->spec.flags) ? self->spec.prec : -1, ch == 'A', hexbuf, &expt, &softsign, &trailingZeros);
                cp = hexbuf;
                if (softsign) {
                    sign = '-';
                }
                expsize = exponent (expstr, expt, ch);
                size = expsize + ndig + trailingZeros;
                if (ndig > 1 || (self->spec.flags & __FMT_ALTFORM) != 0) {
                    size += decp_len;
                }
                break;
            }
#ifdef _NO_LONGDBL
            _fpvalue = fpbits.f;
#endif
            if (!FMT_IS_HASPREC(self->spec.flags)) {
                self->spec.prec = DEFPREC;
            } else if ((ch == 'g' || ch == 'G') && self->spec.prec == 0) {
                self->spec.prec = 1;
            }

            //XXX the 'cp' that we pass to cvt() should be a buffer (used for 'A' format)
            cp = cvt (_fpvalue, self->spec.prec, self->spec.flags, &softsign, &expt, ch, &ndig, cp);
            if (ch != 'a' && ch != 'A') {
                dtoaBuf = cp;
            }

            if (ch == 'g' || ch == 'G') {
                if (expt <= -4 || expt > self->spec.prec) {
                    ch -= 2; /* 'e' or 'E' */
                } else {
                    ch = 'g';
                }
            }
            else if (ch == 'F') {
                /* 'F' is formatted like 'f'. Only inf/nan are upper case */
                ch = 'f';
            }
            if (ch <= 'e') {        /* 'a', 'A', 'e', or 'E' fmt */
                --expt;
                expsize = exponent (expstr, expt, ch);
                size = expsize + ndig;
                if (ndig > 1 || (self->spec.flags & __FMT_ALTFORM) != 0) {
                    size += decp_len;
                }
#ifdef _WANT_IO_C99_FORMATS
                self->spec.flags &= ~GROUPING;
#endif
            } else {
                if (ch == 'f') {                /* f fmt */
                    if (expt > 0) {
                        size = expt;
                        if (self->spec.prec || (self->spec.flags & __FMT_ALTFORM) != 0)
                            size += self->spec.prec + decp_len;
                    } else  /* "0.X" */
                        size = (self->spec.prec || (self->spec.flags & __FMT_ALTFORM) != 0)
                                    ? self->spec.prec + 1 + decp_len
                                    : 1;
                } else if (expt >= ndig) { /* fixed g fmt */
                    size = expt;
                    if ((self->spec.flags & __FMT_ALTFORM) != 0)
                        size += decp_len;
                } else {
                    size = ndig + decp_len;
                    if (expt <= 0) {
                        size += 1 - expt;
                    }
                }
#ifdef _WANT_IO_C99_FORMATS
                if ((self->spec.flags & GROUPING) != 0 && expt > 0) {
                    /* space for thousands' grouping */
                    nseps = nrepeats = 0;
                    lead = expt;
                    while (*grouping != CHAR_MAX) {
                        if (lead <= *grouping) {
                            break;
                        }
                        lead -= *grouping;
                        if (grouping[1]) {
                            nseps++;
                            grouping++;
                        } else {
                            nrepeats++;
                        }
                    }
                    size += (nseps + nrepeats) * thsnd_len;
                } else
#endif
                    lead = expt;
            }

            if (softsign) {
                sign = '-';
            }
            break;

        default:
            return format;
    }

    /*
     * All reasonable formats wind up here.  At this point, `cp'
     * points to a string which (if not flags&LADJUST) should be
     * padded out to `width' places.  If flags&ZEROPAD, it should
     * first be prefixed by any sign or other prefix; otherwise,
     * it should be blank padded before the prefix is emitted.
     * After any left-hand padding and prefixing, emit zeroes
     * required by a decimal [diouxX] precision, then print the
     * string proper, then emit zeroes required by any leftover
     * floating precision; finally, if LADJUST, pad with blanks.
     * If flags&FPT, ch must be in [aAeEfg].
     *
     * Compute actual size, so we know how much to pad.
     * size excludes decimal prec; realsz includes it.
     */
    /* C99: '+' forces a sign and ' ' puts a space in front of a value that
       has no sign. This includes inf and nan */
    if (sign == '\0') {
        if (FMT_IS_FORCESIGN(self->spec.flags)) {
            sign = '+';
        }
        else if (FMT_IS_SPACEIFPOS(self->spec.flags)) {
            sign = ' ';
        }
    }

    realsz = dprec > size ? dprec : size;
    if (sign) {
        realsz++;
    }
    if (doHexPrefix) {
        realsz+= 2;
    }

    /* right-adjusting blank padding. Not with '0' (zero padding) and not with
       '-' (left-adjusting padding) */
    if (!FMT_IS_LEFTJUST(self->spec.flags) && !FMT_IS_PADZEROS(self->spec.flags)) {
        __fmt_write_char_rep (self, ' ', self->spec.min_field_width - realsz);
    }

    /* prefix */
    if (sign) {
        __fmt_write_char (self, sign);
    }
    if (doHexPrefix) {
        __fmt_write_string (self, ox, 2);
    }

    /* right-adjusting zero padding. '0' is ignored together with '-' */
    if (FMT_IS_PADZEROS(self->spec.flags) && !FMT_IS_LEFTJUST(self->spec.flags)) {
        __fmt_write_char_rep (self, '0', self->spec.min_field_width - realsz);
    }

    /* leading zeroes from decimal precision */
    __fmt_write_char_rep (self, '0', dprec - size);

    /* the string or number proper */
    if (isSpecial) {
        /* "inf" or "nan" */
        __fmt_write_string (self, cp, size);
    }
    /* glue together f_p fragments */
    else if (ch >= 'f') {        /* 'f' or 'g' */
        if (_fpvalue == 0) {
            /* kludge for __dtoa irregularity */
            __fmt_write_char (self, '0');
            if (expt < ndig || (self->spec.flags & __FMT_ALTFORM) != 0) {
                __fmt_write_string (self, decimal_point, decp_len);
                __fmt_write_char_rep (self, '0', ndig - 1);
            }
        } else if (expt <= 0) {
            __fmt_write_char (self, '0');
            if (expt || ndig || (self->spec.flags & __FMT_ALTFORM) != 0) {
                __fmt_write_string (self, decimal_point, decp_len);
                __fmt_write_char_rep (self, '0', -expt);
                __fmt_write_string (self, cp, ndig);
            }
        } else {
            char *convbuf = cp;
            PRINTANDPAD(self, cp, convbuf + ndig, lead, '0');
            cp += lead;
#ifdef _WANT_IO_C99_FORMATS
            if (flags & GROUPING) {
                while (nseps > 0 || nrepeats > 0) {
                    if (nrepeats > 0) {
                        nrepeats--;
                    } else {
                        grouping--;
                        nseps--;
                    }
                    __fmt_write_string (self, thousands_sep, thsnd_len);
                    PRINTANDPAD (self, cp, convbuf + ndig, *grouping, '0');
                    cp += *grouping;
                }
                if (cp > convbuf + ndig) {
                    cp = convbuf + ndig;
                }
            }
#endif
            if (expt < ndig || (self->spec.flags & __FMT_ALTFORM) != 0) {
                __fmt_write_string (self, decimal_point, decp_len);
            }
            PRINTANDPAD (self, cp, convbuf + ndig, ndig - expt, '0');
        }
    } else {        /* 'a', 'A', 'e', or 'E' */
        if (ndig > 1 || (self->spec.flags & __FMT_ALTFORM) != 0) {
            __fmt_write_string (self, cp, 1);
            cp++;
            __fmt_write_string (self, decimal_point, decp_len);
            if (doHexPrefix || _fpvalue) {
                __fmt_write_string (self, cp, ndig - 1);
            } else {  /* 0.[0..] */
                /* __dtoa irregularity */
                __fmt_write_char_rep (self, '0', ndig - 1);
            }
            __fmt_write_char_rep (self, '0', trailingZeros);   /* %a/%A */
        } else {  /* XeYYY */
            __fmt_write_string (self, cp, 1);
        }
        __fmt_write_string (self, expstr, expsize);
    }

    /* left-adjusting padding (always blank) */
    if (FMT_IS_LEFTJUST(self->spec.flags)) {
        __fmt_write_char_rep (self, ' ', self->spec.min_field_width - realsz);
    }

    if (dtoaBuf) {
        freedtoa (dtoaBuf);
    }

    return format;
}

void __fmt_init_fp(fmt_t* _Nonnull _Restrict self, void* _Nullable _Restrict s, fmt_putc_t _Nonnull putc_f, fmt_write_t _Nonnull write_f, bool doContCountingOnError)
{
    __fmt_common_init(self, s, putc_f, write_f, doContCountingOnError);
    self->format_cb = __fmt_format_fp;
}
