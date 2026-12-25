// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <flowterm.h>
#include <stdio.h>
#include <ext/nanotime.h>
#include <serena/clock.h>

#define TEXT_PAGES      10
#define SCROLL_LINES    300
#define SCROLL_DOWNS    50
#define CPU_LOOPS       100000l

static nanotime_t       g_start_time;
static volatile long    g_result;


static void start_timer(void)
{
    // Wait until the terminal has processed all output
    (void)ft_status();
    clock_time(CLOCK_MONOTONIC, &g_start_time);
}

static long stop_timer(void)
{
    nanotime_t now, elapsed;

    (void)ft_status();
    clock_time(CLOCK_MONOTONIC, &now);
    nanotime_sub(&elapsed, &now, &g_start_time);

    return (long)nanotime_ms(&elapsed);
}

// Fills the screen with text except for the last line. Nothing scrolls.
static long time_text(const char* style, int columns, int rows)
{
    const int nchars = columns * (rows - 1);

    ft_cls();
    ft_puts(style);
    start_timer();
    for (int p = 0; p < TEXT_PAGES; p++) {
        ft_puts("\033[H");
        for (int i = 0; i < nchars; i++) {
            ft_putc('!' + (i + p) % 94);
        }
    }

    const long t = stop_timer();
    ft_puts("\033[0m");
    return t;
}

// Prints short lines. The console is able to combine scrolls.
static long time_lines(void)
{
    ft_cls();
    start_timer();
    for (int i = 0; i < SCROLL_LINES; i++) {
        printf("This is line number %d\n", i);
    }
    return stop_timer();
}

// Scrolls the whole screen by a single line at a time
static long time_scroll_down(void)
{
    ft_puts("\033[H");
    start_timer();
    for (int i = 0; i < SCROLL_DOWNS; i++) {
        ft_puts("\033M");
    }
    return stop_timer();
}

// Doesn't draw anything
static long time_cpu(void)
{
    unsigned long v = 1;

    start_timer();
    for (long i = 0; i < CPU_LOOPS; i++) {
        v = (v << 3) ^ (v >> 5) ^ (unsigned long)i;
    }
    g_result = (long)v;
    return stop_timer();
}

// Requires TERM=vt100. Measures how fast the console draws. Lower numbers are better.
// Compare numbers only if they come from the same machine, screen size and build
// configuration. Don't press a key while the test is running.
void speed_test(int argc, char *argv[])
{
    int columns, rows;

    ft_screensize(&columns, &rows);

    const long t_plain = time_text("", columns, rows);
    const long t_styled = time_text("\033[1;4m", columns, rows);
    const long t_color = time_text("\033[37;44m", columns, rows);
    const long t_lines = time_lines();
    const long t_scroll = time_scroll_down();
    const long t_cpu = time_cpu();

    ft_cls();
    printf("Screen: %d x %d\n\n", columns, rows);
    printf("Plain text, %d pages:       %6ld ms\n", TEXT_PAGES, t_plain);
    printf("Bold, underlined, %d pages: %6ld ms\n", TEXT_PAGES, t_styled);
    printf("White on blue, %d pages:    %6ld ms\n", TEXT_PAGES, t_color);
    printf("Short lines, %d:           %6ld ms\n", SCROLL_LINES, t_lines);
    printf("Scroll by one line, %d:     %6ld ms\n", SCROLL_DOWNS, t_scroll);
    printf("CPU loop, no drawing:       %6ld ms\n", t_cpu);
}
