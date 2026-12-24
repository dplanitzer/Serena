// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef ConsolePriv_h
#define ConsolePriv_h

#include <stdint.h>
#include <ext/__utf8.h>
#include <gd/gd.h>
#include "Console.h"
#include "Font.h"
#include "Geometry.h"
#include "TabStops.h"
#include "vtparser.h"


//
// Console/Terminal related reference documentation:
//
// <https://vt100.net/docs/vt510-rm/chapter4.html>
// <https://vt100.net/annarbor/aaa-ug/section6.html>
// <https://vt100.net/emu/dec_ansi_parser>
// <https://en.wikipedia.org/wiki/ANSI_escape_code>
// <https://en.wikipedia.org/wiki/VT52>
// <https://nvlpubs.nist.gov/nistpubs/Legacy/FIPS/fipspub86.pdf>
// <https://noah.org/python/pexpect/ANSI-X3.64.htm>
//


typedef enum ColorType {
    kColorType_RGB32,
    kColorType_Index
} ColorType;


// A color type
typedef struct Color {
    ColorType   tag;
    union {
        gd_rgb32_t  rgb32;
        int         index;
    }           u;
} Color;


#define Color_MakeRGB32(__r, __g, __b) \
    ((Color) {kColorType_RGB, .rgb = GD_RGB32_MAKE(__r, __g, __b)})


#define Color_MakeIndex(__idx) \
    ((Color) {kColorType_Index, { .index = __idx}})


typedef enum CompatibilityMode {
    kCompatibilityMode_VT52 = 0,
    kCompatibilityMode_VT52_AtariExtensions,
    kCompatibilityMode_VT100
} CompatibilityMode;
#define kCompatibilityMode_ANSI kCompatibilityMode_VT100


// Unimplemented functionality:
//  VT100:
//      - bell
//      - answerback message
//      - (DECSCLM) animated vs non-animated scroll
//      - (DECSTBM) scroll region
//      - (DECOM) origin
//      - (DECCOLM) columns per line (80 vs 132)
//      - (DECSCNM) screen background
//      - (LNM) linefeed/new line mode
//      - (KAM) keyboard action mode (questionable)
//      - (DECARM) auto repeat mode
//      - (SRM) local echo
//      - (DECCKM) cursor key mode
//      - (DECKPAM) application key mode
//      - (DECKPNM) numeric keypad mode
//      - (SCS) select character set
//      - (DECDHL) double-height line
//      - (DECSWL) single-width line
//      - (DECDWL) double-width line
//      - (MC) media copy
//      - (DECPEX) printer extent mode
//      - (DECPFF) print termination character
//      - (DECALN) screen alignment display
//      - (DECLL) keyboard indicator
//
//  VT52:
//      - (ESC =) keypad character selection
//      - (ESC >) keypad character selection
//      - (ESC F) enter graphics mode
//      - (ESC G) exit graphics mode
//      - (ESC ^) auto print on
//      - (ESC _) auto print off
//      - (ESC W) print controller on
//      - (ESC X) print controller off
//      - (ESC V) print cursor line
//      - (ESC ]) print screen


typedef enum CursorMovement {
    kCursorMovement_Clamp = 0,      // Insertion point movement is restricted to the screen area. No scrolling our auto-wrap is done.
    kCursorMovement_AutoWrap,       // Move the insertion point to the beginning of the next line if it moves past the right margin and scroll the screen content up a line if it moves past the bottom margin
    kCursorMovement_AutoScroll      // Horizontal insertion pointer is clamped and vertical movement will scroll the screen up/down if the insertion pointer moves past the bottom/top edge of the screen
} CursorMovement;


// The values are chosen based on the ANSI EL command
typedef enum ClearLineMode {
    kClearLineMode_ToEnd = 0,           // Clear from the cursor position to the end of the line
    kClearLineMode_ToBeginning = 1,     // Clear from the cursor position to the beginning of the line
    kClearLineMode_Whole = 2,           // Clear the whole line
} ClearLineMode;


// The values are chosen based on the ANSI ED command
typedef enum ClearScreenMode {
    kClearScreenMode_ToEnd = 0,             // Clear from the cursor position to the end of the screen
    kClearScreenMode_ToBeginning = 1,       // Clear from the cursor position to the beginning of the screen
    kClearScreenMode_Whole = 2,             // Clear the whole screen
    kClearScreenMode_WholeAndScrollback = 3 // Clear the whole screen and the scrollback buffer
} ClearScreenMode;


// Gx character sets
enum CharacterSet {
    kCharacterSet_G0 = 0,
    kCharacterSet_G1 = 1,
    kCharacterSet_G2 = 2,
    kCharacterSet_G3 = 3,
    kCharacterSet_Count = 4
};


// Character attributes/rendition state
typedef struct CharacterRendition {
    unsigned int    isBold:1;
    unsigned int    isDimmed:1;
    unsigned int    isItalic:1;
    unsigned int    isUnderlined:1;
    unsigned int    isBlink:1;
    unsigned int    isReverse:1;
    unsigned int    isHidden:1;
    unsigned int    isStrikethrough:1;
} CharacterRendition;


// Saved cursor state:
// - cursor position
// - cursor attributes
// - character set
// - origin mode
typedef struct SavedState {
    int                 gl;     // active character set for GL plane
    int                 x;
    int                 y;
    Color               backgroundColor;
    Color               foregroundColor;
    CharacterRendition  characterRendition;
} SavedState;


// Printed in place of an invalid UTF-8 byte sequence
#define UNICODE_REPLACEMENT_CHAR    0xfffd


// Big enough to hold the longest possible terminal report message and the
// trailing NUL.
#define MAX_MESSAGE_LENGTH 32


// The console object. It is only used by the vcpu that draws the output and thus
// it doesn't need a lock.
struct Console {
    vtparser_t                  vtparser;
    __utf8_state_t              utf8;       // UTF-8 decoder state of the output stream

    // Output that hasn't been processed yet. See Console_CountUpcomingScrolls()
    const unsigned char* _Nullable  ahead;
    const unsigned char* _Nullable  aheadEnd;

    int                         term_fd;    // Controller end of the terminal. Not owned by the console

    gd_device_t _Nullable       dev;
    gd_cmdbuf_t _Nullable       cmdbuf;
    gd_image_t _Nullable        framebuffer;
    gd_image_data_t             pixels;
    int                         pixelsWidth;
    int                         pixelsHeight;
    gd_image_t _Nullable        textCursorImage;
    gd_sprite_t _Nullable       textCursorSprite;
    
    Color                       backgroundColor;
    Color                       foregroundColor;
    CharacterRendition          characterRendition;
    int                         lineHeight;     // In pixels
    int                         characterWidth; // In pixels
    int                         gl;
    int                         gl_ss23;    // GL saved by SS2/SS3 code (< 0 -> no GL saved; >= 0 GL saved)
    const Font* _Nonnull        g[kCharacterSet_Count];
    TabStops                    hTabStops;
    Rect                        bounds;
    int                         x;
    int                         y;
    SavedState                  savedCursorState;
    CompatibilityMode           compatibilityMode;
    struct {
        unsigned int    isAutoWrapEnabled: 1;   // true if the cursor should move to the next line if printing a character would move it past the right margin
        unsigned int    isInsertionMode: 1;     // true if insertion mode is active; false if replace mode is active

        unsigned int    isTextCursorBlinkerEnabled:1;   // true if the text cursor should blink. Visibility is a separate state
        unsigned int    isTextCursorVisible:1;          // global text cursor visibility switch
        unsigned int    isTextCursorOn:1;               // true if text cursor blinking mode is/was enabled and the cursor is currently turned on
    }                           flags;
};



// Returns 0 on success and -1 with errno set on failure.
extern int Console_InitVideo(ConsoleRef _Nonnull self);
extern void Console_DeinitVideo(ConsoleRef _Nonnull self);

extern void Console_SetForegroundColor(ConsoleRef _Nonnull self, Color color);
extern void Console_SetBackgroundColor(ConsoleRef _Nonnull self, Color color);

#define Console_SetDefaultForegroundColor(__self) \
    Console_SetForegroundColor(__self, Color_MakeIndex(2)); /* Green */

#define Console_SetDefaultBackgroundColor(__self) \
    Console_SetBackgroundColor(__self, Color_MakeIndex(0)); /* Black */

extern void Console_UpdateCursorVisuals(ConsoleRef _Nonnull self);

extern void Console_DrawChar(ConsoleRef _Nonnull self, uint32_t ch, int x, int y);
extern void Console_CopyRect(ConsoleRef _Nonnull self, Rect srcRect, Point dstLoc);
extern void Console_FillRect(ConsoleRef _Nonnull self, Rect rect, char ch);


extern int Console_ResetState(ConsoleRef _Nonnull self);
extern void Console_ResetCharacterAttributes(ConsoleRef _Nonnull self);

extern void Console_ClearScreen(ConsoleRef _Nonnull self, ClearScreenMode mode);
extern void Console_ClearLine(ConsoleRef _Nonnull self, int y, ClearLineMode mode);
extern void Console_SaveCursorState(ConsoleRef _Nonnull self);
extern void Console_RestoreCursorState(ConsoleRef _Nonnull self);
extern void Console_MoveCursorTo(ConsoleRef _Nonnull self, int x, int y);
extern void Console_MoveCursor(ConsoleRef _Nonnull self, CursorMovement mode, int dx, int dy);
extern void Console_SetCompatibilityMode(ConsoleRef _Nonnull self, CompatibilityMode mode);
extern void Console_VT52_ParseByte(ConsoleRef _Nonnull self, vt52parse_action_t action, unsigned char b);
extern void Console_VT100_ParseByte(ConsoleRef _Nonnull self, vt500parse_action_t action, unsigned char b);

extern void Console_PostReport(ConsoleRef _Nonnull self, const char* msg);

extern void Console_PrintChar(ConsoleRef _Nonnull self, uint32_t ch);
extern void Console_Execute_BEL(ConsoleRef _Nonnull self);
extern void Console_Execute_HT(ConsoleRef _Nonnull self);
extern void Console_Execute_LF(ConsoleRef _Nonnull self);
extern void Console_Execute_BS(ConsoleRef _Nonnull self);
extern void Console_Execute_DEL(ConsoleRef _Nonnull self);
extern void Console_Execute_DCH(ConsoleRef _Nonnull self, int nChars);
extern void Console_Execute_IL(ConsoleRef _Nonnull self, int nLines);
extern void Console_Execute_DL(ConsoleRef _Nonnull self, int nLines);


//
// Text Cursors
//
extern const uint16_t gBlock4x8_Plane0[];
extern const uint16_t gBlock4x8_Plane1[];
extern const int gBlock4x8_Width;
extern const int gBlock4x8_Height;

extern const uint16_t gBlock4x4_Plane0[];
extern const uint16_t gBlock4x4_Plane1[];
extern const int gBlock4x4_Width;
extern const int gBlock4x4_Height;

#endif /* ConsolePriv_h */
