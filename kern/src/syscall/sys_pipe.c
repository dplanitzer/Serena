//
//  sys_pipe.c
//  kernel
//
//  Created by Dietmar Planitzer on 7/6/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include "syscalldecls.h"
#include <handler/PipeHandler.h>
#include <ipc/Pipe.h>
#include <kpi/pipe.h>


SYSCALL_1(pipe_create, int* _Nonnull fds)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    PipeRef pPipe = NULL;
    HandlerRef rdHnd = NULL, wrHnd = NULL;
    bool needsUnlock = false;
    bool rdAdopted = false;
    int fds[2];

    try(Pipe_Create(PIPE_BUF, &pPipe));
    try(PipeHandler_Create(pPipe, O_RDONLY, &rdHnd));
    try(PipeHandler_Create(pPipe, O_WRONLY, &wrHnd));

    mtx_lock(&pp->mtx);
    needsUnlock = true;
    try(HandlerTable_AdoptHandler(&pp->HandlerTable, rdHnd, 0, &fds[PIPE_FD_READ]));
    rdHnd = NULL;
    rdAdopted = true;
    try(HandlerTable_AdoptHandler(&pp->HandlerTable, wrHnd, 0, &fds[PIPE_FD_WRITE]));
    wrHnd = NULL;
    mtx_unlock(&pp->mtx);

    // The pipe handlers hold their own references to the pipe
    Object_Release(pPipe);

    // Hand the descriptors to the caller only once we've succeeded. We never
    // read them back from user space memory
    pa->fds[PIPE_FD_READ] = fds[PIPE_FD_READ];
    pa->fds[PIPE_FD_WRITE] = fds[PIPE_FD_WRITE];

    return EOK;

catch:
    // Only close the read descriptor if we actually installed it
    if (rdAdopted) {
        HandlerTable_CloseHandler(&pp->HandlerTable, fds[PIPE_FD_READ]);
    }
    if (needsUnlock) {
        mtx_unlock(&pp->mtx);
    }
    Object_Release(rdHnd);
    Object_Release(wrHnd);
    Object_Release(pPipe);
    
    return err;
}
