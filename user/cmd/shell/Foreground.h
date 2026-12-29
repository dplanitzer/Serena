// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef Foreground_h
#define Foreground_h

#include <_cmndef.h>
#include <stdbool.h>
#include <ext/nanotime.h>
#include <serena/types.h>


// An interactive shell tells its terminal who should receive a Ctrl-C or Ctrl-\ :
//
// - nobody while the shell waits for the user to enter a line. The line editor
//   sees Ctrl-C as an ordinary character
// - the shell while it executes a line. This makes it possible to stop a loop
// - an external command, which runs in a process group of its own, while the
//   shell waits for it
//
// None of this applies to a non-interactive shell. It lives in the same process
// group as the commands that it runs and Ctrl-C terminates all of them. An
// interactive shell on a terminal that doesn't support foreground process groups
// works like this too, except that Ctrl-C does nothing.
//
// Ctrl-\ does the same as Ctrl-C if it is the shell that receives it. Ctrl-Z is turned
// off because the shell does not support job control.


// Enables foreground control if the terminal supports it. Only an interactive
// shell should call this.
extern void Foreground_Init(void);

// True if external commands should run in a process group of their own.
extern bool Foreground_IsEnabled(void);


// Marks the beginning and the end of the execution of a line.
extern void Foreground_Begin(void);
extern void Foreground_End(void);

// Makes the process group 'pgrp' of an external command the foreground process group.
// Interrupts the group right away if the user has pressed Ctrl-C while the command was
// loading. Returns the previous group of external commands, or 0 if this was the shell itself.
extern pid_t Foreground_BeginCommand(pid_t pgrp);

// Makes the process group 'previous' the foreground process group again. Does nothing if
// another group than 'pgrp' is in the foreground.
extern void Foreground_EndCommand(pid_t pgrp, pid_t previous);

// Undoes the changes that a command has made to the hot keys of the terminal.
extern void Foreground_RestoreHotKeys(void);

// Suspend turns Ctrl-C into an ordinary character for the line editor while a
// line is executing. Resume makes the shell the foreground process group again.
extern void Foreground_Suspend(void);
extern void Foreground_Resume(void);


// True if the execution of the current line should stop because the user has
// pressed Ctrl-C.
extern bool Foreground_IsInterrupted(void);

// Acts as if the user had pressed Ctrl-C.
extern void Foreground_Interrupt(void);

// Sleeps for the duration 'dur'. Ctrl-C ends the sleep early.
extern void Foreground_Sleep(const nanotime_t* _Nonnull dur);

#endif  /* Foreground_h */
