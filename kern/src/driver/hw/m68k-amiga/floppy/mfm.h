// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef mfm_h
#define mfm_h

#include <_cmndef.h>
#include <stdint.h>
#include <stddef.h>

// All sizes are in terms of long words. The maximum size is 65535 long words.

// Decodes 2 * 'data_size' MFM long words from 'input' and writes 'data_size' long
// words to 'output'.
extern void mfm_decode_bits(const uint32_t* _Nonnull input, uint32_t* _Nonnull output, size_t data_size);

// Same as mfm_decode_bits() but also returns the checksum of the 2 * 'data_size'
// MFM long words in 'input'.
extern uint32_t mfm_decode_bits_checksum(const uint32_t* _Nonnull input, uint32_t* _Nonnull output, size_t data_size);

// Encodes 'data_size' long words from 'input' and writes 2 * 'data_size' MFM long
// words to 'output'. The clock bits are all 0.
extern void mfm_encode_bits(const uint32_t* _Nonnull input, uint32_t* _Nonnull output, size_t data_size);

// Replaces the clock bits in 'data' with the correct clock bits. Expects that
// there is one uint16_t in front of 'data'.
extern void mfm_adj_clock_bits(uint32_t* _Nonnull data, size_t data_size);

// Returns the checksum of 'data_size' MFM long words.
extern uint32_t mfm_checksum(const uint32_t* _Nonnull input, size_t data_size);

#endif /* mfm_h */
