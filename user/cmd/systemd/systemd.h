// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef systemd_h
#define systemd_h

#include <_noreturn.h>
#include <serena/types.h>

// systemd plays two roles:
// - system systemd: started by the kernel. Runs as root and exists for as long as
//   the machine is up. Sets up the system, starts consoled and login and restarts
//   them whenever they terminate
// - user systemd: "systemd --user=<uid>". Login turns itself into the user systemd
//   after it has logged in a user. Runs as this user and manages the user session. The
//   session ends when it exits

// Runs the system systemd. The kernel halts the machine if it terminates.
_Noreturn extern void run_system_manager(void);

// Exit codes of the user systemd. They tell the system systemd why the session has ended
#define SESSION_EXIT_LOGOUT     0   /* The user has logged out */
#define SESSION_EXIT_FAILURE    1   /* The session has failed, e.g. the shell has crashed */
#define SESSION_EXIT_SHUTDOWN   2   /* The user wants to shut down the machine */

// Runs the user systemd for the user 'uid'. Returns the exit code of the process
// (SESSION_EXIT_XXX).
extern int run_user_manager(uid_t uid);

#endif /* systemd_h */
