// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _SERENA_PROC_SPAWN_H
#define _SERENA_PROC_SPAWN_H 1

#include <_cmndef.h>
#include <stdbool.h>
#include <kpi/proc_spawn.h>
#include <serena/types.h>

__CPP_BEGIN

// Initializes a spawn attribute object such that a child process will be created
// with the following properties:
// - member of the parent process group
// - inherits the parent's uid and gid
// - inherits the parent's umask
// - inherits the parent's root directory
// - inherits the parent's current working directory
// - inherits the parent's FD_STDIN, FD_STDOUT and FD_STDERR if spawn actions is NULL
// - child process is automatically resumed
// - child process is not observed
extern int proc_spawnattr_init(proc_spawnattr_t* _Nonnull attr);
extern int proc_spawnattr_destroy(proc_spawnattr_t* _Nullable attr);

// Sets the type of spawn operation that should be executed: whether the child
// process should become the member of an existing process group, the leader of
// a new process group or the leader of a new user session. Note that this
// function resets the process group id to 0, which means that the child process
// will join the parent's process group if SPAWN_GROUP_MEMBER is set. Use
// the proc_spawnattr_setpgrp() API to set the desired process group id. 
extern int proc_spawnattr_type(const proc_spawnattr_t* _Nonnull attr);
extern int proc_spawnattr_settype(proc_spawnattr_t* _Nonnull attr, int type);

// Sets the id of the process group that the child process should join if the
// spawn type was set to SPAWN_GROUP_MEMBER.
extern pid_t proc_spawnattr_pgrp(const proc_spawnattr_t* _Nonnull attr);
extern int proc_spawnattr_setpgrp(proc_spawnattr_t * _Nonnull attr, pid_t pgrp);

// Instructs the proc_spawn() call to set the umask of the newly spawned
// process to the provided umask rather than the parent's umask.
extern fs_perms_t proc_spawnattr_umask(const proc_spawnattr_t* _Nonnull attr);
extern int proc_spawnattr_setumask(proc_spawnattr_t* _Nonnull attr, fs_perms_t umask);

// The new process should use the provided user id rather than the parent process
// user id. Parent process must be the superuser (XXX for now).
extern uid_t proc_spawnattr_uid(const proc_spawnattr_t* _Nonnull attr);
extern int proc_spawnattr_setuid(proc_spawnattr_t* _Nonnull attr, uid_t uid);

// The new process should use the provided group id rather than the parent
// process group id. Parent process must be the superuser (XXX for now).
extern gid_t proc_spawnattr_gid(const proc_spawnattr_t* _Nonnull attr);
extern int proc_spawnattr_setgid(proc_spawnattr_t* _Nonnull attr, gid_t gid);

// The new process should start out in suspended state and the parent process
// will resume it by calling proc_resume() when it is ready to do so.
extern bool proc_spawnattr_suspended(const proc_spawnattr_t* _Nonnull attr);
extern void proc_spawnattr_setsuspended(proc_spawnattr_t* _Nonnull attr, bool flag);

// The parent process wants to observe the state changes of the new process with
// proc_waitchild(). An observed process that has terminated stays around as a zombie
// until its parent has picked up its state. So you should only turn this on if you
// are going to call proc_waitchild(). A process that isn't observed is invisible to
// proc_waitchild() and it goes away by itself when it terminates.
extern bool proc_spawnattr_observed(const proc_spawnattr_t* _Nonnull attr);
extern void proc_spawnattr_setobserved(proc_spawnattr_t* _Nonnull attr, bool flag);

// Specify scheduling parameters for the new process.
extern int proc_spawnattr_schedparam(const proc_spawnattr_t* _Nonnull attr, int type, int* _Nonnull param);
extern int proc_spawnattr_setschedparam(proc_spawnattr_t* _Nonnull attr, int type, const int* _Nonnull param);



// Initializes a spawn actions object. Spawn actions are executed in the order
// in which they were created. All spawn actions must succeed in order for the
// spawn operation to succeed. The 'err_info' field in the proc_spawnres_t
// structure contains the index of the action that failed if the spawn operation
// failed due to one of the actions. 
extern int proc_spawn_actions_init(proc_spawn_actions_t* _Nonnull actions);
extern int proc_spawn_actions_destroy(proc_spawn_actions_t* _Nullable actions);

// Passes the 'fd' from the parent (this) process to the new child process. 'fd'
// is automatically closed in the parent process if the spawn operation succeeds.
// 'fd' is left open in the parent process if the spawn operation fails. The
// 'to_fd' parameter specifies at which fd number/index the descriptor will
// appear in the child process. Use this function to pass e.g. the read end of
// a pipe to a child process so that it can read data from the pipe.
extern int proc_spawn_actions_pass_fd(proc_spawn_actions_t* _Nonnull actions, int fd, int to_fd);

// Shares the 'fd' between parent (this) and child process. 'fd' will stay open
// in both the parent and the child process and either process may read/write
// 'fd' as specified by the mode that was used to open/create the descriptor.
// The descriptor will appear as 'to_fd' in the child process.
extern int proc_spawn_actions_share_fd(proc_spawn_actions_t* _Nonnull actions, int fd, int to_fd);

// Convenience function which adds 3 actions to share FD_STDIN, FD_STDOUT and
// FD_STDERR with the child process, in this order. All of these descriptors
// remain open in the parent process. Use this function if you need to create
// spawn actions and you want to share the stdio descriptors with the child
// process.
extern int proc_spawn_actions_share_stdio(proc_spawn_actions_t* _Nonnull actions);

extern int proc_spawn_actions_setcwd(proc_spawn_actions_t* _Nonnull actions, const char* _Nonnull path);
extern int proc_spawn_actions_setrootdir(proc_spawn_actions_t* _Nonnull actions, const char* _Nonnull path);



// Creates a new child process which executes the executable file at 'path'.
// A relative 'path' starts at the directory 'wd', which is a directory that is
// open in the parent (this) process. If 'wd' is NULL then it starts at the
// current working directory of the child process. 'wd' only applies to 'path':
// it does not change the current working directory of the child process and it
// has no effect on the paths of the spawn actions. Use
// proc_spawn_actions_setcwd() to change the current working directory of the
// child process.
extern int proc_spawn(dir_t _Nullable wd, const char* _Nonnull path, const char* _Nullable argv[], const char* _Nullable envp[], const proc_spawnattr_t* _Nonnull attr, const proc_spawn_actions_t* _Nullable actions, proc_spawnres_t* _Nullable result);

__CPP_END

#endif /* _SERENA_PROC_SPAWN_H */
