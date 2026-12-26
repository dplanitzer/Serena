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
#include <serena/signal.h>
#include <serena/vcpu.h>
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
        .width = 8,
        .align = TABLE_ALIGN_LEFT
    },
    {
        .title = "UID",
        .width = 8,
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

// Returns NULL on success and an error message otherwise
static const char* _Nullable init(void)
{    
    if (ft_init(0) != 0) {
        return "unable to initialize the terminal";
    }

    ft_cursor(FT_OFF);
    ft_flush();

    int w, h;
    ft_screensize(&w, &h);
    setvbuf(stdout, NULL, _IOFBF, w*h);
    

    if (run_procs_setup() != 0) {
        return "unable to get the CPU information";
    }

    g_table = table_create(g_table_cols, sizeof(g_table_cols) / sizeof(table_column_t));
    if (g_table == NULL) {
        return "out of memory";
    }

    table_set_cell_func(g_table, display_rp, NULL);
    table_set_viewport(g_table, 0, h - 7); 
    table_set_fill_viewport(g_table, true);
    
    return NULL;
}

static void cleanup(void)
{
    ft_cls();
    ft_cleanup();
}

static void main_loop(void)
{
    const sigset_t sigs = sig_bit(SIG_INTERRUPT);
    int signo;
    nanotime_t wt;
    nanotime_from_ms(&wt, 250);
    unsigned int counter = 0;

    for (;;) {
        // Ctrl-C: quit the same way as 'q' does so that we clean up the screen
        if (sig_wait(&sigs, 0, &wt, &signo) == 0) {
            break;
        }


        // EOF: the input has reached its end or an error occurred
        const int ch = ft_getchar(FT_NONBLOCKING);
        if (ch == 'q' || ch == 'Q' || ch == 'x' || ch == 'X' || ch == EOF) {
            break;
        }


        if (counter % 4 == 0) {
            display_status();
        }

        counter++;
    }
}

int main(int argc, char* argv[])
{
    clap_parse(0, params, argc, argv);

    // main_loop() picks the signal up. Ctrl-C simply terminates us if this fails
    (void)sig_route(SIG_ROUTE_ADD, SIG_INTERRUPT, SIG_TARGET_VCPU, VCPUID_MAIN);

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
