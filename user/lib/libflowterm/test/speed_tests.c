// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <flowterm.h>
#include <stdio.h>
#include <stdlib.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/fd.h>

#define TEXT_PAGES      10
#define SCROLL_LINES    300
#define SCROLL_DOWNS    50
#define CPU_LOOPS       100000l

static nanotime_t       g_start_time;
static volatile long    g_result;
static char*            g_text;     // Text that fills the screen except for the last line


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

// Writes directly to the terminal
static void write_all(const char* buf, size_t nbytes)
{
    while (nbytes > 0) {
        const ssize_t nwritten = fd_write(FD_STDOUT, buf, nbytes);

        if (nwritten <= 0) {
            break;
        }
        buf += nwritten;
        nbytes -= nwritten;
    }
}

// Fills the screen with text except for the last line. Nothing scrolls. The text is
// already in memory. Thus most of the time is spent in the console.
static long time_text(const char* style, int nchars)
{
    ft_cls();
    ft_puts(style);
    start_timer();
    for (int p = 0; p < TEXT_PAGES; p++) {
        write_all("\033[H", 3);
        write_all(&g_text[p], nchars);
    }

    const long t = stop_timer();
    ft_puts("\033[0m");
    return t;
}

// Draws the same as the plain text test, but prints every character separately. The
// difference between the two is the time that the application needs for its output.
static long time_putc(int nchars)
{
    ft_cls();
    start_timer();
    for (int p = 0; p < TEXT_PAGES; p++) {
        ft_puts("\033[H");
        for (int i = 0; i < nchars; i++) {
            ft_putc(g_text[p + i]);
        }
    }
    return stop_timer();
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

// Scrolls the whole screen by a single line at a time. Every line contains text in the
// given style, because the console may be able to scroll blank lines faster.
static long time_scroll_down(const char* style, int nchars)
{
    ft_cls();
    ft_puts(style);
    ft_puts("\033[H");
    fflush(stdout);
    write_all(g_text, nchars);
    ft_puts("\033[H");
    start_timer();
    for (int i = 0; i < SCROLL_DOWNS; i++) {
        ft_puts("\033MNew line\r");
    }

    const long t = stop_timer();
    ft_puts("\033[0m");
    return t;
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

    // Every page starts with a different character
    const int nchars = columns * (rows - 1);
    g_text = malloc(nchars + TEXT_PAGES);
    if (g_text == NULL) {
        puts("Out of memory");
        return;
    }
    for (int i = 0; i < nchars + TEXT_PAGES; i++) {
        g_text[i] = '!' + i % 94;
    }

    const long t_plain = time_text("", nchars);
    const long t_putc = time_putc(nchars);
    const long t_styled = time_text("\033[1;4m", nchars);
    const long t_color = time_text("\033[37;44m", nchars);
    const long t_lines = time_lines();
    const long t_scroll = time_scroll_down("", nchars);
    const long t_scroll_color = time_scroll_down("\033[37;44m", nchars);
    const long t_cpu = time_cpu();

    ft_cls();
    printf("Screen: %d x %d\n\n", columns, rows);
    printf("Plain text, %d pages:       %6ld ms\n", TEXT_PAGES, t_plain);
    printf("Same with ft_putc(), %d:   %6ld ms\n", TEXT_PAGES, t_putc);
    printf("Bold, underlined, %d pages: %6ld ms\n", TEXT_PAGES, t_styled);
    printf("White on blue, %d pages:    %6ld ms\n", TEXT_PAGES, t_color);
    printf("Short lines, %d:           %6ld ms\n", SCROLL_LINES, t_lines);
    printf("Scroll by one line, %d:     %6ld ms\n", SCROLL_DOWNS, t_scroll);
    printf("Same, white on blue, %d:    %6ld ms\n", SCROLL_DOWNS, t_scroll_color);
    printf("CPU loop, no drawing:       %6ld ms\n", t_cpu);

    free(g_text);
    g_text = NULL;
}
