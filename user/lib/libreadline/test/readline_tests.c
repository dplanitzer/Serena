// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <flowterm.h>
#include <readline.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/nanotime.h>
#include <serena/fd.h>
#include <serena/tty.h>
#include "asserts.h"

#define EURO    "\xe2\x82\xac"
#define E_ACUTE "\xc3\xa9"
#define UP      "\033[A"
#define DOWN    "\033[B"
#define LEFT    "\033[D"
#define F1      "\033[11~"


// Sends the keys 'input' and checks that rl_readline() returns 'expected'
static void expect_line(rl_t _Nonnull rl, int ctl, const char* _Nonnull input, const char* _Nonnull expected)
{
    char buf[64];
    const ssize_t len = strlen(input);

    // The keys fit in the input buffer of the terminal and the output that they
    // generate fits in the output buffer
    assert_ssize_eq(len, fd_write(ctl, input, len));
    const char* line = rl_readline(rl);

    if (strcmp(expected, line)) {
        Assert(__func__, __LINE__, "expected '%s' but got '%s'", expected, line);
    }

    // Make room in the output buffer
    while (tty_read_output(ctl, &NANOTIME_ZERO, buf, sizeof(buf)) > 0) {
    }
}

// Self-checking. Plays the role of the terminal controller
void readline_test(int argc, char *argv[])
{
    char path[16];
    tty_bounds_t scr;
    rl_create_info_t info;

    const int ctl = tty_create(path, sizeof(path), TTY_DFLT_PERMS);
    assert_int_ge(0, ctl);
    scr.columns = 20;
    scr.rows = 5;
    assert_ok(tty_setbounds(ctl, &scr));

    FILE* in = fopen(path, "r");
    assert_not_null(in);
    FILE* out = fopen(path, "w");
    assert_not_null(out);

    assert_ok(setenv("TERM", "vt100", 1));
    assert_ok(ft_init(0));
    assert_ok(ft_settermin(in));
    assert_ok(ft_settermout(out));

    // The prompt is 3 columns wide which leaves 17 columns for the input
    memset(&info, 0, sizeof(info));
    info.tag = RL_CREATE_STRUCT_TAG;
    info.max_history_count = 8;
    info.width = RL_SCREEN_WIDTH;
    info.prompt = E_ACUTE "> ";
    rl_t rl = rl_create(&info);
    assert_not_null(rl);


    // Text
    expect_line(rl, ctl, "\n", "");
    expect_line(rl, ctl, "hello\n", "hello");
    expect_line(rl, ctl, "h" E_ACUTE "llo\n", "h" E_ACUTE "llo");

    // Function keys that the line reader doesn't handle are ignored
    expect_line(rl, ctl, "a" F1 "b\n", "ab");

    // Backspace and delete remove a whole character
    expect_line(rl, ctl, "a" EURO "\bc\n", "ac");
    expect_line(rl, ctl, EURO "x\001\004\n", "x");

    // Insert in front of a character
    expect_line(rl, ctl, EURO "x" LEFT LEFT E_ACUTE "\n", E_ACUTE EURO "x");

    // History
    expect_line(rl, ctl, UP "\n", E_ACUTE EURO "x");
    expect_line(rl, ctl, UP UP "\n", "x");
    expect_line(rl, ctl, E_ACUTE UP DOWN "\n", E_ACUTE);

    // Invalid input
    expect_line(rl, ctl, "a\xffz\n", "a\xef\xbf\xbdz");

    // The last column is overwritten if the line is full
    expect_line(rl, ctl, EURO EURO EURO EURO EURO EURO EURO EURO EURO EURO EURO EURO EURO EURO EURO EURO EURO "x\n",
        EURO EURO EURO EURO EURO EURO EURO EURO EURO EURO EURO EURO EURO EURO EURO EURO "x");

    // Ctrl-D ends the input if the line is empty. It does nothing at the end of the text
    expect_line(rl, ctl, "ab\004\n", "ab");
    assert_int_eq(RL_STATUS_OK, rl_status(rl));
    expect_line(rl, ctl, "\004", "");
    assert_int_eq(RL_STATUS_EOF, rl_status(rl));
    expect_line(rl, ctl, "a\b\004", "");
    assert_int_eq(RL_STATUS_EOF, rl_status(rl));
    expect_line(rl, ctl, UP "\n", "ab");
    assert_int_eq(RL_STATUS_OK, rl_status(rl));

    // Ctrl-D always ends the input
    info.flags = RL_FLAG_EOF_ALWAYS;
    rl_t rl2 = rl_create(&info);
    assert_not_null(rl2);
    expect_line(rl2, ctl, "ab\004", "");
    assert_int_eq(RL_STATUS_EOF, rl_status(rl2));
    expect_line(rl2, ctl, "cd\n", "cd");
    assert_int_eq(RL_STATUS_OK, rl_status(rl2));
    rl_destroy(rl2);

    // The terminal is hung up
    assert_ok(fd_close(ctl));
    (void)rl_readline(rl);
    assert_int_eq(RL_STATUS_HUNGUP, rl_status(rl));


    rl_destroy(rl);
    assert_ok(ft_settermin(stdin));
    assert_ok(ft_settermout(stdout));
    fclose(in);
    fclose(out);
}
