//
//  fwscanf.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <wchar.h>
#include <ext/__scn.h>
#include <ext/__utf8.h>


// The scanner reads the UTF-8 bytes of the stream. A wide character that was
// pushed back with ungetwc() is handed to the scanner as UTF-8 bytes first. The
// scanner pushes back at most one byte which is kept here.
typedef struct wsfile_ctx {
    FILE* _Nonnull  s;
    char            pend[__UTF8_MAX];   // bytes of the pushed back wide character
    int             npend;
    int             ipend;
    int             pushed;             // byte pushed back by the scanner; -1 if none
} wsfile_ctx_t;

static ssize_t _ws_getc(char* _Nonnull _Restrict pch, wsfile_ctx_t* _Nonnull _Restrict ctx)
{
    if (ctx->pushed >= 0) {
        *pch = (char)ctx->pushed;
        ctx->pushed = -1;
        return 1;
    }
    if (ctx->ipend < ctx->npend) {
        *pch = ctx->pend[ctx->ipend++];
        return 1;
    }
    return __fgetc(pch, ctx->s);
}

static int _ws_ungetc(int ch, wsfile_ctx_t* _Nonnull ctx)
{
    if (ch == EOF || ctx->pushed >= 0) {
        return EOF;
    }
    ctx->pushed = ch;
    return ch;
}


int fwscanf(FILE * _Nonnull _Restrict s, const wchar_t * _Nonnull _Restrict format, ...)
{
    va_list ap;
    
    va_start(ap, format);
    const int r = vfwscanf(s, format, ap);
    va_end(ap);

    return r;
}

int wscanf(const wchar_t * _Nonnull _Restrict format, ...)
{
    va_list ap;
    
    va_start(ap, format);
    const int r = vfwscanf(stdin, format, ap);
    va_end(ap);

    return r;
}

int vwscanf(const wchar_t * _Nonnull _Restrict format, va_list ap)
{
    return vfwscanf(stdin, format, ap);
}

// The field widths and %n count characters (C99 7.24.2.2)
int vfwscanf(FILE * _Nonnull _Restrict s, const wchar_t * _Nonnull _Restrict format, va_list ap)
{
    char fbuf[128];
    wsfile_ctx_t ctx;
    scn_t scn;
    int r = EOF;

    __flock(s);
    __fensure_no_eof(s);
    __fensure_readable(s);
    __fensure_wide_oriented(s);
    __fensure_direction(s, __kStreamDirection_In);

    char* mbfmt = __wfmt_to_mb(format, fbuf, sizeof(fbuf));
    if (mbfmt == NULL) {
        goto catch;
    }

    ctx.s = s;
    ctx.npend = 0;
    ctx.ipend = 0;
    ctx.pushed = -1;
    if (s->wugbCount > 0) {
        ctx.npend = __utf8_encode(s->wugb, ctx.pend);
        if (ctx.npend < 0) {
            ctx.npend = 0;
        }
        s->wugbCount = 0;
    }

    __scn_init_fp(&scn, &ctx, (scn_getc_t)_ws_getc, (scn_ungetc_t)_ws_ungetc);
    scn.isWide = true;
    const int res = __scn_scan(&scn, mbfmt, ap);
    __scn_deinit(&scn);
    __wfmt_free(mbfmt, fbuf);


    // Hand unread input back to the stream: an untouched pushed back wide
    // character or the byte that the scanner pushed back
    if (ctx.npend > 0 && ctx.ipend == 0 && ctx.pushed < 0) {
        s->wugbCount = 1;
    }
    else if (ctx.pushed >= 0) {
        (void) __ungetc(ctx.pushed, s);
    }

    r = res;
    if (scn_failed(&scn)) {
        s->flags.hasError = 1;
    }
    if (scn_eof(&scn)) {
        s->flags.hasEof = 1;
    }

catch:
    __funlock(s);
    return r;
}
