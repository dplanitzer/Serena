// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef termfs_h
#define termfs_h

#include <filesystem/Filesystem.h>
#include <terminal/Terminal.h>


// Max number of terminals that can exist at the same time
#define TERMFS_MAX_TERMINALS    16


// The terminal catalog. User space mounts it at /tty. It contains the application end of
// every existing terminal. The entries are named 0, 1, ... The tty_create() system call
// creates a new terminal.
extern errno_t termfs_init(void);

extern FilesystemRef _Nonnull termfs_get_fs(void);


// Creates a new terminal and publishes its application end with the given permissions
// and owner. Returns the terminal and the node of its application end. The caller has
// to relinquish the node.
extern errno_t termfs_create_terminal(fs_perms_t perms, uid_t uid, gid_t gid, TerminalRef _Nullable * _Nonnull pOutTerm, InodeRef _Nullable * _Nonnull pOutNode);

// Hangs up the terminal and removes it from the catalog. Does not release the
// caller's reference to the terminal.
extern void termfs_remove_terminal(TerminalRef _Nonnull term);

#endif /* termfs_h */
