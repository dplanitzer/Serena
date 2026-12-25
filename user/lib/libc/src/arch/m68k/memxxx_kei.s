; SPDX-License-Identifier: MIT
;
; Copyright (c) 2026 Dietmar Planitzer
;

    include "../m68k-vbcc/__kei.i"


    xdef _memcpy
    xdef _memmove
    xdef _memset


;-------------------------------------------------------------------------------
; void* _Nonnull memcpy(void* _Nonnull _Restrict dst, const void* _Nonnull _Restrict src, size_t n)
_memcpy:
    KEI_JMP KEI_memcpy


;-------------------------------------------------------------------------------
; void* _Nonnull memmove(void* _Nonnull dst, const void* _Nonnull src, size_t n)
_memmove:
    KEI_JMP KEI_memmove


;-------------------------------------------------------------------------------
; void* _Nonnull memset(void* _Nonnull dst, int c, size_t n)
_memset:
    KEI_JMP KEI_memset
