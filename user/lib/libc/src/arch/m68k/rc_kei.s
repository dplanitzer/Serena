; SPDX-License-Identifier: MIT
;
; Copyright (c) 2025 Dietmar Planitzer
;

    include <machine/m68k/kei.i>


    xdef _rc_release


;-------------------------------------------------------------------------------
; bool rc_release(volatile ref_count_t* _Nonnull rc)
; Atomically releases a single strong reference and adjusts the retain count
; accordingly. Returns true if the retain count has reached zero and the caller
; should destroy the associated resources.
_rc_release:
    inline
    cargs release_rc_ptr.l
        move.l  release_rc_ptr(sp), a0
        dc.w    RC_RELEASE
        rts
    einline
