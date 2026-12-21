//
//  kernlib.c
//  diskimage
//
//  Created by Dietmar Planitzer on 3/12/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <ext/atomic.h>
#include <kpi/nanotime.h>


const nanotime_t NANOTIME_ZERO = {0l, 0l};
const nanotime_t NANOTIME_INF = {LONG_MAX, NSEC_PER_SEC-1l};


////////////////////////////////////////////////////////////////////////////////

#include <kern/errno.h>
#include <stdnoreturn.h>

// The messages go to stderr: abort() doesn't flush the stdio streams and a
// message in a buffered stdout would be lost


_Noreturn void _Try_bang_failed1(int lineno, const char* _Nonnull funcname, errno_t err)
{
    fprintf(stderr, "%s:%d: try failed [%d].\n", funcname, lineno, err);
    abort();
}

_Noreturn void _Try_bang_failed2(const char* _Nonnull filename, int lineno, const char* _Nonnull funcname, errno_t err)
{
    fprintf(stderr, "%s:%s:%d: try failed [%d].\n", filename, funcname, lineno, err);
    abort();
}

_Noreturn void _Try_bang_failed0(void)
{
    fputs("try failed\n", stderr);
    abort();
}


////////////////////////////////////////////////////////////////////////////////

#include <kern/kalloc.h>
#include <stdlib.h>


// Allocates memory from the kernel heap. Returns NULL if the memory could not be
// allocated. 'options' is a combination of the HEAP_ALLOC_OPTION_XXX flags.
errno_t kalloc_options(ssize_t nbytes, unsigned int options, void* _Nullable * _Nonnull pOutPtr)
{
    if ((options & KALLOC_OPTION_CLEAR) != 0) {
        *pOutPtr = calloc(1, nbytes);
    }
    else {
        *pOutPtr = malloc(nbytes);
    }

    return (*pOutPtr) ? EOK : ENOMEM;
}

// Frees kernel memory allocated with the kalloc() function.
void kfree(void* _Nullable ptr)
{
    free(ptr);
}


////////////////////////////////////////////////////////////////////////////////
#if 0
//XXX this is just a reference and not suitable for production use since its not
// actually atomic.
void atomic_int_store(volatile atomic_int* _Nonnull p, int val)
{
    p->value = val;
}

int atomic_int_load(volatile atomic_int* _Nonnull p)
{
    return p->value;
}


int atomic_int_exchange(volatile atomic_int* _Nonnull p, int op)
{
    const int old_val = p->value;

    p->value = op;
    return old_val;
}

bool atomic_int_compare_exchange_strong(volatile atomic_int* _Nonnull p, int* _Nonnull expected, int desired)
{
    if (p->value == expected->value) {
        p->value = desired;
        return true;
    }
    else {
        expected->value = p->value;
        return false;
    }
}

int atomic_int_fetch_add(volatile atomic_int* _Nonnull p, int op)
{
    const int old_val = p->value;

    p->value += op;
    return old_val;
}

int atomic_int_fetch_sub(volatile atomic_int* _Nonnull p, int op)
{
    const int old_val = p->value;

    p->value -= op;
    return old_val;
}

int atomic_int_fetch_or(volatile atomic_int* _Nonnull p, int op)
{
    const int old_val = p->value;

    p->value |= op;
    return old_val;
}

int atomic_int_fetch_xor(volatile atomic_int* _Nonnull p, int op)
{
    const int old_val = p->value;

    p->value ^= op;
    return old_val;
}

int atomic_int_fetch_and(volatile atomic_int* _Nonnull p, int op)
{
    const int old_val = p->value;

    p->value &= op;
    return old_val;
}
#endif
