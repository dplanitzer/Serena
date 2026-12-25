; SPDX-License-Identifier: MIT
;
; Copyright (c) 2026 Dietmar Planitzer
;

        ifnd KEI_I_LIBC
KEI_I_LIBC  set 1

    xref ___gKeiTab


; Kernel express interface table indexes. Must match kpi/kei.h
KEI_asr64           equ 0
KEI_lsr64           equ 1
KEI_lsl64           equ 2
KEI_divs64          equ 3
KEI_divu64          equ 4
KEI_mods64          equ 5
KEI_modu64          equ 6
KEI_divmods64       equ 7
KEI_divmodu64       equ 8
KEI_muls64_64       equ 9
KEI_mulu64_64       equ 10
KEI_memcpy          equ 11
KEI_memmove         equ 12
KEI_memset          equ 13
KEI_uint64toflt64   equ 14
KEI_sint64toflt64   equ 15
KEI_flt64touint64   equ 16
KEI_flt64tosint64   equ 17
KEI_atomic_int_exchange                 equ 18
KEI_atomic_int_compare_exchange_strong  equ 19
KEI_atomic_int_fetch_add                equ 20
KEI_atomic_int_fetch_sub                equ 21
KEI_atomic_int_fetch_or                 equ 22
KEI_atomic_int_fetch_xor                equ 23
KEI_atomic_int_fetch_and                equ 24
KEI_rc_release                          equ 25


; KEI_JMP <index>
; Jumps to the kernel function at the kei table index <index>. The arguments stay
; on the stack where the caller put them and the kernel function returns directly
; to the caller. Trashes a0 (a scratch register).
KEI_JMP macro
        move.l  ___gKeiTab, a0
        move.l  (\1)*4(a0), a0
        jmp     (a0)
        endm

        endif
