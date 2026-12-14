//
//  swprintf.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <wchar.h>
#include <ext/__fmt.h>
#include <ext/__utf8.h>


// The formatter produces UTF-8 bytes. The callbacks decode them and store the
// wide characters. At most n - 1 wide characters are stored.
typedef struct swctx {
    wchar_t* _Nullable  buf;
    size_t              n;
    size_t              nchars;
    __utf8_state_t      st;
    bool                hasEncodingError;
} swctx_t;

static ssize_t _sw_putc(char ch, swctx_t* _Nonnull ctx)
{
    uint32_t cp;
    const int r = __utf8_decode(&ctx->st, &ch, 1, &cp);

    if (r == __UTF8_INVALID) {
        ctx->hasEncodingError = true;
    }
    else if (r > 0) {
        if (ctx->nchars + 1 < ctx->n) {
            ctx->buf[ctx->nchars] = (wchar_t)cp;
        }
        ctx->nchars++;
    }
    return 1;
}

static ssize_t _sw_write(swctx_t* _Nonnull _Restrict ctx, const void * _Restrict buffer, ssize_t nbytes)
{
    for (ssize_t i = 0; i < nbytes; i++) {
        (void) _sw_putc(((const char*)buffer)[i], ctx);
    }
    return nbytes;
}


int swprintf(wchar_t * _Nonnull _Restrict ws, size_t n, const wchar_t * _Nonnull _Restrict format, ...)
{
    va_list ap;
    
    va_start(ap, format);
    const int r = vswprintf(ws, n, format, ap);
    va_end(ap);

    return r;
}

// C99 7.24.2.7: returns the number of wide characters written without the
// terminating null wide character. Returns a negative value on an encoding
// error or if 'n' or more wide characters would have been written. The output
// is truncated and terminated in this case (if n > 0).
int vswprintf(wchar_t * _Nonnull _Restrict ws, size_t n, const wchar_t * _Nonnull _Restrict format, va_list ap)
{
    char fbuf[128];
    swctx_t ctx;
    fmt_t fmt;

    char* mbfmt = __wfmt_to_mb(format, fbuf, sizeof(fbuf));
    if (mbfmt == NULL) {
        return -1;
    }

    ctx.buf = ws;
    ctx.n = n;
    ctx.nchars = 0;
    ctx.hasEncodingError = false;
    __utf8_state_init(&ctx.st);

    __fmt_init_fp(&fmt, &ctx, (fmt_putc_t)_sw_putc, (fmt_write_t)_sw_write, false);
    fmt.flags |= __FMT_WIDE;
    const int res = __fmt_print(&fmt, mbfmt, ap);
    __fmt_deinit(&fmt);
    __wfmt_free(mbfmt, fbuf);

    if (n > 0) {
        ws[(ctx.nchars < n) ? ctx.nchars : n - 1] = 0;
    }

    if (ctx.hasEncodingError) {
        errno = EILSEQ;
        return -1;
    }
    if (res < 0 || ctx.nchars >= n) {
        return -1;
    }
    return (int)ctx.nchars;
}
