// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <clap.h>
#include <errno.h>
#include <limits.h>
#include <ext/stdlib.h>
#include <flowterm.h>
#include <ext/stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/math.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/evm.h>
#include <serena/fd.h>
#include <serena/proc_event.h>
#include "run_proc.h"
#include "table.h"
#include "utils.h"

#define COL_PID     0
#define COL_COMMAND 1
#define COL_TIME    2
#define COL_NVCPU   3
#define COL_MEM     4
#define COL_STATE   5
#define COL_UID     6
#define COL_PGRP    7
#define COL_PPID    8


// Big enough for any (unsigned) int value
#define NUM_BUFFER_SIZE 12

static char num_buf[NUM_BUFFER_SIZE];
static char mem_buf[FMT_MEM_SIZE_BUFFER_SIZE];
static char dur_buf[FMT_DURATION_BUFFER_SIZE];
static run_proc_t** g_rps;
static size_t       g_rps_capacity;
static int          g_sort_by = COL_PID;
static table_t*     g_table;
static int          g_monitor = -1;
static int          g_screen_width;
static int          g_screen_height;


static const table_column_t g_table_cols[] = {
    {
        .title = "PID",
        .width = 6,
        .align = TABLE_ALIGN_RIGHT
    },
    {
        .title = "COMMAND",
        .width = 12,
        .align = TABLE_ALIGN_LEFT
    },
    {
        .title = "TIME",
        .width = 8,
        .align = TABLE_ALIGN_RIGHT
    },
    {
        .title = "#VCPU",
        .width = 6,
        .align = TABLE_ALIGN_RIGHT
    },
    {
        .title = "MEM",
        .width = 8,
        .align = TABLE_ALIGN_RIGHT
    },
    {
        .title = "STATE",
        .width = 9,
        .align = TABLE_ALIGN_LEFT
    },
    {
        .title = "UID",
        .width = 7,
        .align = TABLE_ALIGN_RIGHT
    },
    {
        .title = "PGRP",
        .width = 4,
        .align = TABLE_ALIGN_RIGHT
    },
    {
        .title = "PPID",
        .width = 4,
        .align = TABLE_ALIGN_RIGHT
    }
};


CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("status")
);


// Compares two values without the overflow/truncation problems of a subtraction
#define CMP(a, b)   (((a) > (b)) - ((a) < (b)))

// Sorts in descending order
static int sort_rp(const void* p0, const void* p1)
{
    const run_proc_t* rp0 = *(run_proc_t* const *)p0;
    const run_proc_t* rp1 = *(run_proc_t* const *)p1;

    switch (g_sort_by) {
        case COL_PID:
            return CMP(rp1->pid, rp0->pid);

        case COL_COMMAND:
            return strcmp(rp1->name, rp0->name);

        case COL_TIME:
            return CMP(rp1->run_time.tv_sec, rp0->run_time.tv_sec);

        case COL_NVCPU:
            return CMP(rp1->vcpu_count, rp0->vcpu_count);

        case COL_MEM:
            return CMP(rp1->vm_size, rp0->vm_size);

        case COL_STATE:
            return CMP(rp1->state, rp0->state);

        case COL_UID:
            return CMP(rp1->uid, rp0->uid);

        case COL_PGRP:
            return CMP(rp1->pgrp, rp0->pgrp);

        case COL_PPID:
            return CMP(rp1->ppid, rp0->ppid);

        default:
            return 0;
    }
}

static const char* _Nonnull display_rp(void* ctx, int row, int col)
{
    run_proc_t* rp = g_rps[row];

    switch (col) {
        case COL_PID:
            return itoa(rp->pid, num_buf, 10);

        case COL_COMMAND:
            return rp->name;

        case COL_TIME:
            return fmt_duration(&rp->run_time, dur_buf);

        case COL_NVCPU:
            return itoa(rp->vcpu_count, num_buf, 10);

        case COL_MEM:
            return (rp->pid > 1) ? fmt_mem_size(rp->vm_size, mem_buf) : "-";

        case COL_STATE:
            return run_proc_state_name(rp->state);

        case COL_UID:
            return utoa(rp->uid, num_buf, 10);

        case COL_PGRP:
            return itoa(rp->pgrp, num_buf, 10);

        case COL_PPID:
            return itoa(rp->ppid, num_buf, 10);

        default:
            return "";
    }
}

static run_proc_t** get_rps_array_of_size(size_t targetSize)
{
    if (g_rps_capacity < targetSize) {
        const size_t new_rps_capacity = __max(targetSize, g_rps_capacity*2);
        run_proc_t** new_rps = realloc(g_rps, new_rps_capacity * sizeof(run_proc_t*));

        if (new_rps == NULL) {
            return NULL;
        }

        g_rps = new_rps;
        g_rps_capacity = new_rps_capacity;
    }

    return g_rps;
}

static void display_status(void)
{
    run_procs_sample();

    const size_t nprocs = run_procs_count();
    run_proc_t** rps = get_rps_array_of_size(nprocs);
    if (rps == NULL) {
        return;
    }


    run_procs_get_all(rps, nprocs);
    qsort(rps, nprocs, sizeof(run_proc_t*), sort_rp);


    table_set_row_count(g_table, nprocs);
    ft_cls();

    const run_procs_info_t* rp_info = run_procs_info();
    iprintf("CPU usage: %d%% user, %d%% sys, %d%% idle\n", rp_info->usr_cpu_usage, rp_info->sys_cpu_usage, rp_info->idle_cpu_usage);
    iprintf("Processes: %zu total, %zu running, %zu sleeping\n", rp_info->proc_count, rp_info->run_proc_count, rp_info->slp_proc_count);
    iprintf("VCPUs: %zu acquired, %zu pooled    CPUs: %zu\n", rp_info->vcpu_count, rp_info->vcpu_pool_size, rp_info->cpu_count);
    iprintf("RAM: %s total\n\n", fmt_mem_size(rp_info->phys_mem_size, mem_buf));
    
    table_draw(g_table);

    ft_flush();
}

// Adapts the output buffer and the table to the size of the screen. Does nothing if the
// size hasn't changed.
static void update_screen_size(void)
{
    int w, h;

    ft_screensize(&w, &h);
    if (w == g_screen_width && h == g_screen_height) {
        return;
    }
    g_screen_width = w;
    g_screen_height = h;

    setvbuf(stdout, NULL, _IOFBF, w*h);

    // 7: the lines above the first row of the table
    table_set_viewport(g_table, 0, w, __max(h - 7, 0));
}

// Returns NULL on success and an error message otherwise
static const char* _Nullable init(void)
{    
    if (ft_init(0) != 0) {
        return "unable to initialize the terminal";
    }

    ft_cursor(FT_OFF);
    ft_flush();


    if (run_procs_setup() != 0) {
        return "unable to get the CPU information";
    }

    g_table = table_create(g_table_cols, sizeof(g_table_cols) / sizeof(table_column_t));
    if (g_table == NULL) {
        return "out of memory";
    }

    table_set_cell_func(g_table, display_rp, NULL);
    table_set_fill_viewport(g_table, true);
    update_screen_size();

    return NULL;
}

static void cleanup(void)
{
    ft_cls();
    ft_cleanup();
}

static int add_source(int type, int id)
{
    evm_change_t chg;

    memset(&chg, 0, sizeof(chg));
    chg.op = EVM_OP_ADD;
    chg.type = type;
    chg.id = id;
    chg.events = (type == EVM_SRC_FD) ? FD_EVT_READABLE : 0;

    return (evm_cntl(g_monitor, &chg, 1) == 1) ? 0 : -1;
}

// Reads all pending input. Returns true if the user wants to quit
static bool should_quit(void)
{
    int ch;

    while ((ch = ft_getchar(FT_NONBLOCKING)) != 0) {
        // EOF: the input has reached its end or an error occurred
        if (ch == 'q' || ch == 'Q' || ch == 'x' || ch == 'X' || ch == EOF) {
            return true;
        }
    }

    return false;
}

static void main_loop(void)
{
    nanotime_t interval, now, deadline;
    evm_event_t evt;
    bool isDone = false;

    // Something like a file can't be monitored. We just look at the input whenever we
    // update the screen in this case
    (void)add_source(EVM_SRC_FD, FD_STDIN);

    nanotime_from_sec(&interval, 1);
    clock_time(CLOCK_MONOTONIC, &deadline);

    // Look at the input before we draw. If we were resumed in the background, then the
    // terminal suspends us again here and the output of the other programs stays intact
    while (!isDone && !should_quit()) {
        clock_time(CLOCK_MONOTONIC, &now);
        if (nanotime_ge(&now, &deadline)) {
            // Someone else may have turned them on while we were in the background. Lines
            // that are too long for the screen are cut off
            ft_cursor(FT_OFF);
            ft_autowrap(FT_OFF);
            display_status();
            nanotime_add(&deadline, &now, &interval);
        }

        if (evm_wait(g_monitor, &evt, 1, 0, NULL, TIMER_ABSTIME, &deadline) == 1 && evt.type == EVM_SRC_PROC) {
            switch (evt.id) {
                case PROC_EVT_INTERRUPT:
                    // Ctrl-C: quit the same way as 'q' does so that we clean up the screen
                    isDone = true;
                    break;

                case PROC_EVT_RESUME:
                case PROC_EVT_TTY_SIZE:
                    // We are back from the background or the size of the screen has changed.
                    // The latter may have happened while we were in the background. Update the
                    // screen right away
                    update_screen_size();
                    clock_time(CLOCK_MONOTONIC, &deadline);
                    break;

                default:
                    break;
            }
        }
    }
}

int main(int argc, char* argv[])
{
    clap_parse(0, params, argc, argv);

    // main_loop() picks the events up. There is no need to handle Ctrl-Z: the system
    // suspends us and the shell cleans up the terminal
    g_monitor = evm_create(0);
    if (g_monitor == -1
        || add_source(EVM_SRC_PROC, PROC_EVT_INTERRUPT) != 0
        || add_source(EVM_SRC_PROC, PROC_EVT_RESUME) != 0
        || add_source(EVM_SRC_PROC, PROC_EVT_TTY_SIZE) != 0) {
        fiprintf(stderr, "%s: %s\n", argv[0], strerror(errno));
        return EXIT_FAILURE;
    }

    const char* err = init();
    if (err == NULL) {
        main_loop();
    }
    cleanup();

    if (err) {
        fiprintf(stderr, "%s: %s\n", argv[0], err);
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
