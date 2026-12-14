//
//  __ckd_op.c
//  libc, libsc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <stdbool.h>
#include <stdckdint.h>
#include <stddef.h>
#include <stdint.h>


// Always 0. The signedness tests of <stdckdint.h> use it as the condition of
// ?: and in a comparison so that vbcc evaluates them at runtime. With
// constants it gets the type of ?: and unsigned comparisons wrong
const int __ckd_zero = 0;


// The exact result of an operation as a sign and a magnitude. 'isHuge' is set
// if the magnitude doesn't fit into 64 bits. 'mag' holds its low 64 bits then.
typedef struct ckd_val {
    bool        isNeg;
    bool        isHuge;
    uint64_t    mag;
} ckd_val_t;


static ckd_val_t _ckd_from(uint64_t bits, bool isSigned)
{
    ckd_val_t v;

    v.isHuge = false;
    v.isNeg = (isSigned && (int64_t)bits < 0);
    v.mag = (v.isNeg) ? 0ull - bits : bits;
    return v;
}

// 64 x 64 -> 128 bit unsigned multiplication with 32 bit partial products
static void _ckd_umul128(uint64_t a, uint64_t b, uint64_t* _Nonnull pHi, uint64_t* _Nonnull pLo)
{
    const uint64_t a0 = a & 0xffffffffull, a1 = a >> 32;
    const uint64_t b0 = b & 0xffffffffull, b1 = b >> 32;
    const uint64_t p00 = a0 * b0;
    const uint64_t p01 = a0 * b1;
    const uint64_t p10 = a1 * b0;
    const uint64_t p11 = a1 * b1;
    const uint64_t mid = (p00 >> 32) + (p01 & 0xffffffffull) + (p10 & 0xffffffffull);

    *pLo = (mid << 32) | (p00 & 0xffffffffull);
    *pHi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
}

static ckd_val_t _ckd_add(ckd_val_t a, ckd_val_t b)
{
    ckd_val_t r;

    r.isHuge = false;
    if (a.isNeg == b.isNeg) {
        r.isNeg = a.isNeg;
        r.mag = a.mag + b.mag;
        r.isHuge = (r.mag < a.mag);     // carry out of 64 bits
    }
    else if (a.mag >= b.mag) {
        r.isNeg = a.isNeg;
        r.mag = a.mag - b.mag;
    }
    else {
        r.isNeg = b.isNeg;
        r.mag = b.mag - a.mag;
    }

    if (r.mag == 0 && !r.isHuge) {
        r.isNeg = false;
    }
    return r;
}

static ckd_val_t _ckd_mul(ckd_val_t a, ckd_val_t b)
{
    ckd_val_t r;
    uint64_t hi;

    _ckd_umul128(a.mag, b.mag, &hi, &r.mag);
    r.isHuge = (hi != 0);
    r.isNeg = (a.isNeg != b.isNeg) && (r.mag != 0 || r.isHuge);
    return r;
}

// Returns true if 'v' fits into a type with 'nbits' bits and signedness 'isSigned'
static bool _ckd_fits(ckd_val_t v, int nbits, bool isSigned)
{
    if (v.isHuge) {
        return false;
    }

    if (isSigned) {
        const uint64_t maxPos = (1ull << (nbits - 1)) - 1;     // 2^(N-1) - 1

        return (v.isNeg) ? (v.mag <= maxPos + 1) : (v.mag <= maxPos);
    }
    else {
        const uint64_t maxPos = (nbits == 64) ? ~0ull : (1ull << nbits) - 1;

        return (!v.isNeg && v.mag <= maxPos);
    }
}

// Implements ckd_add(), ckd_sub() and ckd_mul() of <stdckdint.h>. The operands
// are passed as 64 bit patterns together with the signedness of their types.
// The exact result is computed as a sign and a magnitude. Its two's complement
// value reduced to the width of the result type is stored in '*result'. That
// value only depends on the low 64 bits of the magnitude.
int __ckd_op(int op, void* _Nonnull result, size_t rsize, int rsigned, unsigned long long a, int asigned, unsigned long long b, int bsigned)
{
    const ckd_val_t va = _ckd_from(a, asigned);
    ckd_val_t vb = _ckd_from(b, bsigned);
    ckd_val_t r;

    switch (op) {
        case __CKD_SUB:
            if (vb.mag != 0) {
                vb.isNeg = !vb.isNeg;
            }
            r = _ckd_add(va, vb);
            break;

        case __CKD_MUL:
            r = _ckd_mul(va, vb);
            break;

        default:
            r = _ckd_add(va, vb);
            break;
    }

    const uint64_t bits = (r.isNeg) ? 0ull - r.mag : r.mag;
    switch (rsize) {
        case 1: *(uint8_t*)result = (uint8_t)bits; break;
        case 2: *(uint16_t*)result = (uint16_t)bits; break;
        case 4: *(uint32_t*)result = (uint32_t)bits; break;
        default: *(uint64_t*)result = bits; break;
    }

    return (_ckd_fits(r, (int)rsize * 8, rsigned != 0)) ? 0 : 1;
}
