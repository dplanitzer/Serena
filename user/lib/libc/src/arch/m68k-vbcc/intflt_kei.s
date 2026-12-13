;
;  intflt_kei.s
;  libc
;
;  Created by Dietmar Planitzer on 5/29/26.
;  Copyright © 2026 Dietmar Planitzer. All rights reserved.
;


    include "__kei.i"

    xdef __uint64toflt64
    xdef __sint64toflt64
    xdef __flt64touint64
    xdef __flt64tosint64


;-------------------------------------------------------------------------------
; double _uint64toflt64(unsigned long long x)
__uint64toflt64:
    KEI_JMP KEI_uint64toflt64

;-------------------------------------------------------------------------------
; double _sint64toflt64(long long x)
__sint64toflt64:
    KEI_JMP KEI_sint64toflt64

;-------------------------------------------------------------------------------
; unsigned long long _flt64touint64(double x)
__flt64touint64:
    KEI_JMP KEI_flt64touint64

;-------------------------------------------------------------------------------
; long long _flt64tosint64(double x)
__flt64tosint64:
    KEI_JMP KEI_flt64tosint64
