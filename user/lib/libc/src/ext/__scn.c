//
//  __scn.c
//  libc
//
//  Created by Dietmar Planitzer on 3/2/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <ctype.h>
#include <errno.h>
#include <ext/__scn.h>
#include <ext/__utf8.h>
#include <_wchar.h>
#include <ext/limits.h>
#include <ext/math.h>
#include <float.h>
#include <string.h>
#include <stdio.h>

union s32_64 {
    long long   l64;
    long        l32;
};

union u32_64 {
    unsigned long long  u64;
    unsigned long       u32;
};


int __scn_getc(scn_t* _Nonnull self)
{
    char ch;
    const ssize_t r = self->getc_cb(&ch, self->stream);

    if (r == 1) {
        // Wide mode counts characters: the continuation bytes of a UTF-8
        // sequence don't count
        if (!self->isWide || !__utf8_iscont(ch)) {
            self->chars_read++;
        }
        // A byte as an unsigned char. Otherwise bytes >= 0x80 would be negative
        // and the byte 0xff would look like EOF
        return (int)(unsigned char)ch;
    }
    else if (r == 0) {
        scn_seteof(self);
    }
    else {
        scn_setfailed(self);
    }

    return EOF;
}

int __scn_ungetc(scn_t* _Nonnull self, int ch)
{
    const int r = self->ungetc_cb(ch, self->stream);

    if (r == -1 && ch != -1) {
        scn_setfailed(self);
    }
    if (ch != -1 && (!self->isWide || !__utf8_iscont(ch))) {
        self->chars_read--;
    }

    return ch;
}

static const char* _Nonnull _parse_length_mod(scn_t* _Nonnull _Restrict self, const char * _Nonnull _Restrict format)
{
    scn_cspec_t* spec = &self->spec;

    switch (*format++) {
        case 'l':
            if (*format == 'l') {
                format++;
                spec->lm = SCN_LM_ll;
            } else {
                spec->lm = SCN_LM_l;
            }
            break;

        case 'h':
            if (*format == 'h') {
                format++;
                spec->lm = SCN_LM_hh;
            } else {
                spec->lm = SCN_LM_h;
            }
            break;

        case 'j':
#if INTMAX_WIDTH == 64
            spec->lm = SCN_LM_ll;
#else
            spec->lm = SCN_LM_none;
#endif
            break;

        case 'z':
#if SSIZE_WIDTH == 64
            spec->lm = SCN_LM_ll;
#else
            spec->lm = SCN_LM_none;
#endif
            break;

        case 't':
#if PTRDIFF_WIDTH == 64
            spec->lm = SCN_LM_ll;
#else
            spec->lm = SCN_LM_none;
#endif
            break;

        case 'L':   // long double
            spec->lm = SCN_LM_L;
            break;

        default:
            format--;
            break;
    }
    
    return format;
}

static int _atoi(const char* _Nonnull _Restrict str, char* _Nonnull * _Nullable _Restrict str_end)
{
    long r;

    if (__strtoi32(str, str_end, 10, &r) == 0) {
        return (int) r;
    }
    else {
        return 0;
    }
}

// Expects that 'format' points to the first character after the '%'.
static const char* _Nonnull _parse_conv_spec(scn_t* _Nonnull _Restrict self, const char* _Nonnull _Restrict format, va_list* _Nonnull _Restrict ap)
{
    scn_cspec_t* spec = &self->spec;
    char ch;

    spec->max_field_width = -1;
    spec->lm = SCN_LM_none;
    spec->flags = 0;

    // Flags
    if (*format == '*') {
        format++;
        spec->flags |= __SCN_SUPPRESSED;
    }

    // Maximum field width
    ch = *format;
    if (ch >= '1' && ch <= '9') {
        char* end;

        spec->max_field_width = _atoi(format, &end);
        format = end;
    }
    
    // Length modifier
    return _parse_length_mod(self, format);
}


void __scn_skip_ws(scn_t* _Nonnull self)
{
    for (;;) {
        const int ch = __scn_getc(self);

        if (ch == EOF || !isspace(ch)) {
            __scn_ungetc(self, ch);
            break;
        }
    }
}

void __scn_fail(scn_t* _Nonnull self, size_t startPos)
{
    if (self->chars_read == startPos && (scn_eof(self) || scn_failed(self))) {
        self->flags |= __SCN_INPUTFAIL;
    }
    else {
        self->flags |= __SCN_MATCHFAIL;
    }
}

// Matches the single character 'fch' of the format string. Pushes a character
// that doesn't match back (C99 7.19.6.2p6).
static void _match_char(scn_t* _Nonnull self, unsigned char fch)
{
    const size_t start = self->chars_read;
    const int ch = __scn_getc(self);

    if (ch != fch) {
        __scn_ungetc(self, ch);
        __scn_fail(self, start);
    }
}

#define __ST_SIGN   0
#define __ST_BASE   1
#define __ST_NUM    2
#define __ST_END    3

// Scans an integer of the form:
// [+|-][0b|0B|0x|0X|0](0-9)+
// The field width limits the number of characters consumed. Redundant leading
// zeros are consumed but not stored so that they can't push significant digits
// out of the digit buffer. The buffer keeps up to __SCN_MAX_DIGITS - 1
// characters which includes the sign, prefix and one carry digit to enable the
// caller to detect overflow. We continue to consume consecutive digits once the
// buffer is full until there is no more valid digit.
static void _lex_int(scn_t* _Nonnull self, int base)
{
    char* p = self->u.digits;
    const int max_n = (self->spec.max_field_width < 0) ? INT_MAX : self->spec.max_field_width;
    int state = __ST_SIGN, i = 0, n = 0, d;     // i: characters stored, n: characters consumed
    bool hasDigit = false;                      // a nonzero digit was stored
    bool hasZero = false;                       // a leading zero was stored
    int ch = __scn_getc(self);

    while (state < __ST_END && n < max_n) {
        switch (state) {
            case __ST_SIGN:
                if (ch == '-' || ch == '+') {
                    p[i++] = ch;
                    n++;
                    ch = __scn_getc(self);
                }
                state = __ST_BASE;
                break;

            case __ST_BASE:
                state = __ST_NUM;
                if ((base == 0 || base == 2 || base == 8 || base == 16) && ch == '0') {
                    // A leading '0' is a digit in any case. It may be followed by
                    // a 0b or 0x prefix
                    p[i++] = '0';
                    n++;
                    hasZero = true;
                    ch = __scn_getc(self);
                    if (n == max_n) {
                        break;
                    }

                    if ((base == 0 || base == 2) && (ch == 'b' || ch == 'B')) {
                        base = 2;
                    }
                    else if ((base == 0 || base == 16) && (ch == 'x' || ch == 'X')) {
                        base = 16;
                    }
                    else {
                        if (base == 0) {
                            base = 8;
                        }
                        break;
                    }

                    // Prefix
                    p[i++] = (base == 16) ? 'x' : 'b';
                    n++;
                    hasZero = false;
                    ch = __scn_getc(self);
                }
                break;

            case __ST_NUM:
                if (ch == EOF) {
                    state = __ST_END;
                    break;
                }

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
                    state = __ST_END;
                    break;
                }

                if (d >= base) {
                    state = __ST_END;
                    break;
                }

                n++;
                if (d == 0 && !hasDigit && hasZero) {
                    // Redundant leading zero
                }
                else if (i < __SCN_MAX_DIGITS - 1) {
                    // Leave room for the trailing NUL
                    p[i++] = ch;
                    if (d != 0) {
                        hasDigit = true;
                    }
                    else {
                        hasZero = true;
                    }
                }
                ch = __scn_getc(self);
                break;
        }
    }

    p[i] = '\0';
    __scn_ungetc(self, ch);
}


static void _scan_chars(scn_t* _Nonnull _Restrict self, va_list* _Nonnull _Restrict ap)
{
    const bool suppressed = SCN_SUPPRESSED(self->spec.flags);
    // A suppressed conversion has no argument
    char* p = (suppressed) ? NULL : scn_arg(ap, char*);
    const size_t nchars = (self->spec.max_field_width < 0) ? 1 : self->spec.max_field_width;
    const size_t start = self->chars_read;
    size_t n = 0;

    // C99: matches exactly 'nchars' characters
    while (n < nchars) {
        const int ch = __scn_getc(self);

        if (ch == EOF) {
            break;
        }
        
        if (!suppressed) {
            *p++ = (unsigned char)ch;
        }
        n++;
    }

    if (n < nchars) {
        __scn_fail(self, start);
        return;
    }

    self->conversions++;
    if (!suppressed) {
        self->fields_assigned++;
    }
}

static void _scan_string(scn_t* _Nonnull _Restrict self, va_list* _Nonnull _Restrict ap)
{
    const bool suppressed = SCN_SUPPRESSED(self->spec.flags);
    // A suppressed conversion has no argument
    char* p = (suppressed) ? NULL : scn_arg(ap, char*);
    const size_t nchars = (self->spec.max_field_width < 0) ? INT_MAX : self->spec.max_field_width;
    size_t n = 0;

    __scn_skip_ws(self);
    const size_t start = self->chars_read;

    // The white space character that ends the string remains unread. No
    // character is read beyond the field width.
    while (n < nchars) {
        const int ch = __scn_getc(self);

        if (ch == EOF) {
            break;
        }
        if (isspace(ch)) {
            __scn_ungetc(self, ch);
            break;
        }

        if (!suppressed) {
            *p++ = (unsigned char)ch;
        }
        n++;
    }

    if (n == 0) {
        __scn_fail(self, start);
        return;
    }

    self->conversions++;
    if (!suppressed) {
        *p = '\0';
        self->fields_assigned++;
    }
}

// original call: scanf("%[0-9]hello")
// 'format' at entry: "0-9]hello"
// 'format' at return: "hello"
// See C23 draft, p336
static const char* _Nonnull _parse_scanset(scn_t* _Nonnull _Restrict self, const char* _Nonnull _Restrict format, bool * _Nonnull _Restrict pNegated)
{
    memset(&self->u.scanset, 0, __SCN_SCANSET_SIZE);


    // look for '^' -> negated
    if (*format == '^') {
        format++;
        *pNegated = true;
    }
    
    // look for ']' -> scan for closing bracket too
    if (*format == ']') {
        format++;
        scn_addchar(self, ']');
    }

    // pick up all remaining characters while handling range specifiers properly:
    // [-x] -> not a range; '-' and 'x' are set members
    // [x-] -> not a range; 'x' and '-' are set members
    // [0-9] -> range '0', '1', ... '9' are set members
    // [a-zA-Z] -> two ranges
    for (;;) {
        const unsigned char ch = *format;

        if (ch == '\0') {
            break;
        }
        if (ch == ']') {
            // consume ']'
            format++;
            break;
        }
        

        // check whether this is a range
        if (format[1] == '-' && format[2] != '\0' && format[2] != ']') {
            // range
            const unsigned char lo = ch;
            const unsigned char up = format[2];

            // 'int' because 'c <= up' is always true for an unsigned char if 'up'
            // is 0xff
            for (int c = lo; c <= up; c++) {
                scn_addchar(self, c);
            }

            format += 2;
        }
        else {
            // individual character
            scn_addchar(self, ch);
            format++;
        }
    }

    return format;
}

static const char* _scan_set(scn_t* _Nonnull _Restrict self, va_list* _Nonnull _Restrict ap, const char* _Nonnull _Restrict format)
{
    const bool suppressed = SCN_SUPPRESSED(self->spec.flags);
    // A suppressed conversion has no argument
    char* p = (suppressed) ? NULL : scn_arg(ap, char*);
    const size_t nchars = (self->spec.max_field_width < 0) ? INT_MAX : self->spec.max_field_width;
    const size_t start = self->chars_read;
    bool negated = false;
    size_t n = 0;

    format = _parse_scanset(self, format, &negated);

    while (n < nchars) {
        const int ch = __scn_getc(self);

        if (ch == EOF) {
            break;
        }
        
        const int is = scn_haschar(self, ch);
        if ((!negated && !is) || (negated && is)) {
            __scn_ungetc(self, ch);
            break;
        }

        if (!suppressed) {
            *p++ = (unsigned char)ch;
        }
        n++;
    }

    // C99: an empty match is a failure
    if (n == 0) {
        __scn_fail(self, start);
        return format;
    }

    self->conversions++;
    if (!suppressed) {
        *p = '\0';
        self->fields_assigned++;
    }

    return format;
}

// Wide character conversions (%lc, %ls, %l[). The input is UTF-8 and each
// character is stored as a wide character. The field width counts characters,
// not bytes. Whether a character ends the input item is decided from its first
// byte. This way only that one byte has to be pushed back. Non-ASCII characters
// are never white space and never a member of a scanset (the scanset is a set
// of bytes).

// Reads the remaining bytes of the UTF-8 character whose first byte 'b' was
// already read. Returns false and sets errno to EILSEQ on an encoding error.
static bool _read_utf8(scn_t* _Nonnull self, int b, uint32_t* _Nonnull pcp)
{
    __utf8_state_t st;
    char ch = (char)b;
    int r;

    __utf8_state_init(&st);
    r = __utf8_decode(&st, &ch, 1, pcp);
    while (r == __UTF8_INCOMPLETE) {
        const int c = __scn_getc(self);

        if (c == EOF) {
            r = __UTF8_INVALID;
            break;
        }
        ch = (char)c;
        r = __utf8_decode(&st, &ch, 1, pcp);
    }

    if (r == __UTF8_INVALID) {
        errno = EILSEQ;
        return false;
    }
    return true;
}

// Stores the character 'cp' either as a wide character or as its UTF-8 bytes
static void _store_char(void* _Nonnull * _Nonnull pp, uint32_t cp, bool storeWide)
{
    if (storeWide) {
        wchar_t* p = *pp;

        *p++ = (wchar_t)cp;
        *pp = p;
    }
    else {
        char* p = *pp;

        p += __utf8_encode(cp, p);
        *pp = p;
    }
}

// %lc. Also %c in wide mode with 'storeWide' false: the characters are stored
// as UTF-8 bytes then
static void _scan_wchars(scn_t* _Nonnull _Restrict self, va_list* _Nonnull _Restrict ap, bool storeWide)
{
    const bool suppressed = SCN_SUPPRESSED(self->spec.flags);
    void* p = (suppressed) ? NULL : scn_arg(ap, void*);
    const size_t nchars = (self->spec.max_field_width < 0) ? 1 : self->spec.max_field_width;
    const size_t start = self->chars_read;
    size_t n = 0;

    while (n < nchars) {
        const int b = __scn_getc(self);
        uint32_t cp;

        if (b == EOF) {
            break;
        }
        if (!_read_utf8(self, b, &cp)) {
            self->flags |= __SCN_MATCHFAIL;
            return;
        }

        if (!suppressed) {
            _store_char(&p, cp, storeWide);
        }
        n++;
    }

    if (n < nchars) {
        __scn_fail(self, start);
        return;
    }

    self->conversions++;
    if (!suppressed) {
        self->fields_assigned++;
    }
}

// %ls and %l[. 'isSet' selects %l[ with the scanset in 'self' and 'negated'.
// Also %s and %[ in wide mode with 'storeWide' false: the characters are stored
// as UTF-8 bytes then
static void _scan_wstring(scn_t* _Nonnull _Restrict self, va_list* _Nonnull _Restrict ap, bool isSet, bool negated, bool storeWide)
{
    const bool suppressed = SCN_SUPPRESSED(self->spec.flags);
    void* p = (suppressed) ? NULL : scn_arg(ap, void*);
    const size_t nchars = (self->spec.max_field_width < 0) ? INT_MAX : self->spec.max_field_width;
    size_t n = 0;

    if (!isSet) {
        __scn_skip_ws(self);
    }
    const size_t start = self->chars_read;

    while (n < nchars) {
        const int b = __scn_getc(self);
        uint32_t cp;
        bool isEnd;

        if (b == EOF) {
            break;
        }

        if (isSet) {
            const bool is = (b < 0x80) ? scn_haschar(self, b) : false;
            isEnd = (!negated && !is) || (negated && is);
        }
        else {
            isEnd = (b < 0x80 && isspace(b));
        }
        if (isEnd) {
            __scn_ungetc(self, b);
            break;
        }

        if (!_read_utf8(self, b, &cp)) {
            self->flags |= __SCN_MATCHFAIL;
            return;
        }
        if (!suppressed) {
            _store_char(&p, cp, storeWide);
        }
        n++;
    }

    if (n == 0) {
        __scn_fail(self, start);
        return;
    }

    self->conversions++;
    if (!suppressed) {
        _store_char(&p, 0, storeWide);
        self->fields_assigned++;
    }
}

static int _lm_conv_nbits(char lm)
{
    switch (lm) {
        case SCN_LM_hh:     return INT32_WIDTH;
        case SCN_LM_h:      return INT32_WIDTH;
        case SCN_LM_none:   return INT32_WIDTH;
        case SCN_LM_l:      return LONG_WIDTH;
        case SCN_LM_ll:     return LLONG_WIDTH;
        case SCN_LM_L:      return LDBL_WIDTH;
    }
}

static void _scan_int(scn_t* _Nonnull _Restrict self, int base, va_list* _Nonnull _Restrict ap)
{
    union s32_64 val;
    char* end;

    __scn_skip_ws(self);
    const size_t start = self->chars_read;
    _lex_int(self, base);

    if (scn_failed(self)) {
        return;
    }


    // The input must contain at least one digit ("-" or "" don't match)
    if (_lm_conv_nbits(self->spec.lm) == 64) {
        __strtoi64((const char*)self->u.digits, &end, base, &val.l64);
    }
    else {
        __strtoi32((const char*)self->u.digits, &end, base, &val.l32);
    }
    if (end == (char*)self->u.digits) {
        __scn_fail(self, start);
        return;
    }

    self->conversions++;
    if (SCN_SUPPRESSED(self->spec.flags) || self->spec.lm == SCN_LM_L) {
        return;
    }

    
    void* p = scn_arg(ap, void*);
    switch (self->spec.lm) {
        case SCN_LM_hh:    *(signed char*)p = __clamp(val.l32, SCHAR_MIN, SCHAR_MAX); break;
        case SCN_LM_h:     *(signed short*)p = __clamp(val.l32, SHRT_MIN, SHRT_MAX); break;
        case SCN_LM_none:  *(signed int*)p = val.l32; break;
#if LONG_WIDTH == 64
        case SCN_LM_l:     *(signed long*)p = val.l64; break;
#else
        case SCN_LM_l:     *(signed long*)p = val.l32; break;
#endif
        case SCN_LM_ll:    *(signed long long*)p = val.l64; break;
    }

    self->fields_assigned++;
}

static void _scan_uint(scn_t* _Nonnull _Restrict self, int base, va_list* _Nonnull _Restrict ap)
{
    union u32_64 val;
    char* end;

    __scn_skip_ws(self);
    const size_t start = self->chars_read;
    _lex_int(self, base);

    if (scn_failed(self)) {
        return;
    }


    // The input must contain at least one digit ("-" or "" don't match)
    if (_lm_conv_nbits(self->spec.lm) == 64) {
        __strtou64((const char*)self->u.digits, &end, base, &val.u64);
    }
    else {
        __strtou32((const char*)self->u.digits, &end, base, &val.u32);
    }
    if (end == (char*)self->u.digits) {
        __scn_fail(self, start);
        return;
    }

    self->conversions++;
    if (SCN_SUPPRESSED(self->spec.flags) || self->spec.lm == SCN_LM_L) {
        return;
    }

    
    void* p = scn_arg(ap, void*);
    switch (self->spec.lm) {
        case SCN_LM_hh:    *(unsigned char*)p = __min(val.u32, UCHAR_MAX); break;
        case SCN_LM_h:     *(unsigned short*)p = __min(val.u32, USHRT_MAX); break;
        case SCN_LM_none:  *(unsigned int*)p = val.u32; break;
#if LONG_WIDTH == 64
        case SCN_LM_l:     *(unsigned long*)p = val.u64; break;
#else
        case SCN_LM_l:     *(unsigned long*)p = val.u32; break;
#endif
        case SCN_LM_ll:    *(unsigned long long*)p = val.u64; break;
    }

    self->fields_assigned++;
}

static void _scan_out_nchars(scn_t* _Nonnull _Restrict self, va_list* _Nonnull _Restrict ap)
{
    const size_t n = self->chars_read;

    if (SCN_SUPPRESSED(self->spec.flags) || self->spec.lm == SCN_LM_L) {
        return;
    }
    char* p = scn_arg(ap, char*);

    switch (self->spec.lm) {
        case SCN_LM_hh:     *(signed char*)p = __min(n, SCHAR_MAX);   break;
        case SCN_LM_h:      *(short*)p = __min(n, SHRT_MAX);          break;
        case SCN_LM_none:   *(int*)p = __min(n, INT_MAX);             break;
        case SCN_LM_l:      *(long*)p = __min(n, LONG_MAX);           break;
        case SCN_LM_ll:     *(long long*)p = __min(n, LLONG_MAX);     break;
    }
}

static const char* _Nonnull _scan_arg(scn_t* _Nonnull _Restrict self, const char* _Nonnull _Restrict format, va_list* _Nonnull _Restrict ap)
{
    // An incomplete conversion specification at the end of the format string
    if (*format == '\0') {
        self->flags |= __SCN_MATCHFAIL;
        return format;
    }

    switch (*format++) {
        case '%':
            // C99 7.19.6.2p8: leading white space is skipped
            __scn_skip_ws(self);
            _match_char(self, '%');
            break;

        // In wide mode (wscanf) %c, %s and %[ read characters and store them as
        // UTF-8 bytes. The field width counts characters
        case 'c':
            if (self->spec.lm == SCN_LM_l || self->isWide) {
                _scan_wchars(self, ap, self->spec.lm == SCN_LM_l);
            }
            else {
                _scan_chars(self, ap);
            }
            break;

        case 's':
            if (self->spec.lm == SCN_LM_l || self->isWide) {
                _scan_wstring(self, ap, false, false, self->spec.lm == SCN_LM_l);
            }
            else {
                _scan_string(self, ap);
            }
            break;

        case '[':
            if (self->spec.lm == SCN_LM_l || self->isWide) {
                bool negated = false;

                format = _parse_scanset(self, format, &negated);
                _scan_wstring(self, ap, true, negated, self->spec.lm == SCN_LM_l);
            }
            else {
                format = _scan_set(self, ap, format);
            }
            break;
        case 'd':   _scan_int(self, 10, ap); break;
        case 'i':   _scan_int(self, 0, ap); break;
        case 'o':   _scan_uint(self, 8, ap); break;
        case 'b':   // fall through
        case 'B':   _scan_uint(self, 2, ap); break;
        case 'x':   // fall through
        case 'X':   _scan_uint(self, 16, ap); break;
        case 'u':   _scan_uint(self, 10, ap); break;
        case 'n':   _scan_out_nchars(self, ap); break;
        case 'p':
#if defined(__LP64__) || defined(__LLP64__)
            if (self->spec.lm == SCN_LM_none) {
                self->spec.lm = SCN_LM_ll;
            }
#endif
            _scan_uint(self, 16, ap);
            break;
        
        default:
            if (self->scan_cb) {
                format = self->scan_cb(self, --format, ap);
            }
            else {
                // Not supported (e.g. floating point with iscanf())
                self->flags |= __SCN_MATCHFAIL;
            }
            break;
    }

    return format;
}


void __scn_init_i(scn_t* _Nonnull _Restrict self, void* _Nullable _Restrict s, scn_getc_t _Nonnull getc_f, scn_ungetc_t _Nonnull ungetc_f)
{
    __scn_common_init(self, s, getc_f, ungetc_f);
}

void __scn_deinit(scn_t* _Nullable self)
{
    if (self) {
        self->stream = NULL;
        self->getc_cb = NULL;
        self->ungetc_cb = NULL;
        self->scan_cb = NULL;
    }
}

int __scn_scan(scn_t* _Nonnull _Restrict self, const char* _Nonnull _Restrict format, va_list ap)
{
    self->chars_read = 0;
    self->fields_assigned = 0;
    self->conversions = 0;
    self->flags = 0;

    // Reaching the end of input doesn't stop the scan by itself. E.g. a %n
    // directive at the end of the format string still needs to be processed.
    while ((self->flags & (__SCN_HASERR | __SCN_MATCHFAIL | __SCN_INPUTFAIL)) == 0) {
        const unsigned char fch = *format;

        if (fch == '\0') {
            break;
        }
        else if (fch == '%') {
            format = _scan_arg(self, _parse_conv_spec(self, ++format, &ap), &ap);
        }
        else if (isspace(fch)) {
            // A white space directive matches any amount of white space
            // including none
            while (isspace((unsigned char)*format)) {
                format++;
            }
            __scn_skip_ws(self);
        }
        else {
            format++;
            _match_char(self, fch);
        }
    }


    // C99 7.19.6.2p16: EOF if an input failure occurs before the first
    // conversion. Otherwise the number of assigned input items which may be 0
    // in the event of an early matching failure.
    if ((self->flags & (__SCN_HASERR | __SCN_INPUTFAIL)) != 0 && self->conversions == 0) {
        return EOF;
    }
    return self->fields_assigned;
}
