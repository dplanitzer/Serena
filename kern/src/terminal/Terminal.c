// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Terminal.h"
#include <string.h>
#include <hal/clock.h>
#include <kern/cbuf.h>
#include <kern/kernlib.h>
#include <kpi/fd.h>
#include <kpi/proc_event.h>
#include <kpi/process.h>
#include <kpi/uid.h>
#include <process/ProcessManager.h>
#include <sched/cnd.h>
#include <sched/mtx.h>

// Must be powers of 2
#define INPUT_BUFFER_SIZE   512
#define OUTPUT_BUFFER_SIZE  2048

// The application end is reported as writable once this many bytes are free. The
// application would otherwise be woken up for every few bytes that the controller
// has read
#define WRITABLE_THRESHOLD  512

#define DEFAULT_COLUMNS     80
#define DEFAULT_ROWS        25

#define ASCII_CAN           24  /* Cancels an incomplete escape sequence */


// Default hot keys. The order must match the TTY_ACTION_XXX values
static const unsigned char g_default_hotkeys[TTY_HOTKEY_COUNT] = {
    0x03,   // Ctrl-C   TTY_ACTION_INTERRUPT
    0x1c,   // Ctrl-\   TTY_ACTION_QUIT
    0x1a,   // Ctrl-Z   TTY_ACTION_SUSPEND
    0x04,   // Ctrl-D   TTY_ACTION_EOF
    0x13,   // Ctrl-S   TTY_ACTION_XOFF
    0x11    // Ctrl-Q   TTY_ACTION_XON
};

final_class_ivars(Terminal, Object,
    mtx_t           mtx;
    cnd_t           inputCnd;       // Input is available or the foreground group or the flags have changed
    cnd_t           outputCnd;      // Output is available
    cnd_t           writerCnd;      // Output was read or discarded or the active writer is done or the foreground group or the flags have changed
    cbuf_t          input;
    cbuf_t          output;
    EventSource     applicationSource;  // Observed by those who monitor the application end
    EventSource     controllerSource;   // Observed by those who monitor the controller end
    unsigned int    outputReadCount;    // Number of output bytes that were read or discarded so far. Wraps around
    int             num;                // Constant
    pid_t           foregroundGroup;    // 0 -> none. See _set_foreground_group()
    tty_flags_t     flags;              // TTY_XXX
    tty_bounds_t    screen;
    unsigned char   hotKeys[TTY_HOTKEY_COUNT];  // The byte that triggers action i+1; 0 -> none
    bool            isWriterActive; // Writes are serialized since a write drops 'mtx' while it waits for space
    bool            isHungUp;
    bool            isOutputPaused; // XOFF. Only true while the hot keys are turned on and there is an XON hot key
);


errno_t Terminal_Create(int num, TerminalRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    TerminalRef self;

    try(Object_Create(class(Terminal), 0, (void**)&self));

    mtx_init(&self->mtx);
    cnd_init(&self->inputCnd);
    cnd_init(&self->outputCnd);
    cnd_init(&self->writerCnd);
    EventSource_Init(&self->applicationSource);
    EventSource_Init(&self->controllerSource);
    self->num = num;
    self->screen.columns = DEFAULT_COLUMNS;
    self->screen.rows = DEFAULT_ROWS;
    memcpy(self->hotKeys, g_default_hotkeys, sizeof(self->hotKeys));
    self->flags = TTY_DFLT_FLAGS;
    try(cbuf_init(&self->input, INPUT_BUFFER_SIZE));
    try(cbuf_init(&self->output, OUTPUT_BUFFER_SIZE));

    *pOutSelf = self;
    return EOK;

catch:
    Object_Release(self);
    *pOutSelf = NULL;
    return err;
}

void Terminal_deinit(TerminalRef _Nonnull self)
{
    EventSource_Deinit(&self->controllerSource);
    EventSource_Deinit(&self->applicationSource);
    cbuf_deinit(&self->output);
    cbuf_deinit(&self->input);
    cnd_deinit(&self->writerCnd);
    cnd_deinit(&self->outputCnd);
    cnd_deinit(&self->inputCnd);
    mtx_deinit(&self->mtx);
}

// Tells the controller that there is output that it can read. Does nothing while the
// output is paused.
static void _output_available(TerminalRef _Nonnull _Locked self)
{
    cnd_broadcast(&self->outputCnd);
    if (!self->isOutputPaused) {
        EventSource_PostReadable(&self->controllerSource, cbuf_readable(&self->output), 0);
    }
}

// Tells the applications that there is space for more output or that it is the turn
// of the next writer.
static void _output_space_available(TerminalRef _Nonnull _Locked self)
{
    cnd_broadcast(&self->writerCnd);
    if (!self->isWriterActive) {
        EventSource_PostWritable(&self->applicationSource, cbuf_writable(&self->output), 0);
    }
}

int Terminal_GetNumber(TerminalRef _Nonnull self)
{
    return self->num;
}

void Terminal_Hangup(TerminalRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    self->isHungUp = true;
    cnd_broadcast(&self->inputCnd);
    cnd_broadcast(&self->outputCnd);
    cnd_broadcast(&self->writerCnd);
    EventSource_Post(&self->applicationSource, 0);
    mtx_unlock(&self->mtx);
}

bool Terminal_IsHungUp(TerminalRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    const bool r = self->isHungUp;
    mtx_unlock(&self->mtx);

    return r;
}

void Terminal_GetScreenSize(TerminalRef _Nonnull self, tty_bounds_t* _Nonnull scr)
{
    mtx_lock(&self->mtx);
    *scr = self->screen;
    mtx_unlock(&self->mtx);
}

errno_t Terminal_SetScreenSize(TerminalRef _Nonnull self, const tty_bounds_t* _Nonnull scr)
{
    const tty_bounds_t new_scr = *scr;

    if (new_scr.columns <= 0 || new_scr.rows <= 0) {
        return EINVAL;
    }

    mtx_lock(&self->mtx);
    const bool hasChanged = (new_scr.columns != self->screen.columns || new_scr.rows != self->screen.rows);
    const pid_t pgrp = self->foregroundGroup;
    self->screen = new_scr;
    mtx_unlock(&self->mtx);

    // Don't hold our lock while sending the event. It doesn't matter if the group is
    // gone in the meantime
    if (hasChanged && pgrp != 0) {
        (void)ProcessManager_SendEvent(gProcessManager, UID_ROOT, PROC_TARGET_GROUP, pgrp, PROC_EVT_WIN_CHANGE);
    }

    return EOK;
}


// Throws away the output that the controller hasn't read yet. This may cut an escape
// sequence in half and thus we tell the controller to cancel it. Does not wake up
// blocked writers and drainers.
static void _discard_output(TerminalRef _Nonnull _Locked self)
{
    self->outputReadCount += cbuf_readable(&self->output);
    cbuf_clear(&self->output);
    cbuf_put(&self->output, ASCII_CAN);
    _output_available(self);
}


static void _resume_output(TerminalRef _Nonnull _Locked self)
{
    if (self->isOutputPaused) {
        self->isOutputPaused = false;
        _output_available(self);
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Hot Keys

#define hot_key(__self, __action) \
(__self)->hotKeys[(__action) - 1]

// True if 'byte' may be a hot key: control characters except escape. Everything else is
// part of UTF-8 or escape sequences.
static bool is_hot_key_byte(unsigned char byte)
{
    return ((byte > 0 && byte < 0x20 && byte != 0x1b) || byte == 0x7f) ? true : false;
}

static bool _is_hot_keys_active(TerminalRef _Nonnull _Locked self)
{
    return (self->flags & TTY_HOTKEYS) != 0 && self->foregroundGroup != 0;
}

// Returns the action that 'byte' triggers right now.
static int _get_hot_key_action(TerminalRef _Nonnull _Locked self, unsigned char byte)
{
    if (!is_hot_key_byte(byte)) {
        return TTY_ACTION_NONE;
    }

    // Paused output can always be resumed. Otherwise the terminal would appear to be
    // dead if the foreground process group goes away while the output is paused
    if (self->isOutputPaused && byte == hot_key(self, TTY_ACTION_XON)) {
        return TTY_ACTION_XON;
    }

    if (_is_hot_keys_active(self)) {
        for (int i = 0; i < TTY_HOTKEY_COUNT; i++) {
            if (self->hotKeys[i] == byte) {
                return i + 1;
            }
        }
    }

    return TTY_ACTION_NONE;
}

errno_t Terminal_GetHotKeys(TerminalRef _Nonnull self, tty_hotkey_t* _Nonnull keys, size_t nkeys)
{
    if (nkeys < TTY_HOTKEY_COUNT) {
        return ERANGE;
    }

    mtx_lock(&self->mtx);
    for (int i = 0; i < TTY_HOTKEY_COUNT; i++) {
        keys[i].byte = self->hotKeys[i];
        keys[i].action = (self->hotKeys[i] != 0) ? i + 1 : TTY_ACTION_NONE;
    }
    mtx_unlock(&self->mtx);

    return EOK;
}

errno_t Terminal_SetHotKeys(TerminalRef _Nonnull self, const tty_hotkey_t* _Nonnull keys, size_t nkeys)
{
    decl_try_err();
    unsigned char new_keys[TTY_HOTKEY_COUNT];

    mtx_lock(&self->mtx);

    // Work on a copy so that nothing changes if one of the entries isn't valid
    memcpy(new_keys, self->hotKeys, sizeof(new_keys));

    for (size_t k = 0; k < nkeys; k++) {
        const tty_hotkey_t key = keys[k];

        if (key.byte == 0 && key.action == TTY_ACTION_NONE) {
            continue;
        }
        if (!is_hot_key_byte(key.byte) || key.action > TTY_HOTKEY_COUNT) {
            err = EINVAL;
            break;
        }

        // A byte triggers at most one action
        for (int i = 0; i < TTY_HOTKEY_COUNT; i++) {
            if (new_keys[i] == key.byte) {
                new_keys[i] = 0;
            }
        }
        if (key.action != TTY_ACTION_NONE) {
            new_keys[key.action - 1] = key.byte;
        }
    }

    if (err == EOK) {
        memcpy(self->hotKeys, new_keys, sizeof(new_keys));
        if (hot_key(self, TTY_ACTION_XON) == 0) {
            _resume_output(self);
        }
    }

    mtx_unlock(&self->mtx);

    return err;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Flags and Foreground Group

// Wakes up everyone who may have to wait because of being in the background.
static void _wakeup_applications(TerminalRef _Nonnull _Locked self)
{
    cnd_broadcast(&self->inputCnd);
    cnd_broadcast(&self->writerCnd);
}

errno_t Terminal_SetFlags(TerminalRef _Nonnull self, int op, tty_flags_t flags, tty_flags_t* _Nonnull pOldFlags)
{
    decl_try_err();
    const tty_flags_t mod_flags = flags & TTY_MODMASK;

    mtx_lock(&self->mtx);

    const tty_flags_t old_flags = self->flags;
    tty_flags_t new_flags = old_flags;

    switch (op) {
        case _FD_FOP_NOP:
            break;

        case FD_FOP_ADD:
            new_flags |= mod_flags;
            break;

        case FD_FOP_REMOVE:
            new_flags &= ~mod_flags;
            break;

        case FD_FOP_REPLACE:
            new_flags = mod_flags;
            break;

        default:
            err = EINVAL;
            break;
    }

    if (new_flags != old_flags) {
        self->flags = new_flags;
        if ((new_flags & TTY_HOTKEYS) == 0) {
            _resume_output(self);
        }
        _wakeup_applications(self);
    }

    mtx_unlock(&self->mtx);

    *pOldFlags = old_flags;
    return err;
}

static void _set_foreground_group(TerminalRef _Nonnull _Locked self, pid_t pgrp)
{
    if (self->foregroundGroup != pgrp) {
        self->foregroundGroup = pgrp;
        _wakeup_applications(self);
    }
}

// Returns true if the process group 'pgrp' may not read (TTY_BKG_READ) or write
// (TTY_BKG_WRITE) right now because it is in the background.
static bool _is_background_group(TerminalRef _Nonnull _Locked self, pid_t pgrp, tty_flags_t flag)
{
    return (self->flags & flag) != 0 && self->foregroundGroup != 0 && self->foregroundGroup != pgrp && !self->isHungUp;
}

// Tells the process group 'pgrp' that it is in the background and has tried to read
// (TTY_BKG_READ) or write (TTY_BKG_WRITE). Returns false if the group is no longer in the
// background. Note that this function temporarily drops the terminal lock.
static bool _notify_background_group(TerminalRef _Nonnull _Locked self, pid_t pgrp, tty_flags_t flag)
{
    const pid_t fg = self->foregroundGroup;
    const int event = (flag == TTY_BKG_READ) ? PROC_EVT_BKG_READ : PROC_EVT_BKG_WRITE;

    // Don't hold our lock while sending the event. See _notify_foreground_group(). The
    // event takes effect when the caller returns to user space
    mtx_unlock(&self->mtx);
    const bool isGone = (ProcessManager_ValidateProcessGroup(gProcessManager, fg, 0) == ESRCH) ? true : false;
    if (!isGone) {
        (void)ProcessManager_SendEvent(gProcessManager, UID_ROOT, PROC_TARGET_GROUP, pgrp, event);
    }
    mtx_lock(&self->mtx);

    // No one would be able to use the terminal if the foreground process group has
    // terminated and nobody has selected a new one
    if (isGone && self->foregroundGroup == fg) {
        _set_foreground_group(self, 0);
    }

    if (_is_background_group(self, pgrp, flag)) {
        return true;
    }

    if (!isGone) {
        // The group was moved to the foreground while we were sending the event. Nobody
        // would let it continue if the event has arrived after that
        mtx_unlock(&self->mtx);
        (void)ProcessManager_SendEvent(gProcessManager, UID_ROOT, PROC_TARGET_GROUP, pgrp, PROC_EVT_RESUME);
        mtx_lock(&self->mtx);
    }
    return false;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Application End

// Returns the number of bytes in the input buffer that are in front of the first EOF
// hot key. Doesn't look at more than 'max' bytes.
static size_t _count_input(TerminalRef _Nonnull _Locked self, size_t max)
{
    const unsigned char eof_byte = hot_key(self, TTY_ACTION_EOF);
    const size_t count = __min(max, cbuf_readable(&self->input));

    if (eof_byte != 0 && _is_hot_keys_active(self)) {
        for (size_t i = 0; i < count; i++) {
            const size_t idx = __cbuf_mask_index(&self->input, self->input.readIdx + i);

            if ((unsigned char)self->input.data[idx] == eof_byte) {
                return i;
            }
        }
    }

    return count;
}

// Moves up to 'nBytesToRead' bytes from the input buffer to 'buf'. Stops in front of an
// EOF hot key. The hot key stays in the buffer in this case so that the next read finds
// it. Removes the hot key, returns 0 and sets 'pOutIsEof' to true if it is the first
// byte in the buffer.
static ssize_t _get_input(TerminalRef _Nonnull _Locked self, void* _Nonnull buf, ssize_t nBytesToRead, bool* _Nonnull pOutIsEof)
{
    const size_t count = _count_input(self, (size_t)nBytesToRead);

    if (count == 0 && !cbuf_empty(&self->input)) {
        cbuf_drop(&self->input, 1);
        *pOutIsEof = true;
    }
    else {
        *pOutIsEof = false;
    }

    return (ssize_t)cbuf_gets(&self->input, buf, count);
}

errno_t Terminal_Read(TerminalRef _Nonnull self, void* _Nonnull buf, ssize_t nBytesToRead, bool allowBlocking, pid_t pgrp, ssize_t* _Nonnull nOutBytesRead)
{
    decl_try_err();
    ssize_t nBytesRead = 0;
    bool isEof;

    if (nBytesToRead > 0) {
        mtx_lock(&self->mtx);

        for (;;) {
            // Check this every time. We may have lost the foreground while we were
            // waiting and the input is meant for someone else now
            if (_is_background_group(self, pgrp, TTY_BKG_READ)) {
                if (!_notify_background_group(self, pgrp, TTY_BKG_READ)) {
                    continue;
                }
            }
            else {
                nBytesRead = _get_input(self, buf, nBytesToRead, &isEof);
                if (nBytesRead > 0 || isEof || self->isHungUp) {
                    break;
                }
            }

            if (!allowBlocking) {
                err = EAGAIN;
                break;
            }

            if ((err = cnd_wait_abortable(&self->inputCnd, &self->mtx)) != EOK) {
                break;
            }
        }

        mtx_unlock(&self->mtx);
    }

    *nOutBytesRead = nBytesRead;
    return err;
}

errno_t Terminal_Write(TerminalRef _Nonnull self, const void* _Nonnull buf, ssize_t nBytesToWrite, bool allowBlocking, pid_t pgrp, ssize_t* _Nonnull nOutBytesWritten)
{
    decl_try_err();
    ssize_t nBytesWritten = 0;
    bool amWriter = false;

    if (nBytesToWrite > 0) {
        mtx_lock(&self->mtx);

        for (;;) {
            if (self->isHungUp) {
                err = EIO;
                break;
            }

            // Wait for our turn before we write the first byte. A write that has already
            // started is completed even if we lose the foreground. The other writers
            // would have to wait for us otherwise
            if (!amWriter) {
                if (_is_background_group(self, pgrp, TTY_BKG_WRITE)) {
                    if (!_notify_background_group(self, pgrp, TTY_BKG_WRITE)) {
                        continue;
                    }
                }
                else if (!self->isWriterActive) {
                    self->isWriterActive = true;
                    amWriter = true;
                }
            }

            if (amWriter) {
                const size_t nChunkSize = cbuf_puts(&self->output, &((const char*)buf)[nBytesWritten], nBytesToWrite - nBytesWritten);

                if (nChunkSize > 0) {
                    nBytesWritten += nChunkSize;
                    _output_available(self);

                    if (nBytesWritten == nBytesToWrite) {
                        break;
                    }
                }
            }

            if (!allowBlocking) {
                err = EAGAIN;
                break;
            }

            if ((err = cnd_wait_abortable(&self->writerCnd, &self->mtx)) != EOK) {
                break;
            }
        }

        if (amWriter) {
            self->isWriterActive = false;
            // Broadcast: a single woken waiter could be aborted and leave the
            // others waiting
            _output_space_available(self);
        }
        mtx_unlock(&self->mtx);
    }

    *nOutBytesWritten = nBytesWritten;
    return (nBytesWritten > 0) ? EOK : err;
}

errno_t Terminal_Drain(TerminalRef _Nonnull self)
{
    decl_try_err();

    mtx_lock(&self->mtx);

    // Wait for the bytes that are pending right now instead of an empty buffer.
    // Otherwise someone else who keeps writing could make us wait forever
    const unsigned int target = self->outputReadCount + cbuf_readable(&self->output);

    while ((int)(target - self->outputReadCount) > 0) {
        if (self->isHungUp) {
            err = EIO;
            break;
        }

        if ((err = cnd_wait_abortable(&self->writerCnd, &self->mtx)) != EOK) {
            break;
        }
    }

    mtx_unlock(&self->mtx);

    return err;
}

errno_t Terminal_Discard(TerminalRef _Nonnull self, int mask)
{
    if (mask == 0 || (mask & ~(TTY_DISCARD_INPUT | TTY_DISCARD_OUTPUT)) != 0) {
        return EINVAL;
    }

    mtx_lock(&self->mtx);
    if ((mask & TTY_DISCARD_INPUT) != 0) {
        cbuf_clear(&self->input);
    }
    if ((mask & TTY_DISCARD_OUTPUT) != 0 && !cbuf_empty(&self->output)) {
        _discard_output(self);
        _output_space_available(self);
    }
    mtx_unlock(&self->mtx);

    return EOK;
}

pid_t Terminal_GetForegroundGroup(TerminalRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    const pid_t pgrp = self->foregroundGroup;
    mtx_unlock(&self->mtx);

    return pgrp;
}

errno_t Terminal_SetForegroundGroup(TerminalRef _Nonnull self, pid_t pgrp, pid_t sid)
{
    decl_try_err();

    if (pgrp < 0) {
        return EINVAL;
    }
    if (pgrp > 0) {
        err = ProcessManager_ValidateProcessGroup(gProcessManager, pgrp, sid);
    }

    if (err == EOK) {
        mtx_lock(&self->mtx);
        _set_foreground_group(self, pgrp);
        mtx_unlock(&self->mtx);
    }

    return err;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Controller End

errno_t Terminal_ReadOutput(TerminalRef _Nonnull self, void* _Nonnull buf, ssize_t nBytesToRead, const nanotime_t* _Nonnull deadline, ssize_t* _Nonnull nOutBytesRead)
{
    decl_try_err();
    const nanotime_t dl = *deadline;
    ssize_t nBytesRead = 0;
    nanotime_t now;

    if (nBytesToRead > 0) {
        mtx_lock(&self->mtx);

        for (;;) {
            if (!self->isOutputPaused) {
                nBytesRead = (ssize_t)cbuf_gets(&self->output, buf, nBytesToRead);
            }
            if (nBytesRead > 0) {
                self->outputReadCount += nBytesRead;
                _output_space_available(self);
                break;
            }

            clock_gettime(g_mono_clock, &now);
            if (nanotime_ge(&now, &dl)) {
                err = (nanotime_isset(&dl)) ? ETIMEDOUT : EAGAIN;
                break;
            }

            err = cnd_timedwait_abortable(&self->outputCnd, &self->mtx, &dl);
            if (err != EOK && err != ETIMEDOUT) {
                break;
            }
            // Output may have arrived at the same time as the timeout. Check
            // the buffer one more time
            err = EOK;
        }

        mtx_unlock(&self->mtx);
    }

    *nOutBytesRead = nBytesRead;
    return err;
}

// Adds all of 'buf' to the input buffer or nothing at all. This way a key that
// produces an escape sequence is never cut in half.
static void _put_input(TerminalRef _Nonnull _Locked self, const char* _Nonnull buf, size_t nbytes)
{
    if (nbytes > 0 && cbuf_writable(&self->input) >= nbytes) {
        cbuf_puts(&self->input, buf, nbytes);
        cnd_broadcast_with_boost(&self->inputCnd, VCPU_PRI_HIGHEST);
        EventSource_PostReadable(&self->applicationSource, cbuf_readable(&self->input), VCPU_PRI_HIGHEST);
    }
}

// Sends the process event of the hot key 'action' to the foreground process group.
// Returns false if the group is gone, which makes the hot key ordinary input. Note that
// this function temporarily drops the terminal lock.
static bool _notify_foreground_group(TerminalRef _Nonnull _Locked self, int action)
{
    const pid_t pgrp = self->foregroundGroup;
    int event;

    switch (action) {
        case TTY_ACTION_INTERRUPT:  event = PROC_EVT_INTERRUPT; break;
        case TTY_ACTION_QUIT:       event = PROC_EVT_QUIT; break;
        default:                    event = PROC_EVT_SUSPEND; break;
    }

    if (action != TTY_ACTION_SUSPEND) {
        // Discard the output because the user would otherwise have to wait until
        // all of it has been drawn. Do it before we send the event. Someone who
        // reacts to the termination of the group (e.g. the shell) may write to the
        // terminal as soon as the event has been sent and this output must not
        // get lost
        self->isOutputPaused = false;
        _discard_output(self);
    }

    // Don't hold our lock while sending the event. The receivers may be
    // about to close the terminal. Blocked writers wake up after the event
    // so that they don't fill up the output buffer again. We send it as root so that
    // it reaches the group no matter which user it runs as
    mtx_unlock(&self->mtx);
    const errno_t err = ProcessManager_SendEvent(gProcessManager, UID_ROOT, PROC_TARGET_GROUP, pgrp, event);
    mtx_lock(&self->mtx);

    if (action != TTY_ACTION_SUSPEND) {
        _output_space_available(self);
    }

    if (err == ESRCH) {
        if (self->foregroundGroup == pgrp) {
            _set_foreground_group(self, 0);
        }
        return false;
    }

    return true;
}

void Terminal_WriteInput(TerminalRef _Nonnull self, const void* _Nonnull buf, ssize_t nBytesToWrite)
{
    const char* p = buf;
    ssize_t start = 0;

    mtx_lock(&self->mtx);

    for (ssize_t i = 0; i < nBytesToWrite; i++) {
        const int action = _get_hot_key_action(self, (unsigned char)p[i]);

        switch (action) {
            case TTY_ACTION_INTERRUPT:
            case TTY_ACTION_QUIT:
                if (_notify_foreground_group(self, action)) {
                    cbuf_clear(&self->input);
                    start = i + 1;
                }
                break;

            case TTY_ACTION_SUSPEND:
                if (_notify_foreground_group(self, action)) {
                    _put_input(self, &p[start], i - start);
                    start = i + 1;
                }
                break;

            case TTY_ACTION_XOFF:
            case TTY_ACTION_XON:
                _put_input(self, &p[start], i - start);
                start = i + 1;

                if (action == TTY_ACTION_XON) {
                    _resume_output(self);
                }
                else if (hot_key(self, TTY_ACTION_XON) != 0) {
                    // The user wouldn't be able to resume the output without an XON key
                    self->isOutputPaused = true;
                }
                break;

            default:
                // Ordinary input. This includes the EOF hot key: it has to stay in line
                // with the rest of the input. See _get_input()
                break;
        }
    }

    _put_input(self, &p[start], nBytesToWrite - start);

    mtx_unlock(&self->mtx);
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Events

errno_t Terminal_GetEventSource(TerminalRef _Nonnull self, int end, evm_change_t* _Nonnull chg, EventSource* _Nullable * _Nonnull pOutSource)
{
    if (chg->min_read != 0 || chg->min_write != 0) {
        return EINVAL;
    }
    if (end == kTerminalEnd_Controller && (chg->events & FD_EVT_WRITABLE) != 0) {
        return EINVAL;
    }

    chg->min_read = 1;
    chg->min_write = WRITABLE_THRESHOLD;

    *pOutSource = (end == kTerminalEnd_Application) ? &self->applicationSource : &self->controllerSource;
    return EOK;
}

bool Terminal_QueryEvents(TerminalRef _Nonnull self, int end, const EventRegistration* _Nonnull reg, evm_event_t* _Nonnull evt)
{
    unsigned int events = 0;
    size_t nReadable = 0, nWritable = 0;

    mtx_lock(&self->mtx);

    if (end == kTerminalEnd_Application) {
        if (self->isHungUp) {
            events |= FD_EVT_HANGUP;
        }
        else if (!self->isWriterActive) {
            nWritable = cbuf_writable(&self->output);
        }

        nReadable = _count_input(self, INPUT_BUFFER_SIZE);
        if ((reg->events & FD_EVT_READABLE) != 0 && !cbuf_empty(&self->input)) {
            events |= FD_EVT_READABLE;
        }
        if ((reg->events & FD_EVT_WRITABLE) != 0 && nWritable >= reg->min_write) {
            events |= FD_EVT_WRITABLE;
        }
    }
    else {
        if (!self->isOutputPaused) {
            nReadable = cbuf_readable(&self->output);
        }
        if ((reg->events & FD_EVT_READABLE) != 0 && nReadable > 0) {
            events |= FD_EVT_READABLE;
        }
    }

    mtx_unlock(&self->mtx);

    evt->events = events;
    evt->data[0] = (intptr_t)nReadable;
    evt->data[1] = (intptr_t)nWritable;
    return events != 0;
}


class_func_defs(Terminal, Object,
override_func_def(deinit, Terminal, Object)
);
