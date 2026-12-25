// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <flowterm.h>
#include <ctype.h>
#include <errno.h>
#include <stdbool.h>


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

void getevent_nb_test(int argc, char *argv[])
{
    getevent_loop(FT_NONBLOCKING);
}
