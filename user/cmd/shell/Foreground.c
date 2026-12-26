// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Foreground.h"
#include <serena/clock.h>
#include <serena/fd.h>
#include <serena/process.h>
#include <serena/signal.h>
#include <serena/tty.h>
#include <serena/vcpu.h>


static bool     gIsEnabled;
static bool     gIsInterrupted;
static pid_t    gShellGroup;
static tty_hotkey_t gHotKeys[TTY_HOTKEY_COUNT];

// Ctrl-\ does the same as Ctrl-C while the shell itself is in the foreground
#define INTERRUPT_SIGS  (sig_bit(SIG_INTERRUPT) | sig_bit(SIG_QUIT))

// NOTE: we ignore the errors of tty_setforeground(). It fails if the terminal was hung
// up or the group is already gone. There's nothing that we could do about it.


static bool is_interrupt_pending(void)
{
    sigset_t sigs;

    return (sig_pending(&sigs) == 0 && (sigs & INTERRUPT_SIGS) != 0) ? true : false;
}

static void discard_interrupt(void)
{
    const sigset_t sigs = INTERRUPT_SIGS;
    int signo;

    // Doesn't block because a signal is already pending
    while (is_interrupt_pending()) {
        if (sig_wait(&sigs, 0, NULL, &signo) != 0) {
            break;
        }
    }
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
        || tty_hotkeys(FD_STDIN, gHotKeys, TTY_HOTKEY_COUNT) != 0
        || sig_route(SIG_ROUTE_ADD, SIG_INTERRUPT, SIG_TARGET_VCPU, VCPUID_MAIN) != 0
        || sig_route(SIG_ROUTE_ADD, SIG_QUIT, SIG_TARGET_VCPU, VCPUID_MAIN) != 0) {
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
        // A signal that was sent just before the previous line ended may have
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
            (void)sig_send(SIG_TARGET_PROC_GROUP, pgrp, SIG_INTERRUPT);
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
        gIsInterrupted = is_interrupt_pending();
    }
    return gIsInterrupted;
}

void Foreground_Interrupt(void)
{
    gIsInterrupted = true;
}

void Foreground_Sleep(const nanotime_t* _Nonnull dur)
{
    const sigset_t sigs = INTERRUPT_SIGS;
    int signo;

    if (!gIsEnabled) {
        (void)clock_sleep(CLOCK_MONOTONIC, 0, dur);
    }
    else if (sig_wait(&sigs, 0, dur, &signo) == 0) {
        Foreground_Interrupt();
    }
}
