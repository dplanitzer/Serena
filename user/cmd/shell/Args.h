// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef Args_h
#define Args_h

#include "VM.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>


// Parses the arguments of a command.
//
// A command declares its parameters in a constant table and receives the values in a
// structure of its own. The name of the type of this structure has to be 'args_t':
//
// typedef struct args {
//     bool         noline;
//     arg_list_t   strs;
// } args_t;
//
// static ARG_DECL(params,
//     ARG_USAGE("echo [-n | --noline] <strings ...>"),
//
//     ARG_BOOL('n', "noline", noline, "Do not output a newline"),
//     ARG_VARARG(strs)
// );
//
// int cmd_echo(VM* _Nonnull vm, Frame* _Nonnull f)
// {
//     args_t args = {0};
//
//     if (!Frame_ParseArgs(vm, f, params, &args)) {
//         return 0;
//     }
//     ...
// }
//
// There are named and positional parameters. A named parameter is introduced by a label:
//
// --foo 10
// --foo=10
// --foo and --no-foo       (bool)
// -f 10
// -f=10
// -abc                     (same as -a -b -c)
//
// Only a word, i.e. an argument that starts with unquoted text, can be a label. '-5' is
// a number and not a label. All arguments after a '--' are values.
//
// The parser reads the arguments from the frame. It converts a value to the type of the
// parameter in place:
//
// - integer: accepts an integer. A word may have leading zeros
// - string: accepts everything except null, an array and a dictionary. The word null is fine though.
//           ARG_VARARG_STRINGS replaces an array with its elements
// - enum: accepts a string. See string
// - value: accepts everything and doesn't convert it
// - typed: used for the parameters of functions. Accepts a value of the given type. An
//          integer and a string follow the rules above
//
// The frame owns all strings and values that the parser returns.


enum {
    kArg_Bool,          // bool
    kArg_Integer,       // int
    kArg_Enum,          // int (index of the enum value)
    kArg_String,        // const char*
    kArg_Value,         // const Value*
    kArg_VarArg,        // arg_list_t
    kArg_Typed,         // const Value* (a value of the type 'id', see ValueType)
    kArg_TypedVarArg,   // const Value* (an array with values of the type 'id')
    kArg_Command,       // int (id of the command)
    kArg_Version,
    kArg_Usage,
    kArg_Prolog,
    kArg_End
};

enum {
    kArgFlag_Required = 1,
    kArgFlag_Strings = 2        // VarArg: convert all values to strings
};

typedef struct arg_param {
    uint8_t                                 type;
    uint8_t                                 flags;
    char                                    short_label;    // '\0' if there is none
    int16_t                                 id;             // Command, type of the value
    uint16_t                                offset;         // Offset of the variable in args_t
    const char* _Nullable                   long_label;     // Name of the command if this is a command
    const char* _Nullable                   help;           // Error message if this is a required positional parameter that is missing
    const char* _Nullable                   text;           // Name of the variable if this is a kArg_Typed or kArg_TypedVarArg
    const char* const _Nullable * _Nullable enum_strings;   // NULL terminated
} arg_param_t;

typedef struct arg_list {
    Value* _Nullable    values;
    size_t              count;
} arg_list_t;


// Declares a parameter table. It may have up to 32 entries.
#define ARG_DECL(__params_name, ...) \
const arg_param_t __params_name[] = { __VA_ARGS__, {kArg_End, 0, '\0', 0, 0, NULL, NULL, NULL, NULL} }


// Named parameters. '__var' is the name of a variable in args_t. The variable keeps its
// value if the user doesn't provide the parameter.
#define ARG_BOOL(__short_label, __long_label, __var, __help) \
{kArg_Bool, 0, __short_label, 0, offsetof(args_t, __var), __long_label, __help, NULL, NULL}

#define ARG_INT(__short_label, __long_label, __var, __help) \
{kArg_Integer, 0, __short_label, 0, offsetof(args_t, __var), __long_label, __help, NULL, NULL}

#define ARG_ENUM(__short_label, __long_label, __var, __strs, __help) \
{kArg_Enum, 0, __short_label, 0, offsetof(args_t, __var), __long_label, __help, NULL, __strs}

#define ARG_STRING(__short_label, __long_label, __var, __help) \
{kArg_String, 0, __short_label, 0, offsetof(args_t, __var), __long_label, __help, NULL, NULL}

#define ARG_VALUE(__short_label, __long_label, __var, __help) \
{kArg_Value, 0, __short_label, 0, offsetof(args_t, __var), __long_label, __help, NULL, NULL}


// Positional parameters. '__missing_help' is the error message if a required parameter
// is missing.
#define ARG_POSITIONAL_INT(__var) \
{kArg_Integer, 0, '\0', 0, offsetof(args_t, __var), NULL, NULL, NULL, NULL}

#define ARG_REQUIRED_POSITIONAL_INT(__var, __missing_help) \
{kArg_Integer, kArgFlag_Required, '\0', 0, offsetof(args_t, __var), NULL, __missing_help, NULL, NULL}

#define ARG_POSITIONAL_STRING(__var) \
{kArg_String, 0, '\0', 0, offsetof(args_t, __var), NULL, NULL, NULL, NULL}

#define ARG_REQUIRED_POSITIONAL_STRING(__var, __missing_help) \
{kArg_String, kArgFlag_Required, '\0', 0, offsetof(args_t, __var), NULL, __missing_help, NULL, NULL}

#define ARG_POSITIONAL_VALUE(__var) \
{kArg_Value, 0, '\0', 0, offsetof(args_t, __var), NULL, NULL, NULL, NULL}

#define ARG_REQUIRED_POSITIONAL_VALUE(__var, __missing_help) \
{kArg_Value, kArgFlag_Required, '\0', 0, offsetof(args_t, __var), NULL, __missing_help, NULL, NULL}

// Takes all remaining arguments. The first one ends the parsing of labels. So
// 'echo a -n' prints 'a -n'. The values are not converted.
#define ARG_VARARG(__var) \
{kArg_VarArg, 0, '\0', 0, offsetof(args_t, __var), NULL, NULL, NULL, NULL}

#define ARG_REQUIRED_VARARG(__var, __missing_help) \
{kArg_VarArg, kArgFlag_Required, '\0', 0, offsetof(args_t, __var), NULL, __missing_help, NULL, NULL}


// Same as ARG_VARARG, but converts all values to strings. See the conversion rules above.
#define ARG_VARARG_STRINGS(__var) \
{kArg_VarArg, kArgFlag_Strings, '\0', 0, offsetof(args_t, __var), NULL, NULL, NULL, NULL}


// Declares a command, e.g. the 'size' in 'file size <path>'. '__id' is stored in the
// variable if the user selects the command. All parameters up to the next command belong
// to this command. The parameters in front of the first command apply to all of them.
// The user has to select one of the commands if there is at least one.
#define ARG_COMMAND(__name, __var, __id, __usage, __help) \
{kArg_Command, 0, '\0', __id, offsetof(args_t, __var), __name, __help, __usage, NULL}


// Prints the text if the user passes -v or --version.
#define ARG_VERSION(__text) \
{kArg_Version, 0, 'v', 0, 0, "version", "Print version", __text, NULL}

// Text for the help page. Every command understands -h and --help.
#define ARG_USAGE(__text) \
{kArg_Usage, 0, '\0', 0, 0, NULL, NULL, __text, NULL}

#define ARG_PROLOG(__text) \
{kArg_Prolog, 0, '\0', 0, 0, NULL, NULL, __text, NULL}


// Parses the arguments of the frame 'f' and stores the values in 'args'. Returns true if
// the command should do its work. Returns false if the arguments are wrong or if the user
// has asked for help. The error or the help page was already printed and the exit status
// of the frame is set in this case. 'args' may be NULL if the command has no parameters.
extern bool Frame_ParseArgs(VM* _Nonnull vm, Frame* _Nonnull f, const arg_param_t* _Nonnull params, void* _Nullable args);

#endif  /* Args_h */
