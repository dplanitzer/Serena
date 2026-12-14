//
//  fwprintf.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <limits.h>
#include <wchar.h>
#include <ext/__fmt.h>
#include <ext/__utf8.h>
#include <ext/math.h>


// The formatter writes UTF-8 bytes to the stream. The callbacks decode them to
// count the wide characters that were written (C99 7.24.2.1: the result is a
// number of wide characters) and to detect invalid UTF-8 from %s arguments.
typedef struct wfile_ctx {
    FILE* _Nonnull  s;
    size_t          nchars;
    __utf8_state_t  st;
    bool            hasEncodingError;
} wfile_ctx_t;

static void _count(wfile_ctx_t* _Nonnull ctx, char ch)
{
    uint32_t cp;
    const int r = __utf8_decode(&ctx->st, &ch, 1, &cp);

    if (r == __UTF8_INVALID) {
        ctx->hasEncodingError = true;
    }
    else if (r > 0) {
        ctx->nchars++;
    }
}

static ssize_t _w_putc(char ch, wfile_ctx_t* _Nonnull ctx)
{
    const ssize_t r = __fputc(ch, ctx->s);

    if (r == 1) {
        _count(ctx, ch);
    }
    return r;
}

static ssize_t _w_write(wfile_ctx_t* _Nonnull _Restrict ctx, const void * _Restrict buffer, ssize_t nbytes)
{
    const ssize_t r = __fwrite(ctx->s, buffer, nbytes);

    for (ssize_t i = 0; i < r; i++) {
        _count(ctx, ((const char*)buffer)[i]);
    }
    return r;
}


int fwprintf(FILE * _Nonnull _Restrict s, const wchar_t * _Nonnull _Restrict format, ...)
{
    va_list ap;
    
    va_start(ap, format);
    const int r = vfwprintf(s, format, ap);
    va_end(ap);

    return r;
}

int wprintf(const wchar_t * _Nonnull _Restrict format, ...)
{
    va_list ap;
    
    va_start(ap, format);
    const int r = vfwprintf(stdout, format, ap);
    va_end(ap);

    return r;
}

int vwprintf(const wchar_t * _Nonnull _Restrict format, va_list ap)
{
    return vfwprintf(stdout, format, ap);
}

// Returns the number of wide characters written or a negative value on an
// output or encoding error
int vfwprintf(FILE * _Nonnull _Restrict s, const wchar_t * _Nonnull _Restrict format, va_list ap)
{
    char fbuf[128];
    wfile_ctx_t ctx;
    fmt_t fmt;
    int r = -1;

    __flock(s);
    __fensure_writeable(s);
    __fensure_wide_oriented(s);
    __fensure_direction(s, __kStreamDirection_Out);

    char* mbfmt = __wfmt_to_mb(format, fbuf, sizeof(fbuf));
    if (mbfmt == NULL) {
        goto catch;
    }

    ctx.s = s;
    ctx.nchars = 0;
    ctx.hasEncodingError = false;
    __utf8_state_init(&ctx.st);

    __fmt_init_fp(&fmt, &ctx, (fmt_putc_t)_w_putc, (fmt_write_t)_w_write, false);
    fmt.flags |= __FMT_WIDE;
    const int res = __fmt_print(&fmt, mbfmt, ap);
    __fmt_deinit(&fmt);
    __wfmt_free(mbfmt, fbuf);

    if (res >= 0 && !ctx.hasEncodingError) {
        r = (int)__min(ctx.nchars, INT_MAX);
    }
    else {
        if (ctx.hasEncodingError) {
            errno = EILSEQ;
        }
        s->flags.hasError = 1;
    }

catch:
    __funlock(s);
    return r;
}
