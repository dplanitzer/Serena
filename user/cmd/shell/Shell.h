// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef Shell_h
#define Shell_h

#include "Interpreter.h"
#include "Parser.h"

typedef struct Shell {
    rl_t _Nullable          lineReader;
    Parser* _Nonnull        parser;
    VM* _Nonnull            vm;
    InterpreterRef _Nonnull interpreter;
} Shell;
typedef Shell* ShellRef;


// Creates a shell instance. The shell will be interactive if 'isInteractive' is
// true. Otherwise the shell will not present a user interface and instead you
// should use RunContentsOfFile commands to execute shell scripts. Pass true for
// 'isLogin' if this is the login shell. The session of the user ends when it exits.
extern ShellRef _Nonnull Shell_Create(bool isInteractive, bool isLogin);

// Destroys the given shell instance.

extern void Shell_Destroy(ShellRef _Nullable self);

// Runs the main loop of an interactive shell. The shell uses a line reader to
// get the input from the user and it then parses and interprets the input before
// it loops around to get the next line. Blocks until the user explicitly exits
// the interactive shell. Only returns if the terminal can not be read anymore, in
// which case it returns -1 with errno set.
extern int Shell_Run(ShellRef _Nonnull self);

// Interprets the given string as a command or series of commands. Errors are
// reported to the user. Returns 0 on success and -1 if an error occurred.
extern int Shell_RunContentsOfString(ShellRef _Nonnull self, const char* _Nonnull str);

// Interprets the contents of the given file as a shell script and runs the commands
// in that script, line by line. Errors, including a failure to read the file,
// are reported to the user. Returns 0 on success and -1 if an error occurred.
extern int Shell_RunContentsOfFile(ShellRef _Nonnull self, const char* _Nonnull path);

#endif  /* Shell_h */
