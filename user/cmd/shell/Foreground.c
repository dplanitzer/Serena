// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Foreground.h"
#include <serena/clock.h>
#include <serena/fd.h>
#include <serena/process.h>
#include <serena/signal.h>
#include <serena/terminal.h>
#include <serena/vcpu.h>


static bool     gIsEnabled;
static bool     gIsInterrupted;
static pid_t    gShellGroup;


static void set_foreground_group(pid_t pgrp)
{
    // Fails if the terminal was hung up or the group is already gone. There's
    // nothing that we could do about it
    (void)fd_cntl(FD_STDIN, IOCMD_TTY_SET_FOREGROUND, pgrp);
}

static bool is_interrupt_pending(void)
{
    sigset_t sigs;

    return (sig_pending(&sigs) == 0 && (sigs & sig_bit(SIG_INTERRUPT)) != 0) ? true : false;
}

static void discard_interrupt(void)
{
    const sigset_t sigs = sig_bit(SIG_INTERRUPT);
    int signo;

    // Doesn't block because the signal is already pending
    if (is_interrupt_pending()) {
        (void)sig_wait(&sigs, 0, NULL, &signo);
    }
    gIsInterrupted = false;
}


void Foreground_Init(void)
{
    proc_basic_info_t info;
    pid_t pgrp;

    if (fd_cntl(FD_STDIN, IOCMD_TTY_FOREGROUND, &pgrp) != 0
        || proc_info(proc_self(), PROC_INFO_BASIC, &info) != 0
        || sig_route(SIG_ROUTE_ADD, SIG_INTERRUPT, SIG_TARGET_VCPU, VCPUID_MAIN) != 0) {
        return;
    }

    gShellGroup = info.pgrp;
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
        set_foreground_group(gShellGroup);
    }
}

void Foreground_End(void)
{
    if (gIsEnabled) {
        set_foreground_group(0);
        discard_interrupt();
    }
}

void Foreground_SetCommand(pid_t pgrp)
{
    if (gIsEnabled) {
        set_foreground_group((pgrp > 0) ? pgrp : gShellGroup);

        if (pgrp > 0 && Foreground_IsInterrupted()) {
            (void)sig_send(SIG_TARGET_PROC_GROUP, pgrp, SIG_INTERRUPT);
        }
    }
}

void Foreground_Suspend(void)
{
    if (gIsEnabled) {
        set_foreground_group(0);
    }
}

void Foreground_Resume(void)
{
    if (gIsEnabled) {
        set_foreground_group(gShellGroup);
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
    const sigset_t sigs = sig_bit(SIG_INTERRUPT);
    int signo;

    if (!gIsEnabled) {
        (void)clock_sleep(CLOCK_MONOTONIC, 0, dur);
    }
    else if (sig_wait(&sigs, 0, dur, &signo) == 0) {
        Foreground_Interrupt();
    }
}
