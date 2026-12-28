// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/exception.h>
#include <serena/_syscall.h>


int excpt_sethandler(int flags, const excpt_handler_t* _Nullable handler, excpt_handler_t* _Nullable old_handler)
{
    return (int)_syscall3(SC_excpt_sethandler, flags, handler, old_handler);
}
