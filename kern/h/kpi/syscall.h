// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#ifndef _KPI_SYSCALL_H
#define _KPI_SYSCALL_H 1

#include <_cmndef.h>
#include <stdint.h>

__CPP_BEGIN

enum {
    SC_fd_read = 0,         // int fd_read(int fd, const char * _Nonnull buffer, size_t nBytesToRead, ssize_t* pOutBytesRead)
    SC_fd_write,            // int fd_write(int fd, const char * _Nonnull buffer, size_t nBytesToWrite, ssize_t* pOutBytesWritten)
    SC_clock_sleep,         // int clock_sleep(clockid_t clock, int flags, const nanotime_t* _Nonnull wtp)
    SC_vm_allocate,         // int vm_allocate(size_t nbytes, void **pOutMem)
    SC_proc_exit,           // _Noreturn void proc_exit(int code)
    SC_proc_spawn,          // int proc_spawn(int wd, const char* _Nonnull path, const char* _Nullable argv[], const char* _Nullable envp[], proc_spawnattr_t * _Nonnull options, const proc_spawn_actions_t* _Nullable actions, proc_spawnres_t * _Nullable result)
    SC_host_cpus,           // int host_cpus(cpuid_t* _Nonnull buf, size_t bufSize, int* _Nonnull out_hasMore)
    SC_proc_vcpus,          // int proc_vcpus(vcpuid_t* _Nonnull buf, size_t bufSize, int* _Nonnull out_hasMore)
    SC_woa_wait,            // int woa_wait(volatile atomic_int* _Nonnull addr, int expected, int flags, const nanotime_t* _Nullable wtp)
    SC_fs_open,             // int fs_open(int wd, const char * _Nonnull path, fd_flags_t oflags, int* _Nonnull fd)
    SC_fd_close,            // int fd_close(int fd)
    SC_proc_wait,           // int proc_wait(int wstate, int match, pid_t id, int flags, proc_waitres_t* _Nonnull status)
    SC_fd_seek,             // int fd_seek(int fd, off_t offset, off_t * _Nullable newpos, int whence)
    SC_proc_property,       // int proc_property(pid_t pid, int flavor, void* _Nonnull buf, size_t bufSize)
    SC_proc_setcwd,         // int proc_setcwd(const char* _Nonnull path)
    SC_host_processes,      // int host_processes(pid_t* _Nonnull buf, size_t bufSize, int* _Nonnull out_hasMore)
    SC_proc_setumask,       // void proc_setumask(fs_perms_t umask)
    SC_fs_create_directory, // int fs_create_directory(int wd, const char* _Nonnull path, fs_perms_t fsperms)
    SC_fs_attr,             // int fs_attr(int wd, const char* _Nonnull path, fs_attr_t* _Nonnull attr)
    SC_fs_open_directory,   // int fs_open_directory(int wd, const char* _Nonnull path, int* _Nonnull fd)
    SC_fs_access,           // int fs_access(int wd, const char* _Nonnull path, int mode)
    SC_fd_attr,             // int fd_attr(int fd, fs_attr_t* _Nonnull attr)
    SC_fs_unlink,           // int fs_unlink(int wd, const char* _Nonnull path, int mode)
    SC_fs_rename,           // int fs_rename(int wd, const char* _Nonnull oldpath, const char* _Nonnull newpath)
    SC_fd_cntl,             // int fd_cntl(int fd, int cmd, va_list _Nullable ap)
    SC_fs_truncate,         // int fs_truncate(int wd, const char* _Nonnull path, off_t length)
    SC_fd_truncate,         // int fd_truncate(int fd, off_t length)
    SC_fs_create_file,      // int fs_create_file(int wd, const char* _Nonnull path, fd_flags_t oflags, fs_perms_t fsperms, int* _Nonnull fd)
    SC_pipe_create,         // int pipe_create(int fds[2])
    SC_cpu_info,            // int cpu_info(cpuid_t cpuid, int flavor, cpu_info_ref _Nonnull info)
    SC_clock_time,          // int clock_time(clockid_t clock, nanotime_t* _Nonnull ts)
    SC_fs_mount,            // int fs_mount(const char* _Nonnull objectType, const char* _Nonnull objectName, const char* _Nonnull atDirPath, const char* _Nonnull params)
    SC_fs_unmount,          // int fs_unmount(const char* _Nonnull atDirPath, int flags)
    SC_host_info,           // int host_info(int flavor, host_info_ref _Nonnull info)
    SC_fs_sync,             // int fs_sync(void)
    SC_host_shutdown,       // int host_shutdown(int flags)
    SC_fs_property,         // int fs_property(fsid_t fsid, int flavor, char* _Nonnull buf, size_t bufSize)
    SC_vcpu_errno,          // int* _Nonnull __vcpu_errno(void)
    SC_fs_setowner,         // int fs_setowner(int wd, const char* _Nonnull path, uid_t uid, gid_t gid)
    SC_fd_setflags,         // int fd_setflags(int fd, int op, fd_flags_t flags, fd_flags_t* _Nonnull pOldFlags)
    SC_fs_setperms,         // int fs_setperms(int wd, const char* _Nonnull path, fs_perms_t fsperms)
    SC_fs_settimes,         // int fs_settimes(int wd, const char* _Nonnull path, const nanotime_t* _Nullable times)
    SC_vcpu_yield,          // void vcpu_yield(void)
    SC_fd_type,             // int fd_type(int fd, int* _Nonnull type)
    SC_tty_create,          // int tty_create(char* _Nonnull buf, size_t bufsiz, fs_perms_t perms, int* _Nonnull fd)
    SC_evm_create,          // int evm_create(size_t post_capacity, int* _Nonnull d)
    SC_proc_setowner,       // int proc_setowner(uid_t uid, gid_t gid)
    SC_proc_info,           // int proc_info(pid_t id, int flavor, proc_info_ref _Nonnull info)
    SC_sig_route,           // int sig_route(int op, int signo, int target, id_t id)
    SC_vcpu_getdata,        // intptr_t __vcpu_getdata(void)
    SC_vcpu_setdata,        // int __vcpu_setdata(intptr_t data)
    SC_evm_update,          // int evm_update(int d, const evm_change_t* _Nonnull changes, size_t count, size_t* _Nonnull out_count)
    SC_sig_wait,            // int sig_wait(sigset_t set, int flags, const nanotime_t* _Nullable wtp, sigset_t* _Nonnull out_sigs)
    SC_evm_wait,            // int evm_wait(int d, evm_event_t* _Nonnull events, size_t max_events, sigset_t sigs, sigset_t* _Nullable out_sigs, int flags, const nanotime_t* _Nullable wtp, size_t* _Nonnull out_count)
    SC_sig_pending,         // int sig_pending(sigset_t* _Nonnull set)
    SC_host_filesystems,    // int host_filesystems(fsid_t* _Nonnull buf, size_t bufSize, int* _Nonnull out_hasMore)
    SC_fs_info,             // int fs_info(fsid_t fsid, int flavor, fs_info_ref _Nonnull info)
    SC_fd_dup_to,           // int fd_dup_to(int fd, int target_fd, int* _Nonnull new_fd)
    SC_vcpu_acquire,        // int vcpu_acquire(vcpu_func_t _Nonnull func, void* _Nullable arg, const vcpu_attr_t* _Nonnull attr, intptr_t udata, vcpuid_t* _Nonnull idp)
    SC_vcpu_relinquish_self,    // _Noreturn void vcpu_relinquish_self(void)
    SC_vcpu_suspend,        // int vcpu_suspend(vcpuid_t vcpu)
    SC_vcpu_resume,         // int vcpu_resume(vcpuid_t vcpu)
    SC_sig_send,            // int sig_send(int target, id_t id, int signo)
    SC_sig_urgent,          // void sig_urgent(void)
    SC_excpt_sethandler,    // int excpt_sethandler(int scope, const excpt_handler_t* _Nullable handler, excpt_handler_t* _Nullable old_handler)
    SC_proc_exec,           // int proc_exec(int wd, const char* _Nonnull path, const char* _Nullable argv[], const char* _Nullable * _Nullable envp)
    SC_vcpu_policy,         // int vcpu_policy(vcpuid_t id, int version, vcpu_policy_t* _Nonnull policy)
    SC_vcpu_setpolicy,      // int vcpu_setpolicy(vcpuid_t id, const vcpu_policy_t* _Nonnull policy)
    SC_clock_info,          // int clock_info(clockid_t clockid, int flavor, clock_info_ref _Nonnull info)
    SC_vcpu_info,           // int vcpu_info(vcpuid_t id, int flavor, vcpu_info_ref _Nonnull info)
    SC_nullsys,             // int __nullsys(void)
    SC_proc_schedparam,     // int proc_schedparam(pid_t pid, int type, int* _Nonnull param)
    SC_proc_setschedparam,  // int proc_setschedparam(pid_t pid, int type, const int* _Nonnull param)
    SC_vcpu_state,          // int vcpu_state(vcpuid_t id, int flavor, vcpu_state_ref _Nonnull state)
    SC_vcpu_setstate,       // int vcpu_setstate(vcpuid_t id, int flavor, const vcpu_state_ref _Nonnull state)
    SC_fs_setlabel,         // int fs_setlabel(fsid_t fsid, const char* _Nonnull label)
    SC_woa_wakeup,          // int woa_wakeup(volatile atomic_int* _Nonnull addr, int flags)
    SC_evm_post,            // int evm_post(int d, int id, intptr_t arg0, intptr_t arg1)
    SC_fd_dup,              // int fd_dup(int fd, int min_fd, int* _Nonnull new_fd)
    SC_proc_self,           // pid_t proc_self(void)
    SC_proc_terminate,      // int proc_terminate(pid_t pid)
    SC_proc_suspend,        // int proc_suspend(pid_t pid)
    SC_proc_resume,         // int proc_resume(pid_t pid)
    SC_proc_sendevent,      // int proc_sendevent(int target, pid_t id, int event)

    _SC_COUNT               // Number of system calls. Must be last
};

__CPP_END

#endif /* _KPI_SYSCALL_H */
