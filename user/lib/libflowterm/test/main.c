// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <flowterm.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <ext/nanotime.h>
#include <serena/clock.h>



extern void bell_test(int argc, char *argv[]);
extern void caps_test(int argc, char *argv[]);
extern void contexts_test(int argc, char *argv[]);
extern void curpos_test(int argc, char *argv[]);
extern void speed_test(int argc, char *argv[]);
extern void screensize_test(int argc, char *argv[]);
extern void status_test(int argc, char *argv[]);

extern void getevent_test(int argc, char *argv[]);
extern void keypad_test(int argc, char *argv[]);
extern void rawkeys_test(int argc, char *argv[]);
extern void getevent_nb_test(int argc, char *argv[]);
extern void utf8_test(int argc, char *argv[]);

extern void style_test(int argc, char *argv[]);
extern void lines_test(int argc, char *argv[]);
extern void wrap_test(int argc, char *argv[]);
extern void vt100_test(int argc, char *argv[]);
extern void vt100_gfx_test(int argc, char *argv[]);
extern void vt100_modes_test(int argc, char *argv[]);
extern void vt100_scroll_test(int argc, char *argv[]);
extern void vt52_test(int argc, char *argv[]);
extern void vt52_gfx_test(int argc, char *argv[]);
extern void frame_test(int argc, char *argv[]);
extern void getchar_nb_test(int argc, char *argv[]);


typedef void (*test_func_t)(int argc, char *argv[]);

typedef struct test {
    const char* name;
    test_func_t func;
} test_t;


static const test_t gTests[] = {
    {"bell", bell_test},
    {"caps", caps_test},
    {"contexts", contexts_test},
    {"curpos", curpos_test},
    {"frame", frame_test},
    {"getevent", getevent_test},
    {"geteventnb", getevent_nb_test},
    {"keypad", keypad_test},
    {"getcharnb", getchar_nb_test},
    {"lines", lines_test},
    {"screensize", screensize_test},
    {"speed", speed_test},
    {"status", status_test},
    {"rawkeys", rawkeys_test},
    {"style", style_test},
    {"utf8", utf8_test},
    {"vt100", vt100_test},
    {"vt100gfx", vt100_gfx_test},
    {"vt100modes", vt100_modes_test},
    {"vt100scroll", vt100_scroll_test},
    {"vt52", vt52_test},
    {"vt52gfx", vt52_gfx_test},
    {"wrap", wrap_test},

    {"", NULL}
};


int main(int argc, char *argv[])
{
    if (argc < 2) {
        puts("Need a test name");
        exit(1);
    }

    const char* name = argv[1];
    const test_t* test = gTests;
    const test_t* testToRun = NULL;


    if (!strcmp(name, "list")) {
        while(test->func) {
            puts(test->name);
            test++;
        }

        exit(0);
    }


    while (test->func) {
        if (!strcmp(test->name, name)) {
            testToRun = test;
            break;
        }
        test++;
    }

    if (testToRun) {
        printf("Running Test: %s\n", name);

        ft_init(0);
        testToRun->func(argc, argv);
        ft_cleanup();

        puts("ok");
        exit(0);
    }
    else {
        printf("Unknown test '%s'\n", name);
        exit(1);
    }
}
