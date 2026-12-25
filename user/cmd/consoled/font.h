// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef font_h
#define font_h

#include <_cmndef.h>
#include <stdint.h>


struct font {
    const char* glyphs;
    int8_t      bbox_width;
    int8_t      bbox_height;
    uint16_t    encoding[128];
};


extern const struct font font_vt100_us;
extern const struct font font_vt100_uk;
extern const struct font font_vt100_ldcs;
extern const struct font font_vt52_gfx;

// Returns the glyph for the Unicode code point 'ch'. Code points U+0000 -
// U+007F are mapped through the font's encoding (the character set). The
// Latin-1 supplement (U+00A0 - U+00FF), box drawing (U+2500 - U+257F) and block
// element (U+2580 - U+259F) code points map directly to their glyphs. All other
// code points map to the replacement glyph '?'.
extern const char* _Nonnull font_glyph(const struct font* _Nonnull fp, uint32_t ch);

#define font_width(__fp) \
(__fp)->bbox_width

#define font_height(__fp) \
(__fp)->bbox_height

#endif /* font_h */
