// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include "test_path.h"


// atomic
extern void atomic_test(int argc, char *argv[]);
extern void atomic_mt_test(int argc, char *argv[]);

// bit
extern void bit_test(int argc, char *argv[]);

// ckd
extern void ckd_test(int argc, char *argv[]);

// console
extern void interactive_console_test(int argc, char *argv[]);

// dir
extern void dir_test(int argc, char *argv[]);
extern void dir_wd_test(int argc, char *argv[]);
extern void rdir_test(int argc, char *argv[]);

// env
extern void env_test(int argc, char *argv[]);

// evm
extern void evm_child_test(int argc, char *argv[]);
extern void evm_exit_test(int argc, char *argv[]);
extern void evm_fd_child_test(int argc, char *argv[]);
extern void evm_fd_mt_test(int argc, char *argv[]);
extern void evm_fd_test(int argc, char *argv[]);
extern void evm_hid_test(int argc, char *argv[]);
extern void evm_level_test(int argc, char *argv[]);
extern void evm_mt_test(int argc, char *argv[]);
extern void evm_pingpong_test(int argc, char *argv[]);
extern void evm_pipe_test(int argc, char *argv[]);
extern void evm_post_test(int argc, char *argv[]);
extern void evm_private_test(int argc, char *argv[]);
extern void evm_proc_child_test(int argc, char *argv[]);
extern void evm_proc_dflt_test(int argc, char *argv[]);
extern void evm_proc_event_test(int argc, char *argv[]);
extern void evm_proc_level_test(int argc, char *argv[]);
extern void evm_proc_perm_test(int argc, char *argv[]);
extern void evm_proc_target_test(int argc, char *argv[]);
extern void evm_reopen_test(int argc, char *argv[]);
extern void evm_state_test(int argc, char *argv[]);
extern void evm_state_mt_test(int argc, char *argv[]);
extern void evm_term_test(int argc, char *argv[]);
extern void evm_threshold_test(int argc, char *argv[]);
extern void evm_timeout_test(int argc, char *argv[]);
extern void evm_wait_test(int argc, char *argv[]);

// excpt
extern void excpt_crash_test(int argc, char *argv[]);
extern void excpt_handler_test(int argc, char *argv[]);
extern void excpt_return_test(int argc, char *argv[]);
extern void excpt_raise_test(int argc, char *argv[]);
extern void panic_test(int argc, char *argv[]);

// float32
extern void float32_test(int argc, char *argv[]);

// float64
extern void float64_test(int argc, char *argv[]);

// fd
extern void fd_exec_test(int argc, char *argv[]);
extern void fd_exec_child_test(int argc, char *argv[]);
extern void fd_flags_test(int argc, char *argv[]);
extern void fd_share_test(int argc, char *argv[]);
extern void fd_share_child_test(int argc, char *argv[]);
extern void overwrite_file_test(int argc, char *argv[]);

// hid
extern void hid_last_test(int argc, char *argv[]);
extern void hid_test(int argc, char *argv[]);

// int32
extern void int32_test(int argc, char *argv[]);

// int64
extern void int64_test(int argc, char *argv[]);

// kern
extern void kern_test(int argc, char *argv[]);
extern void errno_test(int argc, char *argv[]);
extern void errno_exec_test(int argc, char *argv[]);
extern void errno_vcpu_test(int argc, char *argv[]);
extern void syscall_state_test(int argc, char *argv[]);
extern void syscall_stubs_test(int argc, char *argv[]);
extern void syscall_args_test(int argc, char *argv[]);
extern void fd_cntl_test(int argc, char *argv[]);
extern void fd_infonly_test(int argc, char *argv[]);
extern void fd_preallocate_test(int argc, char *argv[]);

// malloc
extern void malloc_test(int argc, char *argv[]);
extern void malloc_random_test(int argc, char *argv[]);

// mb
extern void mb_test(int argc, char *argv[]);

// mem
extern void memcmp_test(int argc, char *argv[]);
extern void memcpy_test(int argc, char *argv[]);
extern void memmove_test(int argc, char *argv[]);
extern void memset_test(int argc, char *argv[]);

// mtx
extern void mtx_test(int argc, char *argv[]);
extern void mtx_exit_test(int argc, char *argv[]);

// nanotime
extern void nanotime_test(int argc, char *argv[]);

// pipe
extern void pipe_test(int argc, char *argv[]);
extern void pipe2_test(int argc, char *argv[]);
extern void pipe_capacity_test(int argc, char *argv[]);

// printf
extern void printf_test(int argc, char *argv[]);
extern void printf_fp_test(int argc, char *argv[]);

// proc
extern void proc_abspath_test(int argc, char *argv[]);
extern void proc_abspath_child_test(int argc, char *argv[]);
extern void proc_exec_test(int argc, char *argv[]);
extern void proc_exec_vcpu_test(int argc, char *argv[]);
extern void proc_exit_test(int argc, char *argv[]);
extern void proc_schedparam_test(int argc, char *argv[]);
extern void proc_setowner_test(int argc, char *argv[]);
extern void host_shutdown_test(int argc, char *argv[]);
extern void proc_child_test(int argc, char *argv[]);
extern void proc_family_test(int argc, char *argv[]);
extern void proc_observed_test(int argc, char *argv[]);
extern void proc_stop_test(int argc, char *argv[]);
extern void proc_stress_test(int argc, char *argv[]);
extern void proc_waitchild_vcpu_test(int argc, char *argv[]);
extern void proc_wd_test(int argc, char *argv[]);
extern void proc_wd_child_test(int argc, char *argv[]);
extern void proc_wd_script_test(int argc, char *argv[]);

// qsort
extern void qsort_test(int argc, char *argv[]);

// reference counting
extern void rc_test(int argc, char *argv[]);

// scanf
extern void scanf_test(int argc, char *argv[]);
extern void scanf_fp_test(int argc, char *argv[]);

// sem
extern void sem_test(int argc, char *argv[]);

// setjmp
extern void setjmp_test(int argc, char *argv[]);

// sig
extern void sig_pingpong_test(int argc, char *argv[]);
extern void sig_send_test(int argc, char *argv[]);
extern void sig_urgent_regs_test(int argc, char *argv[]);
extern void sig_vcpus_test(int argc, char *argv[]);
extern void sig_wait_test(int argc, char *argv[]);

// signal
extern void signal_test(int argc, char *argv[]);
extern void signal_abort_test(int argc, char *argv[]);
extern void signal_excpt_test(int argc, char *argv[]);

// speed
extern void speed_test(int argc, char *argv[]);

// stdarg
extern void stdarg_test(int argc, char *argv[]);

// stdio
extern void fgets_test(int argc, char *argv[]);
extern void fopen_memory_fixed_size_test(int argc, char *argv[]);
extern void fopen_memory_variable_size_test(int argc, char *argv[]);
extern void fopen_memory_edge_cases_test(int argc, char *argv[]);
extern void unlocked_stream_test(int argc, char *argv[]);

// string
extern void str_test(int argc, char *argv[]);

// strtod
extern void strtod_test(int argc, char *argv[]);

// strtol
extern void strtol_test(int argc, char *argv[]);

// synch
extern void synch_test(int argc, char *argv[]);

// time
extern void term_bkg_test(int argc, char *argv[]);
extern void term_child_test(int argc, char *argv[]);
extern void term_hotkeys_test(int argc, char *argv[]);
extern void term_int_test(int argc, char *argv[]);
extern void term_perms_test(int argc, char *argv[]);
extern void term_reader_test(int argc, char *argv[]);
extern void term_test(int argc, char *argv[]);
extern void time_test(int argc, char *argv[]);

// tgmath
extern void tgmath_test(int argc, char *argv[]);

// uint32
extern void uint32_test(int argc, char *argv[]);

// uint64
extern void uint64_test(int argc, char *argv[]);

// vcpu
extern void vcpu_acquire_test(int argc, char *argv[]);
extern void vcpu_main_test(int argc, char *argv[]);
extern void vcpu_scheduling_test(int argc, char *argv[]);
extern void vcpu_stack_test(int argc, char *argv[]);
extern void vcpu_suspend_test(int argc, char *argv[]);

// wcs
extern void wcs_test(int argc, char *argv[]);

// wstdio
extern void wstdio_test(int argc, char *argv[]);


typedef void (*test_func_t)(int argc, char *argv[]);

typedef struct test {
    const char* name;
    test_func_t func;
    bool        keepMainRunning;
} test_t;


static const test_t gTests[] = {
    {"atomic", atomic_test, false},
    {"atomic_mt", atomic_mt_test, false},

    {"bit", bit_test, false},

    {"ckd", ckd_test, false},

    {"console", interactive_console_test, false},

    {"dir", dir_test, false},
    {"dirwd", dir_wd_test, false},

    {"env", env_test, false},

    {"errno", errno_test, false},
    {"errno_exec", errno_exec_test, false},
    {"errno_vcpu", errno_vcpu_test, false},

    {"evm_child", evm_child_test, false},       // executed by the other evm tests
    {"evm_exit", evm_exit_test, false},
    {"evm_fd", evm_fd_test, false},
    {"evm_fd_child", evm_fd_child_test, false}, // executed by the other evm tests
    {"evm_fd_mt", evm_fd_mt_test, false},
    {"evm_hid", evm_hid_test, false},
    {"evm_level", evm_level_test, false},
    {"evm_mt", evm_mt_test, false},
    {"evm_pingpong", evm_pingpong_test, false},
    {"evm_pipe", evm_pipe_test, false},
    {"evm_post", evm_post_test, false},
    {"evm_private", evm_private_test, false},
    {"evm_proc_child", evm_proc_child_test, false}, // executed by the other evm tests
    {"evm_proc_dflt", evm_proc_dflt_test, false},
    {"evm_proc_event", evm_proc_event_test, false},
    {"evm_proc_level", evm_proc_level_test, false},
    {"evm_proc_perm", evm_proc_perm_test, false},
    {"evm_proc_target", evm_proc_target_test, false},
    {"evm_reopen", evm_reopen_test, false},
    {"evm_state", evm_state_test, false},
    {"evm_state_mt", evm_state_mt_test, false},
    {"evm_term", evm_term_test, false},
    {"evm_threshold", evm_threshold_test, false},
    {"evm_timeout", evm_timeout_test, false},
    {"evm_wait", evm_wait_test, false},

    {"excpt_crash", excpt_crash_test, false},
    {"excpt_handler", excpt_handler_test, false},
    {"excpt_raise", excpt_raise_test, false},
    {"excpt_ret", excpt_return_test, false},

    {"fd_exec", fd_exec_test, false},
    {"fd_exec_child", fd_exec_child_test, false},     // executed by fd_exec
    {"fd_flags", fd_flags_test, false},
    {"fd_infonly", fd_infonly_test, false},
    {"fd_preallocate", fd_preallocate_test, false},
    {"fd_share", fd_share_test, false},
    {"fd_share_child", fd_share_child_test, false},   // executed by fd_share

    {"fgets", fgets_test, false},

    {"file", overwrite_file_test, false},

    {"float32", float32_test, false},
    {"float64", float64_test, false},

    {"hid", hid_test, false},
    {"hid_last", hid_last_test, false},

    {"host_shutdown", host_shutdown_test, false},

    {"int32", int32_test, false},

    {"int64", int64_test, false},

    {"kern", kern_test, false},

    {"malloc", malloc_test, false},
    {"malloc_random", malloc_random_test, false},

    {"mb", mb_test, false},

    {"memcmp", memcmp_test, false},
    {"memcpy", memcpy_test, false},
    {"memmove", memmove_test, false},
    {"memset", memset_test, false},

    {"mtx", mtx_test, true},
    {"mtx_exit", mtx_exit_test, false},

    {"nanotime", nanotime_test, false},

    {"panic", panic_test, false},     // halts the machine

    {"pipe", pipe_test, false},
    {"pipe2", pipe2_test, true},
    {"pipe_capacity", pipe_capacity_test, false},

    {"printf", printf_test, false},
    {"printf_fp", printf_fp_test, false},

    {"proc_abspath", proc_abspath_test, false},
    {"proc_abspath_child", proc_abspath_child_test, false},     // executed by proc_abspath
    {"proc_exec", proc_exec_test, false},
    {"proc_exec_vcpu", proc_exec_vcpu_test, true},
    {"proc_exit", proc_exit_test, true},
    {"proc_schedparam", proc_schedparam_test, false},
    {"proc_setowner", proc_setowner_test, false},
    {"proc_child", proc_child_test, false},     // executed by the other proc tests
    {"proc_family", proc_family_test, false},
    {"proc_observed", proc_observed_test, false},
    {"proc_stop", proc_stop_test, false},
    {"proc_stress", proc_stress_test, false},
    {"proc_waitchild_vcpu", proc_waitchild_vcpu_test, false},
    {"proc_wd", proc_wd_test, false},
    {"proc_wd_child", proc_wd_child_test, false},     // executed by proc_wd
    {"proc_wd_script", proc_wd_script_test, false},   // executed by proc_wd

    {"qsort", qsort_test, false},

    {"rc", rc_test, false},

    {"rdir", rdir_test, false},

    {"scanf", scanf_test, false},
    {"scanf_fp", scanf_fp_test, false},
    
    {"sem", sem_test, true},

    {"setjmp", setjmp_test, false},

    {"sig_pingpong", sig_pingpong_test, false},
    {"sig_send", sig_send_test, false},
    {"sig_urgent_regs", sig_urgent_regs_test, false},
    {"sig_vcpus", sig_vcpus_test, false},
    {"sig_wait", sig_wait_test, false},

    {"signal", signal_test, false},
    {"signal_abort", signal_abort_test, false},
    {"signal_excpt", signal_excpt_test, false},

    {"speed", speed_test, false},

    {"fd_cntl", fd_cntl_test, false},
    {"syscall_args", syscall_args_test, false},
    {"syscall_state", syscall_state_test, false},
    {"syscall_stubs", syscall_stubs_test, false},

    {"stdarg", stdarg_test, false},

    {"stdio", fopen_memory_fixed_size_test, false},
    {"stdio2", fopen_memory_variable_size_test, false},
    {"stdio3", fopen_memory_edge_cases_test, false},
    {"stdio_unlocked", unlocked_stream_test, false},

    {"strtod", strtod_test, false},
    {"strtol", strtol_test, false},

    {"str", str_test, false},

    {"synch", synch_test, false},

    {"term", term_test, false},
    {"term_bkg", term_bkg_test, false},
    {"term_child", term_child_test, true},
    {"term_hotkeys", term_hotkeys_test, false},
    {"term_int", term_int_test, false},
    {"term_perms", term_perms_test, false},
    {"term_reader", term_reader_test, false},    // executed by term_bkg
    {"time", time_test, false},

    {"tgmath", tgmath_test, false},

    {"uint32", uint32_test, false},
    {"uint64", uint64_test, false},

    {"vcpu_aq", vcpu_acquire_test, true},
    {"vcpu_main", vcpu_main_test, false},
    {"vcpu_sched", vcpu_scheduling_test, true},
    {"vcpu_stack", vcpu_stack_test, false},
    {"vcpu_suspend", vcpu_suspend_test, true},

    {"wcs", wcs_test, false},
    {"wstdio", wstdio_test, false},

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
        init_test_path();

        printf("Running Test: %s\n", name);
        testToRun->func(argc, argv);

        if (testToRun->keepMainRunning) {
            clock_sleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &NANOTIME_INF);
        }
        else {
            puts("ok");
            exit(0);
        }
    }
    else {
        printf("Unknown test '%s'\n", name);
        exit(1);
    }
}
