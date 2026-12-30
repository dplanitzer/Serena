// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef Foreground_h
#define Foreground_h

#include "Interrupt.h"
#include <_cmndef.h>
#include <stdbool.h>
#include <serena/types.h>


// An interactive shell tells its terminal who should receive a Ctrl-C or Ctrl-\ :
//
// - nobody while the shell waits for the user to enter a line. The hot keys are turned
//   off and the line editor sees Ctrl-C as an ordinary character. The shell is still
//   the foreground process group. So the terminal suspends a background command that
//   tries to take the input away from the line editor
// - the shell while it executes a line. This makes it possible to stop a loop
// - an external command, which runs in a process group of its own, while the
//   shell waits for it
//
// None of this applies to a non-interactive shell. It lives in the same process
// group as the commands that it runs and Ctrl-C terminates all of them. An
// interactive shell on a terminal that doesn't support foreground process groups
// works like this too, except that Ctrl-C does nothing.
//
// Ctrl-\ does the same as Ctrl-C if it is the shell that receives it. Ctrl-Z is an
// ordinary character, except while the shell waits for a command that it is able to turn into
// a job.


// Enables foreground control if the terminal supports it. Only an interactive
// shell should call this. Ctrl-C and Ctrl-\ raise 'interrupt' from now on, which belongs to
// the VM that executes the lines. It has to stay valid as long as the shell is running.
extern void Foreground_Init(Interrupt* _Nonnull interrupt);

// True if external commands should run in a process group of their own.
extern bool Foreground_IsEnabled(void);


// Marks the beginning and the end of the execution of a line.
extern void Foreground_Begin(void);
extern void Foreground_End(void);

// Makes the process group 'pgrp' of an external command the foreground process group.
// Interrupts the group right away if the user has pressed Ctrl-C while the command was
// loading. Lets it continue if the terminal has suspended it because it has tried to read
// too early. Returns the previous group of external commands, or 0 if this was the shell itself.
extern pid_t Foreground_BeginCommand(pid_t pgrp);

// Makes the process group 'previous' the foreground process group again. Does nothing if
// another group than 'pgrp' is in the foreground.
extern void Foreground_EndCommand(pid_t pgrp, pid_t previous);

// Turns Ctrl-Z on. It suspends the commands of the foreground process group. Call
// Foreground_RestoreHotKeys() to turn it off again.
extern void Foreground_EnableSuspendKey(void);

// Undoes the changes that a command has made to the hot keys and flags of the terminal.
extern void Foreground_RestoreHotKeys(void);

// Suspend turns Ctrl-C into an ordinary character for the line editor while a
// line is executing. Resume goes back to the state before that.
extern void Foreground_Suspend(void);
extern void Foreground_Resume(void);

#endif  /* Foreground_h */
