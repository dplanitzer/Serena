// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _FLOWTERM_PRIV_H
#define _FLOWTERM_PRIV_H 1

#include <flowterm.h>
#include <errno.h>
#include <stdbool.h>

// ft_getevent() generates these special event codes for well-known terminal
// reports that are handled by flowterm internally. All other terminal reports
// are mapped to the generic FT_EVT_REPORT event type and are made visible to
// the app.
#define _FT_EVT_CURSOR_POSITION 15
#define _FT_EVT_STATUS          16

#define _FT_MSK_CURSOR_POSITION (1u << (unsigned int)_FT_EVT_CURSOR_POSITION)
#define _FT_MSK_STATUS          (1u << (unsigned int)_FT_EVT_STATUS)


extern int  __ft_termin_fd;         // >= 0 if valid; -1 if not valid


// Terminal types. The type determines the syntax of the control sequences. Use the
// capabilities to find out whether the terminal supports a function. Don't compare
// types with < or > because terminals can't be ordered by what they are able to do.
#define _FT_TERM_NONE   0       // Not a terminal or an unknown one: plain text only
#define _FT_TERM_VT05   1
#define _FT_TERM_VT52   2
#define _FT_TERM_VT100  3

// Terminal capabilities. All terminals except _FT_TERM_NONE are able to move the
// cursor and to clear the screen.
#define _FT_CAP_STYLE       0x01    // Text styles
#define _FT_CAP_COLOR       0x02    // Foreground and background color
#define _FT_CAP_CURSOR      0x04    // Show/hide the cursor
#define _FT_CAP_AUTOWRAP    0x08    // Turn auto-wrap on/off
#define _FT_CAP_SAVE        0x10    // Save/restore the cursor
#define _FT_CAP_INSERT_MODE 0x20    // Insert mode
#define _FT_CAP_KEYPAD      0x40    // Keypad application mode
#define _FT_CAP_MOUSE       0x80    // Mouse events
#define _FT_CAP_REPORT      0x100   // Reports the cursor position and the status

extern int          __ft_term_type;
extern unsigned int __ft_term_caps;
extern int          __ft_term_columns;  // Used if nobody is able to tell us the screen size
extern int          __ft_term_rows;

#define __ft_hascap(__cap) \
((__ft_term_caps & (__cap)) != 0)

extern void __ft_config_term(void);


extern void __ft_config_termin(unsigned int flags);
extern bool __ft_isterm(FILE* _Nullable s);

extern void __ft_init_events(void);


#define _FT_ITOA_BUF_SIZE   5       // Longest possible digit sequence for a escape sequence parameter
#define _FT_ITOA_MAX        65535
#define _FT_ITOA_MIN        0

extern char* _Nonnull __ft_itoa(int val, char* _Nonnull buf);


// Work buffer to construct escape sequences to send them to the terminal. Large
// enough for the longest ft_style() sequence (all styles and resets plus two RGB
// colors)
#define _FT_OUTBUF_SIZE 128
extern char __ft_outbuf[_FT_OUTBUF_SIZE];

#endif /* _FLOWTERM_PRIV_H */
