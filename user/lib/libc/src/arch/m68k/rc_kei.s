; SPDX-License-Identifier: MIT
;
; Copyright (c) 2025 Dietmar Planitzer
;

    include "../m68k-vbcc/__kei.i"


    xdef _rc_release


;-------------------------------------------------------------------------------
; bool rc_release(volatile ref_count_t* _Nonnull rc)
; Atomically releases a single strong reference and adjusts the retain count
; accordingly. Returns true if the retain count has reached zero and the caller
; should destroy the associated resources.
_rc_release:
    KEI_JMP KEI_rc_release
