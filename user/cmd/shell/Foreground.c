// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Foreground.h"
#include <string.h>
#include <serena/clock.h>
#include <serena/evm.h>
#include <serena/fd.h>
#include <serena/proc_event.h>
#include <serena/process.h>
#include <serena/tty.h>


static bool     gIsEnabled;
static bool     gIsInterrupted;
static int      gMonitor = -1;      // Receives PROC_EVT_INTERRUPT and PROC_EVT_QUIT
static pid_t    gShellGroup;
static tty_hotkey_t gHotKeys[TTY_HOTKEY_COUNT];

// NOTE: we ignore the errors of tty_setforeground(). It fails if the terminal was hung
// up or the group is already gone. There's nothing that we could do about it.


// Ctrl-\ does the same as Ctrl-C while the shell itself is in the foreground
static bool update_monitor(int op)
{
    evm_change_t chg[2];

    memset(chg, 0, sizeof(chg));
    chg[0].op = op;
    chg[0].type = EVM_SRC_PROC;
    chg[0].id = PROC_EVT_INTERRUPT;
    chg[1].op = op;
    chg[1].type = EVM_SRC_PROC;
    chg[1].id = PROC_EVT_QUIT;

    return (evm_update(gMonitor, chg, 2) == 2) ? true : false;
}

// Returns true if an interrupt has arrived before the time 'dur' is over. This consumes
// the interrupt and the monitor doesn't report another one until discard_interrupt()
// is called. So the caller has to remember it in 'gIsInterrupted'.
static bool wait_for_interrupt(const nanotime_t* _Nonnull dur)
{
    evm_event_t evts[2];

    return (evm_wait(gMonitor, evts, 2, 0, NULL, 0, dur) > 0) ? true : false;
}

static void discard_interrupt(void)
{
    // An interrupt may have arrived while the events were disabled. So enable them
    // first and then remove what is there. Removing disables them again
    do {
        (void)update_monitor(EVM_OP_ENABLE);
    } while (wait_for_interrupt(&NANOTIME_ZERO));

    gIsInterrupted = false;
}


// Undoes the changes that a command has made to the hot keys of the terminal.
static void restore_hotkeys(void)
{
    tty_hotkey_t keys[2 * TTY_HOTKEY_COUNT];

    if (tty_hotkeys(FD_STDIN, keys, TTY_HOTKEY_COUNT) != 0) {
        return;
    }

    // Remove the current hot keys and then add ours
    for (int i = 0; i < TTY_HOTKEY_COUNT; i++) {
        keys[i].action = TTY_ACTION_NONE;
        keys[TTY_HOTKEY_COUNT + i] = gHotKeys[i];
    }
    (void)tty_sethotkeys(FD_STDIN, keys, 2 * TTY_HOTKEY_COUNT);
    (void)tty_enablehotkeys(FD_STDIN, 1);
}


void Foreground_Init(void)
{
    proc_basic_info_t info;
    pid_t pgrp;

    if (tty_foreground(FD_STDIN, &pgrp) != 0
        || proc_info(proc_self(), PROC_INFO_BASIC, &info) != 0
        || tty_hotkeys(FD_STDIN, gHotKeys, TTY_HOTKEY_COUNT) != 0) {
        return;
    }

    gMonitor = evm_create(0);
    if (gMonitor == -1) {
        return;
    }
    if (!update_monitor(EVM_OP_ADD)) {
        (void)fd_close(gMonitor);
        gMonitor = -1;
        return;
    }

    gShellGroup = info.pgrp;

    // XXX we do not support job control yet. No one would be able to continue a stopped
    // command and we would wait for it forever
    for (int i = 0; i < TTY_HOTKEY_COUNT; i++) {
        if (gHotKeys[i].action == TTY_ACTION_STOP) {
            gHotKeys[i].byte = 0;
            gHotKeys[i].action = TTY_ACTION_NONE;
        }
    }
    restore_hotkeys();

    gIsEnabled = true;
    Foreground_End();
}

bool Foreground_IsEnabled(void)
{
    return gIsEnabled;
}


void Foreground_Begin(void)
{
    if (gIsEnabled) {
        // An interrupt that was sent just before the previous line ended may have
        // arrived late
        discard_interrupt();
        (void)tty_setforeground(FD_STDIN, gShellGroup);
    }
}

void Foreground_End(void)
{
    if (gIsEnabled) {
        (void)tty_setforeground(FD_STDIN, 0);
        discard_interrupt();
    }
}

void Foreground_SetCommand(pid_t pgrp)
{
    if (gIsEnabled) {
        if (pgrp <= 0) {
            // Do this before the hot keys start to apply to us
            restore_hotkeys();
        }
        (void)tty_setforeground(FD_STDIN, (pgrp > 0) ? pgrp : gShellGroup);

        if (pgrp > 0 && Foreground_IsInterrupted()) {
            (void)proc_sendevent(PROC_TARGET_GROUP, pgrp, PROC_EVT_INTERRUPT);
        }
    }
}

void Foreground_Suspend(void)
{
    if (gIsEnabled) {
        (void)tty_setforeground(FD_STDIN, 0);
    }
}

void Foreground_Resume(void)
{
    if (gIsEnabled) {
        (void)tty_setforeground(FD_STDIN, gShellGroup);
    }
}


bool Foreground_IsInterrupted(void)
{
    if (!gIsInterrupted && gIsEnabled) {
        gIsInterrupted = wait_for_interrupt(&NANOTIME_ZERO);
    }
    return gIsInterrupted;
}

void Foreground_Interrupt(void)
{
    gIsInterrupted = true;
}

void Foreground_Sleep(const nanotime_t* _Nonnull dur)
{
    if (!gIsEnabled) {
        (void)clock_sleep(CLOCK_MONOTONIC, 0, dur);
    }
    else if (!gIsInterrupted && wait_for_interrupt(dur)) {
        Foreground_Interrupt();
    }
}
