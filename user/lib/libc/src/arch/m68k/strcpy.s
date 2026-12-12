;
;  arch/m68k/strcpy.s
;  libc, libsc
;
;  Created by Dietmar Planitzer on 2/28/26.
;  Copyright © 2026 Dietmar Planitzer. All rights reserved.
;

    xdef _strcpy


;-------------------------------------------------------------------------------
; char * _Nonnull strcpy(char * _Nonnull _Restrict dst, const char * _Nonnull _Restrict src)
_strcpy:
    cargs dst.l, src.l

    move.l  src(sp), a0
    move.l  dst(sp), a1
    move.l  a1, d0

    ; copy 'src', including its terminating '\0', to the destination
.1:
    move.b  (a0)+, (a1)+
    bne.s   .1
    rts
