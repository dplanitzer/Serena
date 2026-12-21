;
;  sqrt.s
;  libm
;
;  Created by Dietmar Planitzer on 12/20/26.
;  Copyright © 2026 Dietmar Planitzer. All rights reserved.
;

    xdef _sqrt
    xdef _sqrtf


; The FPU returns a NaN and raises the invalid exception if x is negative. The
; openlibm versions can't do this because vbcc folds the expression that they
; use to generate the NaN to 0.

;-------------------------------------------------------------------------------
; double sqrt(double x)
_sqrt:
    fsqrt.d 4(sp), fp0
    rts


;-------------------------------------------------------------------------------
; float sqrtf(float x)
_sqrtf:
    fsqrt.s 4(sp), fp0
    rts
