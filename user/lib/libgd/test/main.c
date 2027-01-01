// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <stdlib.h>
#include <stdio.h>
#include <string.h>


extern void gd_blit_big_test(int argc, char *argv[]);
extern void gd_blit_exit_test(int argc, char *argv[]);
extern void gd_blit_invalid_test(int argc, char *argv[]);
extern void gd_blit_planes_test(int argc, char *argv[]);
extern void gd_blit_screen_test(int argc, char *argv[]);
extern void gd_blit_test(int argc, char *argv[]);
extern void gd_clut_fade_test(int argc, char *argv[]);
extern void gd_clut_speed_test(int argc, char *argv[]);
extern void gd_clut_test(int argc, char *argv[]);
extern void gd_cmdbuf_format_test(int argc, char *argv[]);
extern void gd_cmdbuf_overflow_test(int argc, char *argv[]);
extern void gd_cmdpool_hang_test(int argc, char *argv[]);
extern void gd_cmdpool_test(int argc, char *argv[]);
extern void gd_cmdpool_wait_test(int argc, char *argv[]);
extern void gd_collision_test(int argc, char *argv[]);
extern void gd_enum_modes_test(int argc, char *argv[]);
extern void gd_exit_test(int argc, char *argv[]);
extern void gd_gfx_queue_test(int argc, char *argv[]);
extern void gd_image_id_test(int argc, char *argv[]);
extern void gd_line_test(int argc, char *argv[]);
extern void gd_line_big_test(int argc, char *argv[]);
extern void gd_line_invalid_test(int argc, char *argv[]);
extern void gd_line_rect_test(int argc, char *argv[]);
extern void gd_line_screen_test(int argc, char *argv[]);
extern void gd_modes_test(int argc, char *argv[]);
extern void gd_sprite_image_test(int argc, char *argv[]);
extern void gd_sprite_test(int argc, char *argv[]);
extern void gd_sprite_wide_test(int argc, char *argv[]);
extern void gd_swap_test(int argc, char *argv[]);
extern void gd_swap_anim_test(int argc, char *argv[]);
extern void gd_vbl_queue_test(int argc, char *argv[]);
extern void gd_vbl_sprite_test(int argc, char *argv[]);
extern void gd_write_pixels_test(int argc, char *argv[]);


typedef void (*test_func_t)(int argc, char *argv[]);

typedef struct test {
    const char* name;
    test_func_t func;
    int         is_manual;  // Needs the help of the user or doesn't return. Not part of 'all'
} test_t;


static const test_t gTests[] = {
    {"blit", gd_blit_test},
    {"blit_big", gd_blit_big_test},
    {"blit_exit", gd_blit_exit_test, 1},
    {"blit_invalid", gd_blit_invalid_test},
    {"blit_planes", gd_blit_planes_test},
    {"blit_screen", gd_blit_screen_test, 1},
    {"clut", gd_clut_test},
    {"clut_fade", gd_clut_fade_test, 1},
    {"clut_speed", gd_clut_speed_test, 1},
    {"cmdbuf_format", gd_cmdbuf_format_test},
    {"cmdbuf_overflow", gd_cmdbuf_overflow_test},
    {"cmdpool", gd_cmdpool_test},
    {"cmdpool_hang", gd_cmdpool_hang_test, 1},
    {"cmdpool_wait", gd_cmdpool_wait_test},
    {"collision", gd_collision_test, 1},
    {"enum_modes", gd_enum_modes_test},
    {"exit", gd_exit_test, 1},
    {"gfx_queue", gd_gfx_queue_test},
    {"image_id", gd_image_id_test},
    {"line", gd_line_test},
    {"line_big", gd_line_big_test},
    {"line_invalid", gd_line_invalid_test},
    {"line_rect", gd_line_rect_test},
    {"line_screen", gd_line_screen_test, 1},
    {"modes", gd_modes_test, 1},
    {"sprite", gd_sprite_test},
    {"sprite_image", gd_sprite_image_test},
    {"sprite_wide", gd_sprite_wide_test, 1},
    {"swap", gd_swap_test, 1},
    {"swap_anim", gd_swap_anim_test, 1},
    {"vbl_queue", gd_vbl_queue_test},
    {"vbl_sprite", gd_vbl_sprite_test},
    {"write_pixels", gd_write_pixels_test},

    {"", NULL}
};


int main(int argc, char *argv[])
{
    if (argc < 2) {
        puts("Need a test name, 'all' or 'list'");
        exit(1);
    }

    const char* name = argv[1];
    const test_t* test = gTests;


    if (!strcmp(name, "list")) {
        while(test->func) {
            puts(test->name);
            test++;
        }

        exit(0);
    }

    if (!strcmp(name, "all")) {
        while(test->func) {
            if (!test->is_manual) {
                printf("Running Test: %s\n", test->name);
                test->func(argc, argv);
            }
            test++;
        }

        puts("ok");
        exit(0);
    }


    while (test->func) {
        if (!strcmp(test->name, name)) {
            printf("Running Test: %s\n", name);
            test->func(argc, argv);
            puts("ok");
            exit(0);
        }
        test++;
    }

    printf("Unknown test '%s'\n", name);
    exit(1);
}
