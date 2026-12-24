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


// The terminal catalog. User space mounts it at /term. It contains:
// - new        opening this file creates a new terminal and returns its
//              controller end
// - 0, 1, ...  the application end of every existing terminal
extern errno_t termfs_init(void);

extern FilesystemRef _Nonnull termfs_get_fs(void);


// Creates a new terminal and publishes it.
extern errno_t termfs_create_terminal(TerminalRef _Nullable * _Nonnull pOutTerm);

// Hangs up the terminal and removes it from the catalog. Does not release the
// caller's reference to the terminal.
extern void termfs_remove_terminal(TerminalRef _Nonnull term);

#endif /* termfs_h */
