;
;  rshlsh64_kei.s
;  libc
;
;  Created by Dietmar Planitzer on 12/31/25.
;  Copyright © 2025 Dietmar Planitzer. All rights reserved.
;


    include "__kei.i"

    xdef __lshint64
    xdef __lshuint64
    xdef __rshsint64
    xdef __rshuint64


;-------------------------------------------------------------------------------
; long long _lshint64(long long x, int s)
__lshint64:
    KEI_JMP KEI_lsl64

;-------------------------------------------------------------------------------
; unsigned long long _lshuint64(unsigned long long x, int s)
__lshuint64:
    KEI_JMP KEI_lsl64

;-------------------------------------------------------------------------------
; long long _rshsint64(long long x, int s)
__rshsint64:
    KEI_JMP KEI_asr64

;-------------------------------------------------------------------------------
; unsigned long long _rshuint64(unsigned long long x, int s)
__rshuint64:
    KEI_JMP KEI_lsr64
