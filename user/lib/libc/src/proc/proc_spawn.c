// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <stddef.h>
#include <serena/fd.h>
#include <serena/proc_spawn.h>
#include <serena/_syscall.h>
#include <__readdir.h>

extern const proc_spawn_actions_t* _Nonnull __proc_default_spawn_actions(void);


int proc_spawn(dir_t _Nullable wd, const char* _Nonnull path, const char* _Nullable argv[], const char* _Nullable envp[], const proc_spawnattr_t* _Nonnull attr, const proc_spawn_actions_t* _Nullable actions, proc_spawnres_t* _Nullable result)
{
    if (actions == NULL) {
        actions = __proc_default_spawn_actions();
    }

    const int r = (int)_syscall(SC_proc_spawn, (wd) ? _dir_fd(wd) : FD_CWD, path, argv, envp, attr, actions, result);

    if (r == 0 && actions) {
        // close all pass_fd actions on spawn success
        for (size_t i = 0; i < actions->count; i++) {
            const _proc_spawn_action_t* act = &actions->action[i];

            if (act->type == _SPAWN_AT_PASSFD) {
                fd_close(act->u.fd_map.fd);
            }
        }
    }

    return r;
}
