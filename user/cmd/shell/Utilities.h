// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef Utilities_h
#define Utilities_h

#include "Errors.h"
#include "Interrupt.h"
#include <_noreturn.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <ext/math.h>
#include <serena/types.h>

// Prints an error message of the form "cmd: message" to stderr. 'cmd' may be a path. Only
// the last component is printed in this case. Commands use Frame_SetError() instead.
extern void command_error(const char* _Nonnull cmd, const char* _Nonnull format, ...);
extern void print_error(const char* _Nonnull cmd, const char* _Nullable path, int err);
extern const char* char_to_ascii(char ch, char buf[3]);

// Same as fopen(), but a relative path starts at the directory 'wd'. NULL means the current
// directory of the process.
extern FILE* _Nullable open_file(dir_t _Nullable wd, const char* _Nonnull path, const char* _Nonnull mode);

extern int read_contents_of_file(dir_t _Nullable wd, const char* _Nonnull path, char* _Nullable * _Nonnull pOutText, size_t* _Nullable pOutLength);

// Shows 'prompt' followed by "(y/n)" and waits until the user has entered y/Y or n/N.
// Returns true if the answer is yes. Ctrl-C and Ctrl-D mean no. Ctrl-C raises 'interrupt' too.
extern bool confirm_prompt(Interrupt* _Nonnull interrupt, const char* _Nonnull prompt);

// Sends the process event 'event' to the leader of our session. This is systemd in the
// session of a user. Returns 0 on success and -1 with errno set on failure.
extern int notify_session_leader(int event);

// Waits until this process is terminated.
_Noreturn extern void wait_forever(void);

// Stack space that is set aside for code that doesn't check the stack limit, e.g.
// the lexer, the commands and libc.
#define STACK_RESERVE   4096

// Nothing stops a vcpu from writing past the end of its stack. Recursive code has to
// make sure on its own that this doesn't happen. stack_limit() returns the address
// which the stack of the calling vcpu should not grow past and is_stack_low() returns
// true if the stack has reached this limit. The limit is only valid for the vcpu that
// has called stack_limit(). Returns NULL, which means no limit, if the bounds of the
// stack are not known.
extern const char* _Nullable stack_limit(void);
extern bool is_stack_low(const char* _Nullable limit);

#endif  /* Utilities_h */
