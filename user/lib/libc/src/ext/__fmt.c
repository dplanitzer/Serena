// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include <ext/__fmt.h>
#include <ext/limits.h>
#include <ext/math.h>
#include <string.h>
#include <ext/string.h>
#if ___STDC_HOSTED__ == 1
// Wide characters (%lc, %ls) are only supported by libc. Not by the kernel
#include <errno.h>
#include <ext/__utf8.h>
#include <_wchar.h>
#endif

union s32_64 {
    long long   l64;
    long        l32;
};

union u32_64 {
    unsigned long long  u64;
    unsigned long       u32;
};

#define FMT_HAS_ERROR(x)                (((x) & __FMT_HASERR) == __FMT_HASERR)
#define FMT_CONT_COUNTING_ON_ERROR(x)   (((x) & __FMT_CONTCNTONERR) == __FMT_CONTCNTONERR)


// Nothing is written anymore once a write has failed. In "continue counting"
// mode (snprintf) the characters are still counted, including the ones whose
// write failed. This gives snprintf() the length of the complete output.
void __fmt_write_char(fmt_t* _Nonnull self, char ch)
{
    if (!FMT_HAS_ERROR(self->flags)) {
        if (self->putc_cb(ch, self->stream) == 1) {
            self->chars_written++;
            return;
        }
        self->flags |= __FMT_HASERR;
    }

    if (FMT_CONT_COUNTING_ON_ERROR(self->flags)) {
        self->chars_written++;
    }
}

void __fmt_write_string(fmt_t *_Nonnull _Restrict self, const char* _Nonnull _Restrict str, ssize_t len)
{
    if (len <= 0) {
        return;
    }

    if (!FMT_HAS_ERROR(self->flags)) {
        if (self->write_cb(self->stream, str, len) == len) {
            self->chars_written += len;
            return;
        }
        self->flags |= __FMT_HASERR;
    }

    if (FMT_CONT_COUNTING_ON_ERROR(self->flags)) {
        self->chars_written += len;
    }
}

void __fmt_write_char_rep(fmt_t* _Nonnull self, char ch, int count)
{
    while (count-- > 0) {
        __fmt_write_char(self, ch);
    }
}

static const char* _Nonnull _parse_length_mod(fmt_t* _Nonnull _Restrict self, const char * _Nonnull _Restrict format)
{
    fmt_cspec_t* spec = &self->spec;

    switch (*format) {
        case 'l':
            format++;
            if (*format == 'l') {
                format++;
                spec->lm = FMT_LM_ll;
            } else {
                spec->lm = FMT_LM_l;
            }
            break;

        case 'h':
            format++;
            if (*format == 'h') {
                format++;
                spec->lm = FMT_LM_hh;
            } else {
                spec->lm = FMT_LM_h;
            }
            break;

        case 'j':
            format++;
#if INTMAX_WIDTH == 64
            spec->lm = FMT_LM_ll;
#else
            spec->lm = FMT_LM_none;
#endif
            break;

        case 'z':
            format++;
#if SSIZE_WIDTH == 64
            spec->lm = FMT_LM_ll;
#else
            spec->lm = FMT_LM_none;
#endif
            break;

        case 't':
            format++;
#if PTRDIFF_WIDTH == 64
            spec->lm = FMT_LM_ll;
#else
            spec->lm = FMT_LM_none;
#endif
            break;

#if ___STDC_HOSTED__ == 1
        case 'L':   // long double
            format++;
            spec->lm = FMT_LM_L;
            break;
#endif

        default:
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
static const char* _Nonnull _parse_conv_spec(fmt_t* _Nonnull _Restrict self, const char* _Nonnull _Restrict format, va_list* _Nonnull _Restrict ap)
{
    fmt_cspec_t* spec = &self->spec;
    char ch;

    spec->min_field_width = 0;
    spec->prec = 0;
    spec->lm = FMT_LM_none;
    spec->flags = 0;

    // Fast path: nothing but the conversion specifier. All flags, digits, '.', '*' and
    // 'L' come before 'a'
    ch = *format;
    if (ch >= 'a' && ch != 'l' && ch != 'h' && ch != 'z' && ch != 'j' && ch != 't') {
        return format;
    }

    // Flags
    bool done = false;
    while (!done) {
        ch = *format++;
        
        switch (ch) {
            case '\0':  return --format;
            case '-':   spec->flags |= __FMT_LEFTJUST; break;
            case '+':   spec->flags |= __FMT_FORCESIGN; break;
            case ' ':   spec->flags |= __FMT_SPACEIFPOS; break;
            case '#':   spec->flags |= __FMT_ALTFORM; break;
            case '0':   spec->flags |= __FMT_PADZEROS; break;
            default:    --format; done = true; break;
        }
    }

    // Minimum field width
    ch = *format;
    if (ch == '*') {
        const int w = fmt_arg(ap, int);

        // C99 7.19.6.1: a negative field width is a '-' flag followed by a
        // positive field width
        if (w < 0) {
            spec->flags |= __FMT_LEFTJUST;
            spec->min_field_width = (w == INT_MIN) ? INT_MAX : -w;
        }
        else {
            spec->min_field_width = w;
        }
        format++;
    }
    else if (ch >= '1' && ch <= '9') {
        char* end;

        spec->min_field_width = _atoi(format, &end);
        format = end;
    }

    // Precision
    if (*format == '.') {
        format++;
        ch = *format;

        if (ch == '*') {
            const int prec = fmt_arg(ap, int);

            // C99 7.19.6.1: a negative precision is taken as if the precision
            // were omitted
            if (prec >= 0) {
                spec->prec = prec;
                spec->flags |= __FMT_HASPREC;
            }
            format++;
        }
        else {
            if (ch >= '0' && ch <= '9') {
                char* end;

                spec->prec = _atoi(format, &end);
                format = end;
            }
            spec->flags |= __FMT_HASPREC;
        }
    }
    
    // Length modifier
    return _parse_length_mod(self, format);
}

static void _format_int_field(fmt_t* _Nonnull _Restrict self, const char* _Nonnull _Restrict buf, size_t len)
{
    const fmt_cspec_t* spec = &self->spec;

    // Fast path: no flags, precision or field width. Only a '-' sign is printed
    if (spec->flags == 0 && spec->min_field_width == 0) {
        if (*buf == '+') {
            buf++;
            len--;
        }
        __fmt_write_string(self, buf, (ssize_t)len);
        return;
    }

    const char* sign = buf;
    const char* digits = &buf[1];
    const int nAllDigits = (int)len - 1;
    // C99: a value of 0 with a precision of 0 prints no digits
    const bool isEmpty = FMT_IS_HASPREC(spec->flags) && spec->prec == 0 && digits[0] == '0' && nAllDigits == 1;
    const int nDigits = (isEmpty) ? 0 : nAllDigits;
    int nLeadingZeros = FMT_IS_HASPREC(spec->flags) ? __max(spec->prec - nAllDigits, 0) : 0;
    int nSign = 1;

    if (!FMT_IS_FORCESIGN(spec->flags) && *sign == '+') {
        if (FMT_IS_SPACEIFPOS(spec->flags)) {
            sign = " ";
        } else {
            sign = "";
            nSign = 0;
        }
    }

    const int slen = nSign + nLeadingZeros + nDigits;
    int nspaces = (spec->min_field_width > slen) ? spec->min_field_width - slen : 0;

    if (FMT_IS_PADZEROS(spec->flags) && !FMT_IS_HASPREC(spec->flags) && !FMT_IS_LEFTJUST(spec->flags)) {
        nLeadingZeros += nspaces;
        nspaces = 0;
    }

    if (nspaces > 0 && !FMT_IS_LEFTJUST(spec->flags)) {
        __fmt_write_char_rep(self, ' ', nspaces);
    }

    if (nSign > 0) {
        __fmt_write_char(self, *sign);
    }
    if (nLeadingZeros > 0) {
        __fmt_write_char_rep(self, '0', nLeadingZeros);
    }
    if (nDigits > 0) {
        __fmt_write_string(self, digits, nDigits);
    }

    if (nspaces > 0 && FMT_IS_LEFTJUST(spec->flags)) {
        __fmt_write_char_rep(self, ' ', nspaces);
    }
}

// 'forcePrefix' prints the radix prefix even for a value of 0 (%p).
static void _format_uint_field(fmt_t* _Nonnull _Restrict self, int base, bool isUppercase, bool forcePrefix, const char* _Nonnull _Restrict buf, size_t len)
{
    const fmt_cspec_t* spec = &self->spec;

    // Fast path: no flags, precision or field width
    if (spec->flags == 0 && spec->min_field_width == 0) {
        __fmt_write_string(self, buf, (ssize_t)len);
        return;
    }

    const bool isZero = (len == 1 && buf[0] == '0');
    // C99: a value of 0 with a precision of 0 prints no digits
    bool isEmpty = FMT_IS_HASPREC(spec->flags) && spec->prec == 0 && isZero;
    int nLeadingZeros = FMT_IS_HASPREC(spec->flags) ? __max(spec->prec - (int)len, 0) : 0;
    int nRadixChars = 0;
    const char* radixChars = "";

    if (FMT_IS_ALTFORM(spec->flags)) {
        switch (base) {
            case 2:
            case 16:
                // C99: only a nonzero value gets the 0x prefix
                if (!isZero || forcePrefix) {
                    nRadixChars = 2;
                    if (base == 16) {
                        radixChars = (isUppercase) ? "0X" : "0x";
                    }
                    else {
                        radixChars = (isUppercase) ? "0B" : "0b";
                    }
                }
                break;

            case 8:
                // C99: increase the precision so that the first digit is a 0.
                // A value of 0 with a precision of 0 prints a single 0.
                if (isEmpty) {
                    isEmpty = false;
                }
                else if (nLeadingZeros == 0 && !isZero) {
                    nLeadingZeros = 1;
                }
                break;

            default:
                break;
        }
    }

    const int nDigits = (isEmpty) ? 0 : (int)len;
    const int slen = nRadixChars + nLeadingZeros + nDigits;
    int nspaces = (spec->min_field_width > slen) ? spec->min_field_width - slen : 0;

    if (FMT_IS_PADZEROS(spec->flags) && !FMT_IS_HASPREC(spec->flags) && !FMT_IS_LEFTJUST(spec->flags)) {
        nLeadingZeros += nspaces;
        nspaces = 0;
    }

    if (nspaces > 0 && !FMT_IS_LEFTJUST(spec->flags)) {
        __fmt_write_char_rep(self, ' ', nspaces);
    }

    __fmt_write_string(self, radixChars, nRadixChars);
    if (nLeadingZeros > 0) {
        __fmt_write_char_rep(self, '0', nLeadingZeros);
    }
    if (nDigits > 0) {
        __fmt_write_string(self, buf, nDigits);
    }

    if (nspaces > 0 && FMT_IS_LEFTJUST(spec->flags)) {
        __fmt_write_char_rep(self, ' ', nspaces);
    }
}

#if ___STDC_HOSTED__ == 1
// Marks the conversion as failed because of an encoding error: a wide
// character that isn't a valid Unicode code point
static void _set_encoding_error(fmt_t* _Nonnull self)
{
    self->flags |= (__FMT_HASERR | __FMT_ENCERR);
    errno = EILSEQ;
}

// In wide mode (__FMT_WIDE, the wprintf functions) the field width and the
// precision of %c, %s, %lc and %ls count wide characters. Otherwise they count
// bytes (C99 7.19.6.1 and 7.24.2.1).
#define FMT_IS_WIDE(self) \
(((self)->flags & __FMT_WIDE) == __FMT_WIDE)

// Writes the padding for a field with 'nbytes' bytes and 'nchars' characters
static void _write_padding(fmt_t* _Nonnull self, size_t nbytes, size_t nchars)
{
    const fmt_cspec_t* spec = &self->spec;
    const size_t len = (FMT_IS_WIDE(self)) ? nchars : nbytes;

    if (spec->min_field_width > 0 && (size_t)spec->min_field_width > len) {
        __fmt_write_char_rep(self, ' ', (int)(spec->min_field_width - len));
    }
}

// Writes the first 'nchars' wide characters of 'wcs' as UTF-8 with padding.
// 'nbytes' and 'nchars' must have been determined by _wcs_prefix()
static void _write_wcs(fmt_t* _Nonnull _Restrict self, const wchar_t* _Nonnull _Restrict wcs, size_t nbytes, size_t nchars)
{
    char buf[__UTF8_MAX];

    if (!FMT_IS_LEFTJUST(self->spec.flags)) {
        _write_padding(self, nbytes, nchars);
    }

    for (size_t i = 0; i < nchars; i++) {
        const int r = __utf8_encode((uint32_t)wcs[i], buf);

        __fmt_write_string(self, buf, r);
    }

    if (FMT_IS_LEFTJUST(self->spec.flags)) {
        _write_padding(self, nbytes, nchars);
    }
}

// Determines how many wide characters of 'wcs' are written: up to the
// terminating null wide character but at most 'maxlen' bytes (or characters in
// wide mode). A character is never split. No wide character is read beyond the
// ones that are written (C99 7.19.6.1p8). Returns false if a wide character
// isn't a valid code point.
static bool _wcs_prefix(fmt_t* _Nonnull _Restrict self, const wchar_t* _Nonnull _Restrict wcs, size_t maxlen, size_t* _Nonnull pnbytes, size_t* _Nonnull pnchars)
{
    const bool isWide = FMT_IS_WIDE(self);
    size_t nbytes = 0, nchars = 0;
    char buf[__UTF8_MAX];

    while (((isWide) ? nchars : nbytes) < maxlen && *wcs != 0) {
        const int r = __utf8_encode((uint32_t)*wcs++, buf);

        if (r < 0) {
            return false;
        }
        if (!isWide && nbytes + r > maxlen) {
            break;
        }
        nbytes += r;
        nchars++;
    }

    *pnbytes = nbytes;
    *pnchars = nchars;
    return true;
}

// %lc: the wint_t argument is written as a UTF-8 sequence
static void _format_wchar(fmt_t* _Nonnull _Restrict self, va_list* _Nonnull _Restrict ap)
{
    wchar_t wcs[2];
    size_t nbytes, nchars;

    wcs[0] = (wchar_t)fmt_arg(ap, int);     // wint_t is an int
    wcs[1] = 0;

    if (wcs[0] == 0) {
        // A null wide character is written as a NUL byte like %c does
        if (!FMT_IS_LEFTJUST(self->spec.flags)) {
            _write_padding(self, 1, 1);
        }
        __fmt_write_char(self, '\0');
        if (FMT_IS_LEFTJUST(self->spec.flags)) {
            _write_padding(self, 1, 1);
        }
        return;
    }

    if (!_wcs_prefix(self, wcs, (size_t)-1, &nbytes, &nchars)) {
        _set_encoding_error(self);
        return;
    }
    _write_wcs(self, wcs, nbytes, nchars);
}

// %ls: the wide string is written as UTF-8. The precision is the maximum number
// of bytes (characters in wide mode). A character that doesn't fit completely
// isn't written
static void _format_wstring(fmt_t* _Nonnull _Restrict self, va_list* _Nonnull _Restrict ap)
{
    static const wchar_t gNullStr[] = {'(', 'n', 'u', 'l', 'l', ')', 0};
    const fmt_cspec_t* spec = &self->spec;
    const wchar_t* wcs = fmt_arg(ap, const wchar_t*);
    size_t nbytes, nchars;

    // A NULL string is undefined behavior. Print something useful instead
    if (wcs == NULL) {
        wcs = gNullStr;
    }

    const size_t maxlen = (FMT_IS_HASPREC(spec->flags) && spec->prec >= 0) ? (size_t)spec->prec : (size_t)-1;
    if (!_wcs_prefix(self, wcs, maxlen, &nbytes, &nchars)) {
        _set_encoding_error(self);
        return;
    }
    _write_wcs(self, wcs, nbytes, nchars);
}

// Wide mode %s: returns the number of bytes of the UTF-8 string 'str' that
// form at most 'maxchars' characters. Reads no byte beyond those characters
static size_t _mbs_prefix(const char* _Nonnull str, size_t maxchars, size_t* _Nonnull pnchars)
{
    const unsigned char* p = (const unsigned char*)str;
    size_t n = 0, nchars = 0;

    while (nchars < maxchars && p[n] != '\0') {
        // The sequence length follows from the lead byte
        int k = (p[n] < 0xc0) ? 1 : ((p[n] < 0xe0) ? 2 : ((p[n] < 0xf0) ? 3 : 4));

        n++;
        while (--k > 0 && p[n] != '\0' && __utf8_iscont(p[n])) {
            n++;
        }
        nchars++;
    }

    *pnchars = nchars;
    return n;
}
#endif /* ___STDC_HOSTED__ == 1 */

static void _format_char(fmt_t* _Nonnull _Restrict self, va_list* _Nonnull _Restrict ap)
{
    const fmt_cspec_t* spec = &self->spec;
    const char ch = (unsigned char) fmt_arg(ap, int);
    const int nspaces = (spec->min_field_width > 1) ? spec->min_field_width - 1 : 0;

    // Right-justified by default. Left-justified with the '-' flag
    if (nspaces > 0 && !FMT_IS_LEFTJUST(spec->flags)) {
        __fmt_write_char_rep(self, ' ', nspaces);
    }

    __fmt_write_char(self, ch);

    if (nspaces > 0 && FMT_IS_LEFTJUST(spec->flags)) {
        __fmt_write_char_rep(self, ' ', nspaces);
    }
}

static void _format_string(fmt_t* _Nonnull _Restrict self, va_list* _Nonnull _Restrict ap)
{
    const fmt_cspec_t* spec = &self->spec;
    const char* str = fmt_arg(ap, const char*);

    // A NULL string is undefined behavior. Print something useful instead of
    // crashing. With a precision the array doesn't have to be NUL terminated
    // (C99 7.19.6.1): look at most at 'prec' characters.
    if (str == NULL) {
        str = "(null)";
    }
    size_t len, nchars;

#if ___STDC_HOSTED__ == 1
    if (FMT_IS_WIDE(self)) {
        // The precision and the field width count characters
        len = _mbs_prefix(str, (FMT_IS_HASPREC(spec->flags) && spec->prec >= 0) ? (size_t)spec->prec : (size_t)-1, &nchars);
    }
    else
#endif
    {
        len = (FMT_IS_HASPREC(spec->flags) && spec->prec >= 0) ? strnlen_s(str, spec->prec) : strlen(str);
        nchars = len;
    }
    const size_t nspaces = (spec->min_field_width > 0 && (size_t)spec->min_field_width > nchars) ? spec->min_field_width - nchars : 0;

    // Right-justified by default. Left-justified with the '-' flag
    if (nspaces > 0 && !FMT_IS_LEFTJUST(spec->flags)) {
        __fmt_write_char_rep(self, ' ', nspaces);
    }

    __fmt_write_string(self, str, len);

    if (nspaces > 0 && FMT_IS_LEFTJUST(spec->flags)) {
        __fmt_write_char_rep(self, ' ', nspaces);
    }
}

static void _format_int(fmt_t* _Nonnull _Restrict self, va_list* _Nonnull _Restrict ap)
{
    union s32_64 val;
    char * p;

    switch (self->spec.lm) {
        case FMT_LM_hh:     val.l32 = (int32_t)(signed char)fmt_arg(ap, int); break;
        case FMT_LM_h:      val.l32 = (int32_t)(short)fmt_arg(ap, int); break;
        case FMT_LM_none:   val.l32 = (int32_t)fmt_arg(ap, int); break;
#if ULONG_WIDTH == 64
        case FMT_LM_l:      val.l64 = (int64_t)fmt_arg(ap, long long); break;
#else
        case FMT_LM_l:      val.l32 = (int32_t)fmt_arg(ap, long); break;
#endif
        case FMT_LM_ll:     val.l64 = (int64_t)fmt_arg(ap, long long); break;
        case FMT_LM_L:      val.l32 = 0; break;
    }

    if (self->spec.lm == FMT_LM_ll
#if LONG_WIDTH == 64
        || self->spec.lm == FMT_LM_l
#endif
    ) {
        p = __i64toa(val.l64, ia_sign_plus_minus, &self->i64a);
    }
    else {
        p = __i32toa(val.l32, ia_sign_plus_minus, (i32a_t*)&self->i64a);
    }

    _format_int_field(self, p, self->i64a.length);
}

static void _format_uint(fmt_t* _Nonnull _Restrict self, int base, bool isUppercase, va_list* _Nonnull _Restrict ap)
{
    union u32_64 val;
    char * p;

    switch (self->spec.lm) {
        case FMT_LM_hh:     val.u32 = (uint32_t)(unsigned char)fmt_arg(ap, unsigned int); break;
        case FMT_LM_h:      val.u32 = (uint32_t)(unsigned short)fmt_arg(ap, unsigned int); break;
        case FMT_LM_none:   val.u32 = (uint32_t)fmt_arg(ap, unsigned int); break;
#if ULONG_WIDTH == 64
        case FMT_LM_l:      val.u64 = (uint64_t)fmt_arg(ap, unsigned long long); break;
#else
        case FMT_LM_l:      val.u32 = (uint32_t)fmt_arg(ap, unsigned long); break;
#endif
        case FMT_LM_ll:     val.u64 = (uint64_t)fmt_arg(ap, unsigned long long); break;
        case FMT_LM_L:      val.u32 = 0; break;
    }

    if (self->spec.lm == FMT_LM_ll
#if LONG_WIDTH == 64
        || self->spec.lm == FMT_LM_l
#endif
    ) {
        p = __u64toa(val.u64, base, isUppercase, &self->i64a);
    }
    else {
        p = __u32toa(val.u32, base, isUppercase, (i32a_t*)&self->i64a);
    }

    _format_uint_field(self, base, isUppercase, false, p, self->i64a.length);
}

static void _format_ptr(fmt_t* _Nonnull _Restrict self, va_list* _Nonnull _Restrict ap)
{
    char* p;
    
    self->spec.flags |= (__FMT_ALTFORM | __FMT_PADZEROS | __FMT_HASPREC);

#if __INTPTR_WIDTH == 64
    p = __u64toa((uint64_t)fmt_arg(ap, void*), 16, false, &self->i64a);
    self->spec.prec = 16;
#else
    p = __u32toa((uint32_t)fmt_arg(ap, void*), 16, false, (i32a_t*)&self->i64a);
    self->spec.prec = 8;
#endif

    _format_uint_field(self, 16, false, true, p, self->i64a.length);
}

static void _format_out_nchars(fmt_t* _Nonnull _Restrict self, va_list* _Nonnull _Restrict ap)
{
    char* p = fmt_arg(ap, char*);
    const size_t n = self->chars_written;

    switch (self->spec.lm) {
        case FMT_LM_hh:     *(signed char*)p = __min(n, SCHAR_MAX);   break;
        case FMT_LM_h:      *(short*)p = __min(n, SHRT_MAX);          break;
        case FMT_LM_none:   *(int*)p = __min(n, INT_MAX);             break;
        case FMT_LM_l:      *(long*)p = __min(n, LONG_MAX);           break;
        case FMT_LM_ll:     *(long long*)p = __min(n, LLONG_MAX);     break;
        case FMT_LM_L:      /* ignore */ break;
    }
}

static const char* _Nonnull _format_arg(fmt_t* _Nonnull _Restrict self, const char* _Nonnull _Restrict format, va_list* _Nonnull _Restrict ap)
{
    // An incomplete conversion specification at the end of the format string
    // (e.g. "abc%" or "%5"). Don't step over the terminating NUL
    if (*format == '\0') {
        return format;
    }

    switch (*format++) {
        case '%':   __fmt_write_char(self, '%'); break;
#if ___STDC_HOSTED__ == 1
        case 'c':
            if (self->spec.lm == FMT_LM_l) {
                _format_wchar(self, ap);
            }
            else {
                _format_char(self, ap);
            }
            break;

        case 's':
            if (self->spec.lm == FMT_LM_l) {
                _format_wstring(self, ap);
            }
            else {
                _format_string(self, ap);
            }
            break;
#else
        case 'c':   _format_char(self, ap); break;
        case 's':   _format_string(self, ap); break;
#endif
        case 'd':   // fall through
        case 'i':   _format_int(self, ap); break;
        case 'o':   _format_uint(self, 8, false, ap); break;
        case 'b':   _format_uint(self, 2, false, ap); break;
        case 'B':   _format_uint(self, 2, true, ap); break;
        case 'x':   _format_uint(self, 16, false, ap); break;
        case 'X':   _format_uint(self, 16, true, ap); break;
        case 'u':   _format_uint(self, 10, false, ap); break;
        case 'n':   _format_out_nchars(self, ap); break;
        case 'p':   _format_ptr(self, ap); break;
        
        default:
            if (self->format_cb) {
                format = self->format_cb(self, --format, ap);
            }
            break;
    }

    return format;
}


void __fmt_init_i(fmt_t* _Nonnull _Restrict self, void* _Nullable _Restrict s, fmt_putc_t _Nonnull putc_f, fmt_write_t _Nonnull write_f, bool doContCountingOnError)
{
    __fmt_common_init(self, s, putc_f, write_f, doContCountingOnError);
    self->format_cb = NULL;
}

void __fmt_deinit(fmt_t* _Nullable self)
{
    if (self) {
        self->stream = NULL;
        self->putc_cb = NULL;
        self->write_cb = NULL;
        self->format_cb = NULL;
    }
}

int __fmt_print(fmt_t* _Nonnull _Restrict self, const char* _Nonnull _Restrict format, va_list ap)
{
    const char* pformat = format;

    self->chars_written = 0;
    self->flags &= ~__FMT_HASERR;

    // Formatting continues after a write error in "continue counting" mode so
    // that snprintf() learns the length of the complete output.
    while (!FMT_HAS_ERROR(self->flags) || FMT_CONT_COUNTING_ON_ERROR(self->flags)) {
        // Find the end of the literal text
        char ch;
        while ((ch = *format) != '\0' && ch != '%') {
            format++;
        }

        switch (ch) {
            case '\0':
                if (format != pformat) {
                    __fmt_write_string(self, pformat, format - pformat);
                }
                goto done;

            case '%':
                if (format != pformat) {
                    __fmt_write_string(self, pformat, format - pformat);
                }

                format = _format_arg(self, _parse_conv_spec(self, ++format, &ap), &ap);
                pformat = format;
                break;
        }
    }

done:
    // C99 7.19.6.1: a negative value on an output or encoding error. A write
    // error in "continue counting" mode is a truncation (snprintf) and not an
    // error.
    if ((self->flags & __FMT_ENCERR) != 0) {
        return -1;
    }
    if (FMT_HAS_ERROR(self->flags) && !FMT_CONT_COUNTING_ON_ERROR(self->flags)) {
        return -1;
    }
    if (self->chars_written > INT_MAX) {
        // The result doesn't fit in an int. Note that this file is also part of
        // libsc (kernel) which has no errno. So errno isn't set here.
        return -1;
    }
    return (int)self->chars_written;
}
