// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef PERM_CHECK_H_
#define PERM_CHECK_H_

#include <kern/errno.h>
#ifndef __DISKIMAGE__
#include <kern/signal.h>
#endif
#include <kobj/AnyRefs.h>
#include <kpi/types.h>

extern errno_t perm_check_node_access(InodeRef _Nonnull _Locked pNode, uid_t uid, gid_t gid, int mode);
extern errno_t perm_check_node_attr_update(InodeRef _Nonnull _Locked pNode, uid_t uid);

#ifndef __DISKIMAGE__
extern errno_t perm_check_send_signal(const sig_sndr_t* _Nonnull sndr, int rcv_scope, pid_t rcv_pid, uid_t rcv_uid);

// Checks whether a process running as user 'uid' may change the state (e.g.
// the scheduling parameters) of the process 'rcv_pid' that runs as user
// 'rcv_uid'. Returns EOK if so and EPERM otherwise.
extern errno_t perm_check_proc_control(uid_t uid, pid_t rcv_pid, uid_t rcv_uid);

// Checks whether a process running as user 'uid' may assume a different user and
// group identity or create a process that runs under a different identity. Returns
// EOK if so and EPERM otherwise.
extern errno_t perm_check_proc_set_owner(uid_t uid);

// Checks whether the process 'pid' may shut down or restart the machine. Returns EOK if
// so and EPERM otherwise.
extern errno_t perm_check_host_shutdown(pid_t pid);
#endif

#endif /* PERM_CHECK_H_ */
