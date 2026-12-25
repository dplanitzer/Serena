// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "kei.h"
#include <__crt.h>
#include <string.h>
#include <hal/cpu.h>
#include <hal/sys_desc.h>


// Set this to 1 to implement the user space atomics with Line A instructions instead
// of restartable sequences. Line A instructions are slower but the interrupt handlers
// don't have to know about them. This makes it easier to get the kernel up and running
// on a new platform. The restartable sequences may be used as soon as the interrupt
// handlers of the platform invoke RESTART_USER_ATOMIC. User space doesn't have to be
// rebuilt if this changes.
#ifndef CONFIG_ALINE_ATOMICS
#define CONFIG_ALINE_ATOMICS    0
#endif

#if CONFIG_ALINE_ATOMICS
#define USER_ATOMIC(__name) _ualn_##__name
#else
#define USER_ATOMIC(__name) _uras_##__name
#endif

extern void USER_ATOMIC(atomic_int_exchange)(void);
extern void USER_ATOMIC(atomic_int_compare_exchange_strong)(void);
extern void USER_ATOMIC(atomic_int_fetch_add)(void);
extern void USER_ATOMIC(atomic_int_fetch_sub)(void);
extern void USER_ATOMIC(atomic_int_fetch_or)(void);
extern void USER_ATOMIC(atomic_int_fetch_xor)(void);
extern void USER_ATOMIC(atomic_int_fetch_and)(void);
extern void USER_ATOMIC(rc_release)(void);


kei_func_t gKeiTable[KEI_Count];

void kei_init(void)
{
    const bool is060 = (cpu_68k_family(g_sys_desc->cpu_subtype) >= CPU_FAMILY_68060);

    gKeiTable[KEI_asr64] = (kei_func_t)_rshsint64;
    gKeiTable[KEI_lsr64] = (kei_func_t)_rshuint64;
    gKeiTable[KEI_lsl64] = (kei_func_t)_lshint64;

    // The _020 and _060 division functions are the same code
    gKeiTable[KEI_divs64] = (kei_func_t)_divsint64_020;
    gKeiTable[KEI_divu64] = (kei_func_t)_divuint64_020;
    gKeiTable[KEI_mods64] = (kei_func_t)_modsint64_020;
    gKeiTable[KEI_modu64] = (kei_func_t)_moduint64_020;
    gKeiTable[KEI_divmods64] = (kei_func_t)_divmods64;
    gKeiTable[KEI_divmodu64] = (kei_func_t)_divmodu64;

    gKeiTable[KEI_muls64_64] = (kei_func_t)(is060 ? _mulsint64_060 : _mulsint64_020);
    gKeiTable[KEI_mulu64_64] = (kei_func_t)(is060 ? _muluint64_060 : _muluint64_020);

    gKeiTable[KEI_uint64toflt64] = (kei_func_t)_uint64toflt64;
    gKeiTable[KEI_sint64toflt64] = (kei_func_t)_sint64toflt64;
    gKeiTable[KEI_flt64touint64] = (kei_func_t)_flt64touint64;
    gKeiTable[KEI_flt64tosint64] = (kei_func_t)_flt64tosint64;

    gKeiTable[KEI_memcpy] = (kei_func_t)memcpy;
    gKeiTable[KEI_memmove] = (kei_func_t)memmove;
    gKeiTable[KEI_memset] = (kei_func_t)memset;

    gKeiTable[KEI_atomic_int_exchange] = USER_ATOMIC(atomic_int_exchange);
    gKeiTable[KEI_atomic_int_compare_exchange_strong] = USER_ATOMIC(atomic_int_compare_exchange_strong);
    gKeiTable[KEI_atomic_int_fetch_add] = USER_ATOMIC(atomic_int_fetch_add);
    gKeiTable[KEI_atomic_int_fetch_sub] = USER_ATOMIC(atomic_int_fetch_sub);
    gKeiTable[KEI_atomic_int_fetch_or] = USER_ATOMIC(atomic_int_fetch_or);
    gKeiTable[KEI_atomic_int_fetch_xor] = USER_ATOMIC(atomic_int_fetch_xor);
    gKeiTable[KEI_atomic_int_fetch_and] = USER_ATOMIC(atomic_int_fetch_and);
    gKeiTable[KEI_rc_release] = USER_ATOMIC(rc_release);
}
