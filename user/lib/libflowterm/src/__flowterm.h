// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _FLOWTERM_PRIV_H
#define _FLOWTERM_PRIV_H 1

#include <flowterm.h>
#include <errno.h>
#include <stdbool.h>
#include <ext/__utf8.h>
#include <ext/queue.h>

// ft_getevent() generates these special event codes for well-known terminal
// reports that are handled by flowterm internally. All other terminal reports
// are mapped to the generic FT_EVT_REPORT event type and are made visible to
// the app.
#define _FT_EVT_CURSOR_POSITION 15
#define _FT_EVT_STATUS          16

#define _FT_MSK_CURSOR_POSITION (1u << (unsigned int)_FT_EVT_CURSOR_POSITION)
#define _FT_MSK_STATUS          (1u << (unsigned int)_FT_EVT_STATUS)


// Terminal types. The type determines the syntax of the control sequences. Use the
// capabilities to find out whether the terminal supports a function. Don't compare
// types with < or > because terminals can't be ordered by what they are able to do.
#define _FT_TERM_NONE   0       // Not a terminal or an unknown one: plain text only
#define _FT_TERM_VT05   1
#define _FT_TERM_VT52   2
#define _FT_TERM_VT100  3


struct ft_event_node {
    queue_node_t    node;
    ft_event_t      evt;
};

#define _FT_EVENT_NODE_COUNT    48
#define _FT_CSI_BUFFER_CAPACITY 128

// Event queue and state of the input parser. All fields are 0 except for the cache,
// which __ft_init_input() fills with all nodes
struct ft_input {
    queue_t                 evt_queue;
    queue_t                 evt_cache;
    struct ft_event_node    evt_nodes[_FT_EVENT_NODE_COUNT];
    __utf8_state_t          utf8;               // Character that we've only received in part so far (STATE_TEXT)
    char                    state;              // STATE_XXX
    bool                    csi_overflowed;
    short                   csi_buffer_index;
    char                    csi_buffer[_FT_CSI_BUFFER_CAPACITY + 1];    // +1 for trailing \0
};


// Work buffer to construct escape sequences to send them to the terminal. Large
// enough for the longest ft_style() sequence (all styles and resets plus two RGB
// colors)
#define _FT_OUTBUF_SIZE 128

struct ft_ctx {
    FILE* _Nullable             in;
    FILE* _Nonnull              out;
    struct ft_input* _Nullable  input;      // NULL if there is no input
    int                         in_fd;      // >= 0 if valid; -1 if there is no input
    unsigned int                in_flags;   // Current FT_NONBLOCKING state of 'in_fd'
    int                         type;       // _FT_TERM_XXX
    unsigned int                caps;       // FT_CAP_XXX
    int                         columns;    // Used if nobody is able to tell us the screen size
    int                         rows;
    unsigned int                mouse_cntl;
    char                        outbuf[_FT_OUTBUF_SIZE];
};

#define __ft_hascap(__self, __cap) \
(((__self)->caps & (__cap)) == (__cap))

extern void __ft_config_term(ft_ctx_t _Nonnull self);


extern void __ft_set_termin(ft_ctx_t _Nonnull self, FILE* _Nonnull stream, int fd);
extern void __ft_config_termin(ft_ctx_t _Nonnull self, unsigned int flags);
extern void __ft_reset_termin(ft_ctx_t _Nonnull self);
extern bool __ft_isterm(FILE* _Nullable s);

extern void __ft_init_input(struct ft_input* _Nonnull self);

extern int __ft_advance(ft_ctx_t _Nonnull self, int width);


#define _FT_ITOA_BUF_SIZE   5       // Longest possible digit sequence for a escape sequence parameter
#define _FT_ITOA_MAX        65535
#define _FT_ITOA_MIN        0

extern char* _Nonnull __ft_itoa(int val, char* _Nonnull buf);

#endif /* _FLOWTERM_PRIV_H */
