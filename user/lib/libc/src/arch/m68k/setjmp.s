;
;  arch/m68k/setjmp.s
;  libc
;
;  Created by Dietmar Planitzer on 8/26/23.
;  Copyright © 2023 Dietmar Planitzer. All rights reserved.
;

    xdef _setjmp
    xdef _longjmp


    clrso
; d0 is used for the setjmp() return value, so no need to save it.
; Note that we do not save volatile registers because the caller is required to
; save them anyway before doing a function call, if it depends on their values.
; The non-volatile FPU registers fp2 - fp7 are saved because user space code is
; compiled with -fpu=68881 and so a function between setjmp() and longjmp() may
; hold a caller's floating-point value in one of them. The FPU control and status
; registers are not part of the saved state.
;
; XXX should obfuscate the values in this by XORing them with a per vcpu value.
; XXX E.g. a value provided by the kernel and stored in a reserved register or so
cpu_d2              so.l    1       ; 4
cpu_d3              so.l    1       ; 4
cpu_d4              so.l    1       ; 4
cpu_d5              so.l    1       ; 4
cpu_d6              so.l    1       ; 4
cpu_d7              so.l    1       ; 4
cpu_a2              so.l    1       ; 4
cpu_a3              so.l    1       ; 4
cpu_a4              so.l    1       ; 4
cpu_a5              so.l    1       ; 4
cpu_a6              so.l    1       ; 4
cpu_a7              so.l    1       ; 4
cpu_pc              so.l    1       ; 4
cpu_fp2             so.x    1       ; 12
cpu_fp3             so.x    1       ; 12
cpu_fp4             so.x    1       ; 12
cpu_fp5             so.x    1       ; 12
cpu_fp6             so.x    1       ; 12
cpu_fp7             so.x    1       ; 12

cpu_SIZEOF         so
    ; must fit into the jmp_buf type defined in setjmp.h (32 longs)
    ifeq (cpu_SIZEOF <= 32*4)
        fail "jmp_buf struct size is incorrect."
    endif


;-------------------------------------------------------------------------------
; int setjmp(jmp_buf env)
_setjmp:
    cargs sj_env_ptr.l

    move.l  sj_env_ptr(sp), a0

    ; save the integer state. Note that a7 points to our return address
    movem.l d2-d7 / a2-a7, (a0)

    ; save PC
    move.l      0(sp), a1
    move.l      a1, cpu_pc(a0)

    ; save the floating-point state
    fmovem.x    fp2-fp7, cpu_fp2(a0)

    ; return 0
    moveq.l #0, d0
    rts


;-------------------------------------------------------------------------------
; void longjmp(jmp_buf env, int val)
_longjmp:
    cargs lj_env_ptr.l, lj_val.l

    move.l  lj_env_ptr(sp), a0

    ; get the return value and force it to 1 if 0 was passed
    move.l  lj_val(sp), d0
    bne.s   .1
    moveq.l #1, d0
.1:

    ; restore the floating-point state
    fmovem.x    cpu_fp2(a0), fp2-fp7

    ; restore the integer state. This sets sp to the value it had on entry to
    ; setjmp() where it pointed to setjmp()'s return address
    movem.l (a0), d2-d7 / a2-a7

    ; store the saved PC in the return address slot and return through it. This
    ; leaves sp exactly where a normal return from setjmp() would leave it
    move.l  cpu_pc(a0), (sp)
    rts
