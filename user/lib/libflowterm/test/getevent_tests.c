// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <flowterm.h>
#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/tty.h>
#include "asserts.h"


static void getevent_loop(unsigned int flags)
{
    bool done = false;

    printf("Exit with 'q'\n\n");

    while (!done) {
        ft_event_t evt;

        if (ft_getevent(FT_ANY, flags, &evt) < 0) {
            if ((flags & FT_NONBLOCKING) == FT_NONBLOCKING) {
                continue;
            }
            else {
                printf("EOF with errno: %d\n", errno);
                break;
            }
        }


        switch (evt.type) {
            case FT_EVT_EOF:
                puts("EOF");
                break;

            case FT_EVT_CHAR: {
                if (evt.data.character.unicode == 'q') {
                    done = true;
                    break;
                }

                const unsigned int uch = evt.data.character.unicode;
                const bool isText = (uch < 0x80) ? isprint(uch) != 0 : (uch >= 0xa0 && (uch < FT_CHAR_FUNCTION_FIRST || uch > FT_CHAR_FUNCTION_LAST));
                printf("CHAR: '%lc' - 0x%x\n", (wint_t)((isText) ? uch : '!'), uch);
                break;
            }

            case FT_EVT_MOUSE_UP:
                printf("MOUSE UP: (%d, %d), b:%d, m:0x%x\n", evt.data.mouse.x, evt.data.mouse.y, evt.data.mouse.button_number, evt.data.mouse.modifiers);
                break;

            case FT_EVT_MOUSE_DOWN:
                printf("MOUSE DOWN: (%d, %d), b:%d, m:0x%x\n", evt.data.mouse.x, evt.data.mouse.y, evt.data.mouse.button_number, evt.data.mouse.modifiers);
                break;

            case FT_EVT_MOUSE_DRAG:
                printf("MOUSE DRAG: (%d, %d), b:%d, m:0x%x\n", evt.data.mouse.x, evt.data.mouse.y, evt.data.mouse.button_number, evt.data.mouse.modifiers);
                break;

            case FT_EVT_MOUSE_MOVE:
                printf("MOUSE MOVE: (%d, %d), b:%d, m:0x%x\n", evt.data.mouse.x, evt.data.mouse.y, evt.data.mouse.button_number, evt.data.mouse.modifiers);
                break;

            default:
                printf("UNKNOWN TYPE: %d\n", evt.type);
                break;
        }
    }
}


void getevent_test(int argc, char *argv[])
{
    getevent_loop(0);
}

// Requires TERM=vt100 or TERM=vt52. Expected: the digits, '.' and Enter on the keypad
// generate the characters 0xf754 - 0xf761. The same keys on the main keyboard
// generate ordinary characters.
void keypad_test(int argc, char *argv[])
{
    ft_keypadmode(FT_KEYPAD_APP_MODE);
    getevent_loop(0);
    ft_keypadmode(FT_KEYPAD_NUMERIC);
}

static void print_raw_keys(void)
{
    char buf[32];

    for (;;) {
        const ssize_t r = fd_read(FD_STDIN, buf, sizeof(buf));

        if (r <= 0 || buf[0] == 'q') {
            break;
        }

        for (ssize_t i = 0; i < r; i++) {
            if (buf[i] == '\033') {
                printf("ESC ");
            }
            else if (isprint((unsigned char)buf[i])) {
                printf("%c ", buf[i]);
            }
            else {
                printf("0x%x ", (unsigned char)buf[i]);
            }
        }
        putchar('\n');
        fflush(stdout);
    }
}

// Requires TERM=vt100. Shows the characters that the terminal sends for a key. Expected:
// - 'ESC O P' - 'ESC O S' for F1 - F4
// - 'ESC [ A' - 'ESC [ D' for the cursor keys in the first part
// - 'ESC O A' - 'ESC O D' for the cursor keys in the second part
// - a key that is held down is shown just once in the third part
void rawkeys_test(int argc, char *argv[])
{
    puts("Normal cursor keys. Continue with 'q'");
    print_raw_keys();

    ft_puts("\033[?1h");
    puts("Application cursor keys. Continue with 'q'");
    print_raw_keys();
    ft_puts("\033[?1l");

    ft_puts("\033[?8l");
    puts("No auto-repeat. Exit with 'q'");
    print_raw_keys();
    ft_puts("\033[?8h");
}

void getevent_nb_test(int argc, char *argv[])
{
    getevent_loop(FT_NONBLOCKING);
}


////////////////////////////////////////////////////////////////////////////////
// utf8_test

static void put_input(int ctl, const char* _Nonnull str)
{
    const ssize_t len = strlen(str);

    assert_ssize_eq(len, fd_write(ctl, str, len));
}

static void expect_char(unsigned int unicode)
{
    ft_event_t evt;

    assert_int_eq(0, ft_getevent(FT_ANY, FT_NONBLOCKING, &evt));
    assert_int_eq(FT_EVT_CHAR, evt.type);
    assert_int_eq(unicode, evt.data.character.unicode);
}

static void expect_nothing(void)
{
    ft_event_t evt;

    errno = 0;
    assert_int_eq(-1, ft_getevent(FT_ANY, FT_NONBLOCKING, &evt));
    assert_int_eq(EAGAIN, errno);
}

// Self-checking. Plays the role of the terminal controller and sends UTF-8 input
void utf8_test(int argc, char *argv[])
{
    char path[16];

    const int ctl = tty_create(path, sizeof(path), TTY_DFLT_PERMS);
    assert_int_ge(0, ctl);
    FILE* in = fopen(path, "r");
    assert_not_null(in);
    FILE* out = fopen(path, "w");
    assert_not_null(out);

    assert_ok(setenv("TERM", "vt100", 1));
    assert_ok(ft_settermin(in));
    assert_ok(ft_settermout(out));


    // 1 - 4 byte characters
    put_input(ctl, "a\xc3\xa9\xe2\x82\xac\xf0\x9f\x98\x80z");
    expect_char('a');
    expect_char(0xe9);
    expect_char(0x20ac);
    expect_char(0x1f600);
    expect_char('z');
    expect_nothing();


    // A character that arrives in pieces
    put_input(ctl, "\xe2");
    expect_nothing();
    put_input(ctl, "\x82");
    assert_int_eq(0, ft_getchar(FT_NONBLOCKING));
    put_input(ctl, "\xac");
    assert_int_eq(0x20ac, ft_getchar(FT_NONBLOCKING));
    expect_nothing();


    // Invalid bytes
    put_input(ctl, "x\x80\xc0\xffy");
    expect_char('x');
    expect_char(0xfffd);
    expect_char(0xfffd);
    expect_char(0xfffd);
    expect_char('y');
    expect_nothing();


    // Something new breaks off an incomplete character
    put_input(ctl, "\xc3x");
    expect_char(0xfffd);
    expect_char('x');
    put_input(ctl, "\xe2\x82\xc3\xa9");
    expect_char(0xfffd);
    expect_char(0xe9);
    put_input(ctl, "\xc3\033[A");
    expect_char(0xfffd);
    expect_char(FT_CHAR_CURSOR_UP);
    expect_nothing();


    // Text can not pose as a function key
    put_input(ctl, "\xef\x9c\x80");
    expect_char(0xfffd);
    expect_nothing();


    // ESC in front of a character
    put_input(ctl, "\033\xc3\xa9");
    expect_char(0xe9);
    expect_nothing();


    // Discard forgets an incomplete character
    put_input(ctl, "\xc3");
    expect_nothing();
    ft_discard();
    put_input(ctl, "x");
    expect_char('x');
    expect_nothing();


    // Go back to our own terminal
    ft_reset();
    assert_ok(ft_settermin(stdin));
    assert_ok(ft_settermout(stdout));
    fclose(in);
    fclose(out);
    assert_ok(fd_close(ctl));
}
