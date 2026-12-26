// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "syscalldecls.h"
#include <handler/TerminalControllerHandler.h>
#include <kpi/dir.h>


SYSCALL_4(tty_create, char* _Nonnull buf, size_t bufsiz, fs_perms_t perms, int* _Nonnull pOutFd)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    char* buf = pa->buf;
    const size_t bufsiz = pa->bufsiz;
    FSOperation fsop;
    HandlerRef hnd = NULL;
    int fd = -1;

    if (bufsiz < 1) {
        return ERANGE;
    }

    if ((err = Process_CaptureFSOperationState(pp, FD_CWD, &fsop)) == EOK) {
        // The terminal belongs to the user who creates it. The umask does not apply
        err = TerminalControllerHandler_Create(pa->perms & 0777, FSOperation_GetRealUserId(&fsop), FSOperation_GetRealGroupId(&fsop), &hnd);
        if (err == EOK) {
            err = FSOperation_GetPathForNode(&fsop, PseudoHandler_GetNode(hnd), buf, bufsiz);
        }
        FSOperation_Deinit(&fsop);
    }
    if (err == EOK) {
        err = HandlerTable_AdoptHandler(&pp->HandlerTable, hnd, 0, &fd);
    }

    if (err != EOK) {
        // This also removes the terminal
        Object_Release(hnd);
        *buf = '\0';
    }

    *(pa->pOutFd) = fd;
    return err;
}
