// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <flowterm.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/limits.h>
#include <ext/nanotime.h>
#include <serena/fd.h>
#include <serena/tty.h>
#include "asserts.h"

// A terminal of which we play the controller
typedef struct test_term {
    int             ctl;
    FILE* _Nonnull  in;
    FILE* _Nonnull  out;
} test_term_t;


static void open_term(test_term_t* _Nonnull term, const char* _Nonnull type)
{
    char path[16];

    term->ctl = tty_create(path, sizeof(path), TTY_DFLT_PERMS);
    assert_int_ge(0, term->ctl);
    term->in = fopen(path, "r");
    assert_not_null(term->in);
    term->out = fopen(path, "w");
    assert_not_null(term->out);

    // The next context gets this type
    assert_ok(setenv("TERM", type, 1));
}

static void close_term(test_term_t* _Nonnull term)
{
    fclose(term->in);
    fclose(term->out);
    assert_ok(fd_close(term->ctl));
}

static void put_input(const test_term_t* _Nonnull term, const char* _Nonnull str)
{
    const ssize_t len = strlen(str);

    assert_ssize_eq(len, fd_write(term->ctl, str, len));
}

static void expect_output(const test_term_t* _Nonnull term, const char* _Nonnull expected)
{
    char buf[64];
    size_t len = 0;
    ssize_t r;

    fflush(term->out);
    while (len < sizeof(buf) && (r = tty_read_output(term->ctl, &NANOTIME_ZERO, &buf[len], sizeof(buf) - len)) > 0) {
        len += r;
    }

    assert_int_eq(strlen(expected), len);
    assert_int_eq(0, memcmp(expected, buf, len));
}

static void expect_char(ft_ctx_t _Nonnull ctx, unsigned int unicode)
{
    ft_event_t evt;

    assert_int_eq(0, ft_ctx_getevent(ctx, FT_ANY, FT_NONBLOCKING, &evt));
    assert_int_eq(FT_EVT_CHAR, evt.type);
    assert_int_eq(unicode, evt.data.character.unicode);
}

static void expect_nothing(ft_ctx_t _Nonnull ctx)
{
    ft_event_t evt;

    errno = 0;
    assert_int_eq(-1, ft_ctx_getevent(ctx, FT_ANY, FT_NONBLOCKING, &evt));
    assert_int_eq(EAGAIN, errno);
}

// Self-checking. Uses a number of contexts at the same time
void contexts_test(int argc, char *argv[])
{
    const char* term = getenv("TERM");
    char* saved_term = (term) ? strdup(term) : NULL;
    const int dflt_caps = ft_hascap(FT_CAP_COLOR);
    test_term_t ta, tb;
    ft_event_t evt;
    FILE_Memory mem;
    int x, y;

    // Creating a context doesn't write to the terminal
    open_term(&ta, "vt100");
    ft_ctx_t a = ft_ctx_create(ta.in, ta.out);
    assert_not_null(a);
    ft_ctx_t oa = ft_ctx_create(NULL, ta.out);
    assert_not_null(oa);
    open_term(&tb, "vt52");
    ft_ctx_t b = ft_ctx_create(tb.in, tb.out);
    assert_not_null(b);
    expect_output(&ta, "");
    expect_output(&tb, "");

    assert_true(ft_ctx_out(a) == ta.out);
    assert_true(ft_ctx_isterm(a) != 0);
    assert_int_eq(1, ft_ctx_hascap(a, FT_CAP_COLOR | FT_CAP_REPORT | FT_CAP_MOUSE | FT_CAP_KEYPAD));
    assert_int_eq(0, ft_ctx_hascap(b, FT_CAP_COLOR));
    assert_int_eq(1, ft_ctx_hascap(b, FT_CAP_KEYPAD));
    assert_int_eq(dflt_caps, ft_hascap(FT_CAP_COLOR));


    // Every context uses the control sequences of its own terminal
    ft_ctx_moveto(a, 3, 2);
    ft_ctx_moveto(b, 3, 2);
    ft_ctx_fgcolor(a, &ft_ansi_red);
    ft_ctx_fgcolor(b, &ft_ansi_red);
    expect_output(&ta, "\033[2;3f\033[31m");
    expect_output(&tb, "\033Y!\"");


    // Every context has its own input state and event queue
    put_input(&ta, "\033[1");
    expect_nothing(a);
    put_input(&tb, "\033A\xc3");
    expect_char(b, FT_CHAR_CURSOR_UP);
    expect_nothing(b);
    put_input(&ta, "1~");
    expect_char(a, FT_CHAR_FKEY_F1);
    put_input(&tb, "\xa9");
    expect_char(b, 0xe9);

    put_input(&ta, "x\033[4;7R");
    put_input(&tb, "y");
    assert_ok(ft_ctx_curpos(a, &x, &y));
    assert_int_eq(7, x);
    assert_int_eq(4, y);
    expect_output(&ta, "\033[6n");
    expect_char(b, 'y');
    expect_nothing(b);
    expect_char(a, 'x');
    expect_nothing(a);


    // A context without input is able to change colors but never asks the terminal
    assert_int_eq(1, ft_ctx_hascap(oa, FT_CAP_COLOR));
    assert_int_eq(0, ft_ctx_hascap(oa, FT_CAP_REPORT));
    assert_int_eq(0, ft_ctx_hascap(oa, FT_CAP_MOUSE));
    assert_int_eq(0, ft_ctx_hascap(oa, FT_CAP_KEYPAD));
    ft_ctx_fgcolor(oa, &ft_ansi_green);
    errno = 0;
    assert_int_eq(-1, ft_ctx_curpos(oa, &x, &y));
    assert_int_eq(ENOTSUP, errno);
    ft_ctx_mousecntl(oa, FT_ENABLED);
    put_input(&ta, "z");
    assert_int_eq(0, ft_ctx_getevent(oa, FT_ANY, 0, &evt));
    assert_int_eq(FT_EVT_EOF, evt.type);
    ft_ctx_discard(oa);
    expect_output(&ta, "\033[32m");
    expect_char(a, 'z');


    // The output isn't a terminal
    memset(&mem, 0, sizeof(mem));
    mem.maximumCapacity = SSIZE_MAX;
    mem.options = _IOM_FREE_ON_CLOSE;
    FILE* fp = fopen_memory(&mem, "w");
    assert_not_null(fp);
    assert_null(ft_ctx_create(fp, fp));     // Input without a descriptor
    ft_ctx_t m = ft_ctx_create(NULL, fp);
    assert_not_null(m);
    assert_int_eq(0, ft_ctx_isterm(m));
    ft_ctx_fgcolor(m, &ft_ansi_red);
    ft_ctx_moveto(m, 3, 2);
    ft_ctx_reset(m);
    assert_long_eq(0, ftell(fp));
    fputs("ab", ft_ctx_out(m));
    assert_long_eq(2, ftell(fp));
    ft_ctx_destroy(m);
    fclose(fp);


    // Destroying a context doesn't write to the terminal and restores the descriptor
    expect_nothing(a);
    assert_true((fd_flags(fileno(ta.in)) & O_NONBLOCK) != 0);
    ft_ctx_destroy(oa);
    ft_ctx_destroy(a);
    ft_ctx_destroy(NULL);
    assert_true((fd_flags(fileno(ta.in)) & O_NONBLOCK) == 0);
    expect_output(&ta, "");

    // The other context still works
    put_input(&tb, "q");
    expect_char(b, 'q');
    ft_ctx_destroy(b);
    expect_output(&tb, "");

    close_term(&ta);
    close_term(&tb);

    if (saved_term) {
        (void)setenv("TERM", saved_term, 1);
        free(saved_term);
    }
    else {
        (void)unsetenv("TERM");
    }
}
