//
//  swscanf.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <wchar.h>
#include <ext/__scn.h>
#include <ext/__utf8.h>


// The scanner reads the wide string as UTF-8 bytes. Each wide character is
// encoded when the scanner needs its first byte. The scanner pushes back at
// most one byte which is kept here.
typedef struct swsctx {
    const wchar_t* _Nonnull p;
    char                    pend[__UTF8_MAX];
    int                     npend;
    int                     ipend;
    int                     pushed;     // -1 if none
} swsctx_t;

static ssize_t _sws_getc(char* _Nonnull _Restrict pch, swsctx_t* _Nonnull _Restrict ctx)
{
    if (ctx->pushed >= 0) {
        *pch = (char)ctx->pushed;
        ctx->pushed = -1;
        return 1;
    }

    if (ctx->ipend == ctx->npend) {
        if (*ctx->p == 0) {
            return 0;
        }

        const int n = __utf8_encode((uint32_t)*ctx->p, ctx->pend);
        if (n < 0) {
            errno = EILSEQ;
            return -1;
        }
        ctx->p++;
        ctx->npend = n;
        ctx->ipend = 0;
    }

    *pch = ctx->pend[ctx->ipend++];
    return 1;
}

static int _sws_ungetc(int ch, swsctx_t* _Nonnull ctx)
{
    if (ch == EOF || ctx->pushed >= 0) {
        return EOF;
    }
    ctx->pushed = ch;
    return ch;
}


int swscanf(const wchar_t * _Nonnull _Restrict ws, const wchar_t * _Nonnull _Restrict format, ...)
{
    va_list ap;
    
    va_start(ap, format);
    const int r = vswscanf(ws, format, ap);
    va_end(ap);

    return r;
}

int vswscanf(const wchar_t * _Nonnull _Restrict ws, const wchar_t * _Nonnull _Restrict format, va_list ap)
{
    char fbuf[128];
    swsctx_t ctx;
    scn_t scn;

    char* mbfmt = __wfmt_to_mb(format, fbuf, sizeof(fbuf));
    if (mbfmt == NULL) {
        return EOF;
    }

    ctx.p = ws;
    ctx.npend = 0;
    ctx.ipend = 0;
    ctx.pushed = -1;

    __scn_init_fp(&scn, &ctx, (scn_getc_t)_sws_getc, (scn_ungetc_t)_sws_ungetc);
    scn.isWide = true;
    const int r = __scn_scan(&scn, mbfmt, ap);
    __scn_deinit(&scn);
    __wfmt_free(mbfmt, fbuf);

    return r;
}
