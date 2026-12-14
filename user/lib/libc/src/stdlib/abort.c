//
//  abort.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <stdlib.h>
#include <signal.h>
#include <serena/exception.h>

_Noreturn void abort(void)
{
    // Runs the SIGABRT handler or, with SIG_DFL, raises EXCPT_FORCED_ABORT
    raise(SIGABRT);

    // The handler returned or SIGABRT is ignored. abort() must not return:
    // terminate anyway. excpt_raise() does not look at the C signal handlers.
    excpt_raise(EXCPT_FORCED_ABORT, NULL);
    /* NOT REACHED */
}
