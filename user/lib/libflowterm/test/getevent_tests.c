// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <flowterm.h>
#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <serena/fd.h>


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

                const char ch = (isprint(evt.data.character.unicode)) ? evt.data.character.unicode : '!';
                printf("CHAR: '%c' - 0x%x\n", ch, evt.data.character.unicode);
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
