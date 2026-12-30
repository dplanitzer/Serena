// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Errors.h"
#include <string.h>


const char *shell_strerror(int err_no)
{
    static const char* gErrorDescs[] = {
        /*EREDIRPATTERN*/   "The path of a redirection can not be a pattern",
        /*ETOOMANYMATCHES*/ "Too many files match. Use 'glob' to get them as an array",
        /*ENOMATCH*/        "No file matches. Use quotes if this is not a pattern",
        /*EBKGINPUT*/       "A background command can not use the '$input' of the function that has started it",
        /*EBKGVAR*/         "A background command can not change an outer variable",
        /*ETOOMANYJOBS*/    "Too many background commands",
        /*EASYNC*/          "Only a command, a pipe or a block can run in the background",
        /*EFILEINUSE*/      "'load' is still reading from this file",
        /*ENOTELEMENTS*/    "Expected an array. Use 'lines' to split text into lines",
        /*ERAISED*/         "Exception",
        /*EINPUTUSED*/      "The input has already been read",
        /*ERESERVED*/       "'$input' is always the input of a pipe",
        /*EREDIRPIPE*/      "Only the last command in a pipe can redirect its output and only the first one its input",
        /*EREDIRTWICE*/     "Input or output is redirected more than once",
        /*EREDIRNOTLAST*/   "A redirection has to follow the last argument",
        /*EREDIRCOND*/      "Put the command in parentheses to compare or redirect its output here",
        /*ETHROWN*/         "Exception",
        /*ENOTLASTPARAM*/   "The parameter with the remaining arguments has to be the last one",
        /*EPARAMORDER*/     "A required parameter can not follow an optional one",
        /*ETOOMANYPARAMS*/  "Too many parameters",
        /*EOUTERVAR*/       "A function has to use '$script:' or '$global:' to change an outer variable",
        /*EUNKNOWNTYPE*/    "Unknown type",
        /*ENOPARAMTYPE*/    "A parameter needs a type",
        /*ENOTTOPLEVEL*/    "A function can not be declared inside of a block",
        /*EISBUILTIN*/      "There is a builtin command with this name",
        /*EREDEFFUN*/       "Function redefinition",
        /*ENOTFUN*/         "Not inside a function",
        /*ERETURN*/         "Return",
        /*ENOTQUOTED*/      "Text needs quotes and a command needs parentheses here",
        /*EINDEX*/          "Index out of range",
        /*ECMDFAILED*/      "Command failed",
        /*ENOTCALL*/        "Missing space between command name and '('",
        /*ESTACKOVERFLOW*/  "Stack overflow",
        /*ETOODEEP*/        "Nested too deeply",
        /*EINTERRUPTED*/    "Interrupted",
        /*ENOTLOOP*/        "Not inside a loop body",
        /*ECONTINUE*/       "Continue",
        /*EBREAK*/          "Break",
        /*ENOVAL*/          "No value",
        /*EIMMUTABLE*/      "Immutable variable",
        /*ENOASSIGN*/       "Invalid type for assignment",
        /*ENOTLVALUE*/      "Not an lvalue",
        /*EDIVBYZERO*/      "Division by zero",
        /*ETYPEMISMTACH*/   "Type mismatch",
        /*ENOSCOPE*/        "Unknown scope",
        /*ENOTIMPL*/        "Not implemented",
        /*ENOCMD*/          "Unknown command",
        /*EREDEFVAR*/       "Variable redefinition",
        /*EUNDEFVAR*/       "Undefined variable",
        /*EUNDERFLOW*/      "Stack underflow",
        /*ESYNTAX*/         "Syntax error",
    };

    if (err_no >= _ELAST_SHELL && err_no <= _EFIRST_SHELL) {
        return gErrorDescs[err_no - _ELAST_SHELL];
    } else {
        return (const char*)strerror(err_no);
    }
}