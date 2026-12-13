//
//  setjmp.h
//  libc
//
//  Created by Dietmar Planitzer on 8/26/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#ifndef _SETJMP_H
#define _SETJMP_H 1

#if ___STDC_HOSTED__ != 1
#error "not supported in freestanding mode"
#endif

#include <_cmndef.h>
#include <_noreturn.h>

__CPP_BEGIN

// Holds d2 - d7, a2 - a7, the PC and fp2 - fp7. Must be at least as big as the
// saved state defined in arch/m68k/setjmp.s.
typedef unsigned long   jmp_buf[32];


extern int setjmp(jmp_buf env);
_Noreturn extern void longjmp(jmp_buf env, int val);

__CPP_END

#endif /* _SETJMP_H */
