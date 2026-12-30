// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Foreground.h"
#include <string.h>
#include <serena/evm.h>
#include <serena/fd.h>
#include <serena/proc_event.h>
#include <serena/process.h>
#include <serena/tty.h>


static bool     gIsEnabled;
static Interrupt* _Weak gInterrupt; // Receives PROC_EVT_INTERRUPT and PROC_EVT_QUIT
static pid_t    gShellGroup;
static pid_t    gCommandGroup;      // Group of the external command in the foreground. 0 if it is the shell
static tty_hotkey_t gHotKeys[TTY_HOTKEY_COUNT];
static tty_flags_t gFlags;
static tty_hotkey_t gSuspendKey = {0x1a, TTY_ACTION_SUSPEND}; // Ctrl-Z

// NOTE: we ignore the errors of tty_setforeground(). It fails if the terminal was hung
// up or the group is already gone. There's nothing that we could do about it.


// Ctrl-\ does the same as Ctrl-C while the shell itself is in the foreground
static bool register_events(void)
{
    evm_change_t chg[5];

    memset(chg, 0, sizeof(chg));
    chg[0].op = EVM_OP_ADD;
    chg[0].type = EVM_SRC_PROC;
    chg[0].id = PROC_EVT_INTERRUPT;
    chg[1].op = EVM_OP_ADD;
    chg[1].type = EVM_SRC_PROC;
    chg[1].id = PROC_EVT_QUIT;
    // Ctrl-Z would suspend us if it is pressed at the wrong time and nobody would resume us
    chg[2].op = EVM_OP_ADD;
    chg[2].type = EVM_SRC_PROC;
    chg[2].id = PROC_EVT_SUSPEND;
    // Same if a builtin command in the background uses the terminal while an external
    // command is in the foreground. It has to wait until we are back in the foreground
    chg[3].op = EVM_OP_ADD;
    chg[3].type = EVM_SRC_PROC;
    chg[3].id = PROC_EVT_BKG_READ;
    chg[4].op = EVM_OP_ADD;
    chg[4].type = EVM_SRC_PROC;
    chg[4].id = PROC_EVT_BKG_WRITE;

    return (evm_cntl(gInterrupt->monitor, chg, 5) == 5) ? true : false;
}


// Undoes the changes that a command has made to the hot keys and flags of the terminal.
// Turns the hot keys on.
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
    (void)tty_setflags(FD_STDIN, FD_FOP_REPLACE, gFlags | TTY_HOTKEYS);
}

// Turns the hot keys off so that the line editor receives all keys.
static void begin_line_editing(void)
{
    (void)tty_setflags(FD_STDIN, FD_FOP_REMOVE, TTY_HOTKEYS);
    (void)tty_setforeground(FD_STDIN, gShellGroup);
}

static void end_line_editing(void)
{
    (void)tty_setforeground(FD_STDIN, (gCommandGroup != 0) ? gCommandGroup : gShellGroup);
    (void)tty_setflags(FD_STDIN, FD_FOP_ADD, TTY_HOTKEYS);
}


void Foreground_Init(Interrupt* _Nonnull interrupt)
{
    proc_basic_info_t info;

    gFlags = tty_flags(FD_STDIN);
    if (gFlags < 0
        || tty_foreground(FD_STDIN) < 0
        || proc_info(proc_self(), PROC_INFO_BASIC, &info) != 0
        || tty_hotkeys(FD_STDIN, gHotKeys, TTY_HOTKEY_COUNT) != 0) {
        return;
    }

    if (Interrupt_CreateMonitor(interrupt) != 0) {
        return;
    }
    gInterrupt = interrupt;
    if (!register_events()) {
        Interrupt_DestroyMonitor(interrupt);
        return;
    }
    interrupt->hasProcEvents = true;

    gShellGroup = info.pgrp;

    // Only turned on if we are able to deal with it. See Foreground_EnableSuspendKey()
    for (int i = 0; i < TTY_HOTKEY_COUNT; i++) {
        if (gHotKeys[i].action == TTY_ACTION_SUSPEND) {
            gSuspendKey.byte = gHotKeys[i].byte;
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
        Interrupt_Clear(gInterrupt);
        gCommandGroup = 0;
        end_line_editing();
    }
}

void Foreground_End(void)
{
    if (gIsEnabled) {
        begin_line_editing();
        Interrupt_Clear(gInterrupt);
    }
}

pid_t Foreground_BeginCommand(pid_t pgrp)
{
    const pid_t previous = gCommandGroup;

    if (gIsEnabled) {
        gCommandGroup = pgrp;
        (void)tty_setforeground(FD_STDIN, pgrp);
        Interrupt_ResumeSuspended(gInterrupt, pgrp);

        if (Interrupt_IsRaised(gInterrupt)) {
            (void)proc_sendevent(PROC_TARGET_GROUP, pgrp, PROC_EVT_INTERRUPT);
        }
    }

    return previous;
}

void Foreground_EndCommand(pid_t pgrp, pid_t previous)
{
    if (gIsEnabled && gCommandGroup == pgrp) {
        gCommandGroup = previous;
        if (previous == 0 || tty_setforeground(FD_STDIN, previous) != 0) {
            gCommandGroup = 0;
            (void)tty_setforeground(FD_STDIN, gShellGroup);
        }
    }
}

void Foreground_EnableSuspendKey(void)
{
    if (gIsEnabled) {
        (void)tty_sethotkeys(FD_STDIN, &gSuspendKey, 1);
    }
}

void Foreground_RestoreHotKeys(void)
{
    if (gIsEnabled) {
        restore_hotkeys();
    }
}

void Foreground_Suspend(void)
{
    if (gIsEnabled) {
        begin_line_editing();
    }
}

void Foreground_Resume(void)
{
    if (gIsEnabled) {
        end_line_editing();
    }
}
