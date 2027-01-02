// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include "syscalldecls.h"
#include <assert.h>
#include <kern/sigset.h>
#include <kpi/process.h>
#include <kpi/syscall.h>


SYSCALL_REF(nosys);
SYSCALL_REF(nullsys);

SYSCALL_REF(clock_time);
SYSCALL_REF(clock_sleep);
SYSCALL_REF(clock_info);

SYSCALL_REF(excpt_sethandler);

SYSCALL_REF(host_info);
SYSCALL_REF(host_processes);
SYSCALL_REF(host_filesystems);
SYSCALL_REF(host_cpus);
SYSCALL_REF(host_shutdown);

SYSCALL_REF(cpu_info);

SYSCALL_REF(fs_info);
SYSCALL_REF(fs_property);
SYSCALL_REF(fs_setlabel);
SYSCALL_REF(fs_mount);
SYSCALL_REF(fs_unmount);
SYSCALL_REF(fs_sync);
SYSCALL_REF(fs_create_file);
SYSCALL_REF(fs_open);
SYSCALL_REF(fs_open_directory);
SYSCALL_REF(fs_create_directory);
SYSCALL_REF(fs_attr);
SYSCALL_REF(fs_truncate);
SYSCALL_REF(fs_access);
SYSCALL_REF(fs_unlink);
SYSCALL_REF(fs_rename);
SYSCALL_REF(fs_setowner);
SYSCALL_REF(fs_setperms);
SYSCALL_REF(fs_settimes);

SYSCALL_REF(fd_close);
SYSCALL_REF(fd_read);
SYSCALL_REF(fd_write);
SYSCALL_REF(fd_seek);
SYSCALL_REF(fd_truncate);
SYSCALL_REF(fd_preallocate);
SYSCALL_REF(fd_attr);
SYSCALL_REF(fd_type);
SYSCALL_REF(fd_setflags);
SYSCALL_REF(fd_dup);
SYSCALL_REF(fd_dup_to);
SYSCALL_REF(fd_cntl);

SYSCALL_REF(pipe_create);

SYSCALL_REF(tty_create);

SYSCALL_REF(evm_create);
SYSCALL_REF(evm_cntl);
SYSCALL_REF(evm_wait);
SYSCALL_REF(evm_post);

SYSCALL_REF(proc_exit);
SYSCALL_REF(proc_spawn);
SYSCALL_REF(proc_property);
SYSCALL_REF(proc_setcwd);
SYSCALL_REF(proc_waitchild);
SYSCALL_REF(proc_exec);
SYSCALL_REF(proc_schedparam);
SYSCALL_REF(proc_setschedparam);
SYSCALL_REF(proc_info);
SYSCALL_REF(proc_vcpus);
SYSCALL_REF(proc_setumask);
SYSCALL_REF(proc_setowner);
SYSCALL_REF(proc_self);
SYSCALL_REF(proc_terminate);
SYSCALL_REF(proc_suspend);
SYSCALL_REF(proc_resume);
SYSCALL_REF(proc_sendevent);


SYSCALL_REF(vm_allocate);

SYSCALL_REF(sig_wait);
SYSCALL_REF(sig_pending);
SYSCALL_REF(sig_send);
SYSCALL_REF(sig_urgent);

SYSCALL_REF(woa_wait);
SYSCALL_REF(woa_wakeup);

SYSCALL_REF(vcpu_getdata);
SYSCALL_REF(vcpu_setdata);
SYSCALL_REF(vcpu_acquire);
SYSCALL_REF(vcpu_relinquish_self);
SYSCALL_REF(vcpu_suspend);
SYSCALL_REF(vcpu_resume);
SYSCALL_REF(vcpu_yield);
SYSCALL_REF(vcpu_policy);
SYSCALL_REF(vcpu_setpolicy);
SYSCALL_REF(vcpu_state);
SYSCALL_REF(vcpu_setstate);
SYSCALL_REF(vcpu_info);


////////////////////////////////////////////////////////////////////////////////

#define SYSCALL_COUNT   _SC_COUNT

// Indexed by the SC_xxx system call numbers in kpi/syscall.h
static const syscall_entry_t g_syscall_table[] = {
    SYSCALL_ENTRY(fd_read, SC_INT),
    SYSCALL_ENTRY(fd_write, SC_INT),
    SYSCALL_ENTRY(clock_sleep, SC_ERRNO),
    SYSCALL_ENTRY(vm_allocate, SC_ERRNO),
    SYSCALL_ENTRY(proc_exit, SC_NORETURN),
    SYSCALL_ENTRY(proc_spawn, SC_ERRNO),
    SYSCALL_ENTRY(host_cpus, SC_INT),
    SYSCALL_ENTRY(proc_vcpus, SC_INT),
    SYSCALL_ENTRY(woa_wait, SC_ERRNO),
    SYSCALL_ENTRY(fs_open, SC_INT),
    SYSCALL_ENTRY(fd_close, SC_ERRNO),
    SYSCALL_ENTRY(proc_waitchild, SC_ERRNO),
    SYSCALL_ENTRY(fd_seek, SC_ERRNO),
    SYSCALL_ENTRY(proc_property, SC_ERRNO),
    SYSCALL_ENTRY(proc_setcwd, SC_ERRNO),
    SYSCALL_ENTRY(host_processes, SC_INT),
    SYSCALL_ENTRY(proc_setumask, SC_ERRNO),
    SYSCALL_ENTRY(fs_create_directory, SC_ERRNO),
    SYSCALL_ENTRY(fs_attr, SC_ERRNO),
    SYSCALL_ENTRY(fs_open_directory, SC_INT),
    SYSCALL_ENTRY(fs_access, SC_ERRNO),
    SYSCALL_ENTRY(fd_attr, SC_ERRNO),
    SYSCALL_ENTRY(fs_unlink, SC_ERRNO),
    SYSCALL_ENTRY(fs_rename, SC_ERRNO),
    SYSCALL_ENTRY(fd_cntl, SC_INT),
    SYSCALL_ENTRY(fs_truncate, SC_ERRNO),
    SYSCALL_ENTRY(fd_truncate, SC_ERRNO),
    SYSCALL_ENTRY(fs_create_file, SC_INT),
    SYSCALL_ENTRY(pipe_create, SC_ERRNO),
    SYSCALL_ENTRY(cpu_info, SC_ERRNO),
    SYSCALL_ENTRY(clock_time, SC_ERRNO),
    SYSCALL_ENTRY(fs_mount, SC_ERRNO),
    SYSCALL_ENTRY(fs_unmount, SC_ERRNO),
    SYSCALL_ENTRY(host_info, SC_ERRNO),
    SYSCALL_ENTRY(fs_sync, SC_ERRNO),
    SYSCALL_ENTRY(host_shutdown, SC_ERRNO),
    SYSCALL_ENTRY(fs_property, SC_ERRNO),
    SYSCALL_ENTRY(fs_setowner, SC_ERRNO),
    SYSCALL_ENTRY(fd_setflags, SC_INT),
    SYSCALL_ENTRY(fs_setperms, SC_ERRNO),
    SYSCALL_ENTRY(fs_settimes, SC_ERRNO),
    SYSCALL_ENTRY(vcpu_yield, SC_ERRNO),
    SYSCALL_ENTRY(fd_type, SC_INT),
    SYSCALL_ENTRY(tty_create, SC_INT),
    SYSCALL_ENTRY(evm_create, SC_INT),
    SYSCALL_ENTRY(proc_setowner, SC_ERRNO),
    SYSCALL_ENTRY(proc_info, SC_ERRNO),
    SYSCALL_ENTRY(vcpu_getdata, SC_PTR),
    SYSCALL_ENTRY(vcpu_setdata, SC_INT),
    SYSCALL_ENTRY(evm_cntl, SC_INT),
    SYSCALL_ENTRY(sig_wait, SC_ERRNO),
    SYSCALL_ENTRY(evm_wait, SC_INT),
    SYSCALL_ENTRY(sig_pending, SC_ERRNO),
    SYSCALL_ENTRY(host_filesystems, SC_INT),
    SYSCALL_ENTRY(fs_info, SC_ERRNO),
    SYSCALL_ENTRY(fd_dup_to, SC_INT),
    SYSCALL_ENTRY(vcpu_acquire, SC_ERRNO),
    SYSCALL_ENTRY(vcpu_relinquish_self, SC_NORETURN),
    SYSCALL_ENTRY(vcpu_suspend, SC_ERRNO),
    SYSCALL_ENTRY(vcpu_resume, SC_ERRNO),
    SYSCALL_ENTRY(sig_send, SC_ERRNO),
    SYSCALL_ENTRY(sig_urgent, SC_VOID),
    SYSCALL_ENTRY(excpt_sethandler, SC_ERRNO),
    SYSCALL_ENTRY(proc_exec, SC_ERRNO),
    SYSCALL_ENTRY(vcpu_policy, SC_ERRNO),
    SYSCALL_ENTRY(vcpu_setpolicy, SC_ERRNO),
    SYSCALL_ENTRY(clock_info, SC_ERRNO),
    SYSCALL_ENTRY(vcpu_info, SC_ERRNO),
    SYSCALL_ENTRY(nullsys, SC_ERRNO),
    SYSCALL_ENTRY(proc_schedparam, SC_ERRNO),
    SYSCALL_ENTRY(proc_setschedparam, SC_ERRNO),
    SYSCALL_ENTRY(vcpu_state, SC_ERRNO),
    SYSCALL_ENTRY(vcpu_setstate, SC_ERRNO),
    SYSCALL_ENTRY(fs_setlabel, SC_ERRNO),
    SYSCALL_ENTRY(woa_wakeup, SC_ERRNO),
    SYSCALL_ENTRY(evm_post, SC_ERRNO),
    SYSCALL_ENTRY(fd_dup, SC_INT),
    SYSCALL_ENTRY(proc_self, SC_INT),
    SYSCALL_ENTRY(proc_terminate, SC_ERRNO),
    SYSCALL_ENTRY(proc_suspend, SC_ERRNO),
    SYSCALL_ENTRY(proc_resume, SC_ERRNO),
    SYSCALL_ENTRY(proc_sendevent, SC_ERRNO),
    SYSCALL_ENTRY(fd_preallocate, SC_ERRNO),
};

// Every system call number must have an entry. A missing entry would leave a
// NULL function pointer at the end of the table
__STATIC_ASSERT(sizeof(g_syscall_table) / sizeof(g_syscall_table[0]) == SYSCALL_COUNT, syscall_table_complete);

// __sig_urgent_entry() in cpu_vectors.s uses the number directly
__STATIC_ASSERT(SC_sig_urgent == 61, sig_urgent_number);

////////////////////////////////////////////////////////////////////////////////

void _syscall_handler(vcpu_t _Nonnull vp, const syscall_args_t* _Nonnull args)
{
    const unsigned int scno = args->scno;
    intptr_t r;
    char rty;

    if (scno < SYSCALL_COUNT) {
        const syscall_entry_t* sc = &g_syscall_table[scno];

        r = sc->f(vp, args);
        rty = sc->ret_type;
    }
    else {
        r = ENOSYS;
        rty = SC_ERRNO;
    }


    // Store the result before we call the epilog because the epilog is where the
    // vcpu gets suspended. A debugger can then look at the result and change it. We
    // never read it back.
    switch (rty) {
        case SC_INT:
            if (r >= 0) {
                syscall_setresult_int(vp, r);
            }
            else {
                syscall_setresult_err(vp, -r);
            }
            break;

        case SC_ERRNO:
            if (r == EOK) {
                syscall_setresult_int(vp, 0);
            }
            else {
                syscall_setresult_err(vp, r);
            }
            break;

        case SC_PTR:
            syscall_setresult_ptr(vp, r);
            break;

        case SC_VOID:
            // no return value
            break;
    }


    vcpu_syscall_epilog(vp);
}
