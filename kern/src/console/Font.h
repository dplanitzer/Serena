//
//  Font.h
//  kernel
//
//  Created by Dietmar Planitzer on 5/31/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#ifndef Font_h
#define Font_h

#include <_cmndef.h>
#include <stdint.h>


typedef struct Font {
    const char* glyphs;
    int8_t      bbox_width;
    int8_t      bbox_height;
    uint16_t    encoding[128];
} Font;


extern const Font kFont_VT100_US;
extern const Font kFont_VT100_UK;
extern const Font kFont_VT100_LDCS;

// Returns the glyph for the Unicode code point 'ch'. Code points U+0000 -
// U+007F are mapped through the font's encoding (the character set). The
// Latin-1 supplement (U+00A0 - U+00FF), box drawing (U+2500 - U+257F) and block
// element (U+2580 - U+259F) code points map directly to their glyphs. All other
// code points map to the replacement glyph '?'.
extern const char* _Nonnull Font_GetGlyph(const Font* _Nonnull self, uint32_t ch);

#define Font_GetFontWidth(__self) \
(__self)->bbox_width

#define Font_GetFontHeight(__self) \
(__self)->bbox_height

#endif /* Font_h */
