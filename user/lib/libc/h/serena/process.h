// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _SERENA_PROCESS_H
#define _SERENA_PROCESS_H 1

#include <_noreturn.h>
#include <kpi/process.h>
#include <serena/types.h>

__CPP_BEGIN

// Returns the process id of the calling process.
extern pid_t proc_self(void);

// Returns the process context. This data structure holds pointers to the
// command line arguments, environment variables, etc.
const proc_ctx_t* _Nonnull proc_context(void);


// Gets/sets the current working directory of the process.
extern int proc_cwd(char* _Nonnull buffer, size_t bufferSize);
extern int proc_setcwd(const char* _Nonnull path);

// Returns the name of the process. This is just the name without the path
// prefix.
extern int proc_name(char* _Nonnull buf, size_t bufSize);


// Sets the process' umask. Get the current umask value by calling proc_info()
// with the PROC_INFO_BASIC selector.
// @Concurrency: Safe
extern void proc_setumask(fs_perms_t umask);

// Changes the user and group identity of the process. The process must be the
// superuser (XXX for now). There is no way back: a process that has given up the
// superuser identity can not change its identity anymore. The process may continue
// to use the descriptors that are already open. The new identity stays in effect
// after a proc_exec() and new child processes inherit it. Returns 0 on success and
// -1 with errno set on an error. Fails with EPERM if the process is not allowed to
// change its identity and with EINVAL if 'uid' or 'gid' is -1.
// @Concurrency: Safe
extern int proc_setowner(uid_t uid, gid_t gid);


extern int proc_schedparam(pid_t pid, int type, int* _Nonnull param);
extern int proc_setschedparam(pid_t pid, int type, const int* _Nonnull param);


extern int proc_info(pid_t pid, int flavor, proc_info_ref _Nonnull info);
extern int proc_property(pid_t pid, int flavor, char* _Nonnull buf, size_t bufSize);

// Fills the buffer with an array of vcpuid_t's of all currently acquired vcpus
// in the calling process. 'bufSize' is the size of the buffer in terms of the
// number of vcpuid_t objects that it can hold. 'buf' will be terminated by a
// 0 vcpuid_t. Thus 'bufSize' is expected to be equal to the number of vcpuid_t's
// that should be returned plus 1. Returns 0 on success and if the buffer is
// big enough to hold the vcpu ids of all acquired vcpus. Returns 1 if the
// buffer isn't big enough to hold the ids of all acquired vcpus. However the
// buffer is still filled with as many ids as fit. Returns -1 on an error.
extern int proc_vcpus(vcpuid_t* _Nonnull buf, size_t bufSize);


// Replaces the currently executing process image with the executable image stored
// at 'path'. All open I/O channels except channels 0, 1 and 2 are closed.
// A relative 'path' starts at the directory 'wd' or at the current working
// directory of the process if 'wd' is NULL. The current working directory itself
// does not change.
extern int proc_exec(dir_t _Nullable wd, const char* _Nonnull path, const char* _Nullable argv[], const char* _Nullable envp[]);

// Exits the current process. This call is different from exit() in the sense
// that it does not invoke atexit() callbacks.
_Noreturn extern void proc_exit(int status);


// Terminates, suspends or resumes a process. The process can't intercept this. Use
// proc_sendevent() to ask a process to quit. Pass PROC_SELF to control the calling
// process. proc_terminate() returns before the process has terminated.
// proc_resume() additionally delivers PROC_EVT_CONTINUE to those event monitors that
// have registered it.
// Fail with ESRCH if the process doesn't exist and with EPERM if the caller is neither
// root nor runs as the same user as the process.
// @Concurrency: Safe
extern int proc_terminate(pid_t pid);
extern int proc_suspend(pid_t pid);
extern int proc_resume(pid_t pid);

__CPP_END

#endif /* _SERENA_PROCESS_H */
