// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef Errors_h
#define Errors_h

#include <errno.h>


// The parser, the interpreter and their data structures return the shell's own
// 'int' error codes: 0 on success and an error code on failure. An error code is
// either one of the (negative) shell specific codes below or a (positive) EXXX
// constant from <errno.h>. These functions do not set errno.
//
// Do not mix this up with the standard C error model, where a function returns -1
// and sets errno. Note that -1 is the same as ESYNTAX. Code that calls a libc
// function has to pick up the error from errno and return this error code.

#define ESYNTAX         -1
#define EUNDERFLOW      -2
#define EUNDEFVAR       -3
#define EREDEFVAR       -4
#define ENOCMD          -5
#define ENOTIMPL        -6
#define ENOSCOPE        -7
#define ETYPEMISMATCH   -8
#define EDIVBYZERO      -9
#define ENOTLVALUE      -10
#define ENOASSIGN       -11
#define EIMMUTABLE      -12
#define ENOVAL          -13
#define EBREAK          -14
#define ECONTINUE       -15
#define ENOTLOOP        -16
#define EINTERRUPTED    -17     /* The user has pressed Ctrl-C */
#define ETOODEEP        -18     /* Not enough stack space left to go one nesting level deeper */
#define ESTACKOVERFLOW  -19     /* Too many values on the value stack */
#define ENOTCALL        -20     /* 'foo(1)' instead of 'foo (1)' or 'foo 1' */
#define ECMDFAILED      -21     /* A command has returned an exit status != 0 */
#define EINDEX          -22     /* There is no array element with this index */
#define ENOTQUOTED      -23     /* Unquoted text in an array, a dictionary or an index */
#define ERETURN         -24     /* Internal: a function returns to its caller */
#define ENOTFUN         -25     /* 'return' outside of a function */
#define EREDEFFUN       -26     /* A script declares a function twice */
#define EISBUILTIN      -27     /* A function has the name of a builtin command */
#define ENOTTOPLEVEL    -28     /* Function declaration inside of a block */
#define ENOPARAMTYPE    -29     /* Parameter without a type */
#define EUNKNOWNTYPE    -30     /* Unknown name of a type */
#define EOUTERVAR       -31     /* A function assigns to an outer variable without naming the scope */
#define ETOOMANYPARAMS  -32     /* A function declares too many parameters */
#define EPARAMORDER     -33     /* A required positional parameter follows an optional one */
#define ENOTLASTPARAM   -34     /* A parameter follows the one that takes the remaining arguments */
#define ETHROWN         -35     /* The script has executed a 'throw' */
#define EREDIRCOND      -36     /* '<' or '>' behind a command in a condition */
#define EREDIRNOTLAST   -37     /* Argument behind a redirection */
#define EREDIRTWICE     -38     /* Same stream is redirected more than once */
#define EREDIRPIPE      -39     /* A command in a pipe redirects a stream that is connected to another command */
#define ERESERVED       -40     /* Declaration of $input */
#define EINPUTUSED      -41     /* $input is a stream that was already read */
#define ERAISED         -42     /* The exception is already filled in */
#define ENOTELEMENTS    -43     /* Text instead of the elements of an array */
#define EFILEINUSE      -44     /* A stream is still reading from the file that should be written */
#define EASYNC          -45     /* '&' after something that isn't an expression with a value */
#define ETOOMANYJOBS    -46     /* Limit for the number of background commands reached */
#define EBKGVAR         -47     /* Background command assigns to a variable of the scope that has started it */
#define EBKGINPUT       -48     /* $input inside of a background command */
#define ENOMATCH        -49     /* No file matches a pattern */
#define ETOOMANYMATCHES -50     /* The value stack is too small for the files that match a pattern */
#define EREDIRPATTERN   -51     /* The path of a redirection is a pattern */

#define _EFIRST_SHELL   ESYNTAX
#define _ELAST_SHELL    EREDIRPATTERN

extern const char *shell_strerror(int err_no);

#endif  /* Errors_h */
