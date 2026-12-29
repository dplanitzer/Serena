// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Args.h"
#include "Utilities.h"
#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <ext/stdio.h>


typedef enum ParseResult {
    kParse_Ok,
    kParse_Error,       // The error was printed
    kParse_Done         // Printed the help page or the version. The command should not do anything
} ParseResult;


typedef struct ArgParser {
    VM* _Nonnull                vm;
    Frame* _Nonnull             frame;
    char* _Nullable             dst;                // NULL if there are no parameters
    size_t                      argIdx;             // Next argument

    const arg_param_t* _Nonnull params;
    size_t                      firstCmdIdx;        // First command or the end of the table if there is none
    size_t                      begin;              // Active parameters: either the global ones or the ones of the selected command
    size_t                      end;
    size_t                      posIdx;             // Next parameter to consider for a positional argument
    uint32_t                    appeared;           // Bit is set if the parameter with this index appeared
    bool                        hasCommands;
    bool                        isCommandSelected;
    bool                        isLabelAllowed;
} ArgParser;


#define is_positional(__p) \
((__p)->short_label == '\0' && (__p)->long_label == NULL)

#define var_ptr(__self, __type, __p) \
((__type*)((__self)->dst + (__p)->offset))


////////////////////////////////////////////////////////////////////////////////
// Help
////////////////////////////////////////////////////////////////////////////////

static int print_texts(FILE* _Nonnull out, const arg_param_t* _Nonnull p, int type, const char* _Nonnull first, const char* _Nonnull other)
{
    int count = 0;

    for (; p->type != kArg_End; p++) {
        if (p->type == type) {
            fiprintf(out, "%s%s\n", (count == 0) ? first : other, p->text);
            count++;
        }
    }

    return count;
}

static int label_width(const arg_param_t* _Nonnull p)
{
    int w = 0;

    if (p->short_label != '\0') {
        w += 2;
    }
    if (p->long_label) {
        w += ((w > 0) ? 2 : 0) + 2 + (int)strlen(p->long_label);
    }

    return w;
}

static void print_label_help(FILE* _Nonnull out, const arg_param_t* _Nonnull p, int width)
{
    fputs("  ", out);
    if (p->short_label != '\0') {
        fiprintf(out, "-%c", p->short_label);
    }
    if (p->short_label != '\0' && p->long_label) {
        fputs(", ", out);
    }
    if (p->long_label) {
        fiprintf(out, "--%s", p->long_label);
    }
    fiprintf(out, "%*s%s\n", 3 + width - label_width(p), "", p->help);
}

static void print_commands_help(FILE* _Nonnull out, const arg_param_t* _Nonnull params)
{
    int width = 0;

    for (const arg_param_t* p = params; p->type != kArg_End; p++) {
        if (p->type == kArg_Command) {
            const int w = (int)strlen(p->long_label);

            width = (w > width) ? w : width;
        }
    }

    fputs("The following commands are supported:\n", out);
    for (const arg_param_t* p = params; p->type != kArg_End; p++) {
        if (p->type == kArg_Command) {
            fiprintf(out, "  %s%*s%s   %s\n", p->long_label, 3 + width - (int)strlen(p->long_label), "", p->text, p->help);
        }
    }
    fputc('\n', out);
}

static void print_help(const ArgParser* _Nonnull self)
{
    static const arg_param_t helpParam = {kArg_End, 0, 'h', 0, 0, "help", "Print help", NULL, NULL};
    FILE* out = self->vm->out;
    int width = label_width(&helpParam);

    if (print_texts(out, self->params, kArg_Usage, "usage: ", "       ") > 0) {
        fputc('\n', out);
    }
    if (print_texts(out, self->params, kArg_Prolog, "", "") > 0) {
        fputc('\n', out);
    }
    if (self->hasCommands) {
        print_commands_help(out, self->params);
    }

    for (size_t i = 0; i < self->firstCmdIdx; i++) {
        const int w = label_width(&self->params[i]);

        width = (w > width) ? w : width;
    }

    print_label_help(out, &helpParam, width);
    for (size_t i = 0; i < self->firstCmdIdx; i++) {
        if (!is_positional(&self->params[i])) {
            print_label_help(out, &self->params[i], width);
        }
    }
}


////////////////////////////////////////////////////////////////////////////////
// Values
////////////////////////////////////////////////////////////////////////////////

// Reports an error that is related to the value of a parameter
static ParseResult param_error(const ArgParser* _Nonnull self, const arg_param_t* _Nonnull p, const char* _Nonnull msg)
{
    if (p->long_label) {
        Frame_SetError(self->frame, "option '--%s': %s", p->long_label, msg);
    }
    else if (p->short_label != '\0') {
        Frame_SetError(self->frame, "option '-%c': %s", p->short_label, msg);
    }
    else if (p->type == kArg_Typed || p->type == kArg_TypedVarArg) {
        Frame_SetError(self->frame, "parameter '$%s': %s", p->text, msg);
    }
    else {
        Frame_SetError(self->frame, "%s", msg);
    }

    return kParse_Error;
}

static ParseResult get_integer(ArgParser* _Nonnull self, const arg_param_t* _Nonnull p, const Value* _Nonnull vp, int* _Nonnull pOutVal)
{
    if (vp->type == kValue_Integer) {
        *pOutVal = vp->u.i32;
        return kParse_Ok;
    }

    // Note that the number does not fit in an integer or is spelled in an unusual way,
    // if we get here with a word that is a number. E.g. 007
    if (vp->type != kValue_String || (vp->flags & kValueFlag_Word) == 0) {
        return param_error(self, p, "expected an integer");
    }

    const char* str = Value_GetCharacters(vp);
    char* ep;

    errno = 0;
    const long val = strtol(str, &ep, 10);
    if (ep == str || *ep != '\0') {
        return param_error(self, p, "expected an integer");
    }
#if LONG_MAX > INT_MAX
    if (errno == ERANGE || val < INT_MIN || val > INT_MAX) {
#else
    if (errno == ERANGE) {
#endif
        return param_error(self, p, "integer is out of range");
    }

    *pOutVal = (int)val;
    return kParse_Ok;
}

static ParseResult convert_to_string(ArgParser* _Nonnull self, const arg_param_t* _Nonnull p, Value* _Nonnull vp)
{
    if (vp->type == kValue_Void && (vp->flags & kValueFlag_Word) == 0) {
        return param_error(self, p, "expected a string instead of null");
    }

    if (vp->type == kValue_Array) {
        return param_error(self, p, "expected a string instead of an array");
    }
    if (vp->type == kValue_Dictionary) {
        return param_error(self, p, "expected a string instead of a dictionary");
    }

    Value_ToString(vp);
    return kParse_Ok;
}

static ParseResult set_string(ArgParser* _Nonnull self, const arg_param_t* _Nonnull p, Value* _Nonnull vp)
{
    const ParseResult r = convert_to_string(self, p, vp);

    if (r == kParse_Ok) {
        *var_ptr(self, const char*, p) = Value_GetCharacters(vp);
    }
    return r;
}

static ParseResult set_enum(ArgParser* _Nonnull self, const arg_param_t* _Nonnull p, Value* _Nonnull vp)
{
    const ParseResult r = convert_to_string(self, p, vp);

    if (r != kParse_Ok) {
        return r;
    }

    for (int i = 0; p->enum_strings[i]; i++) {
        if (!strcmp(p->enum_strings[i], Value_GetCharacters(vp))) {
            *var_ptr(self, int, p) = i;
            return kParse_Ok;
        }
    }

    return param_error(self, p, "unknown value");
}

// Converts the value to the type of the parameter in place
static ParseResult convert_to_type(ArgParser* _Nonnull self, const arg_param_t* _Nonnull p, Value* _Nonnull vp)
{
    ParseResult r = kParse_Ok;
    int val;

    switch (p->id) {
        case kValue_Integer:
            r = get_integer(self, p, vp, &val);
            if (r == kParse_Ok) {
                Value_Deinit(vp);
                Value_InitInteger(vp, val);
            }
            break;

        case kValue_String:
            r = convert_to_string(self, p, vp);
            break;

        case kValue_Bool:
            if (vp->type != kValue_Bool) {
                r = param_error(self, p, "expected true or false");
            }
            break;

        case kValue_Array:
            if (vp->type != kValue_Array) {
                r = param_error(self, p, "expected an array");
            }
            break;

        case kValue_Dictionary:
            if (vp->type != kValue_Dictionary) {
                r = param_error(self, p, "expected a dictionary");
            }
            break;

        default:
            abort();
            break;
    }

    return r;
}

static ParseResult set_typed_value(ArgParser* _Nonnull self, const arg_param_t* _Nonnull p, Value* _Nonnull vp)
{
    const ParseResult r = convert_to_type(self, p, vp);

    if (r == kParse_Ok) {
        *var_ptr(self, const Value*, p) = vp;
    }
    return r;
}

static ParseResult set_value(ArgParser* _Nonnull self, const arg_param_t* _Nonnull p, Value* _Nonnull vp)
{
    switch (p->type) {
        case kArg_Integer:
            return get_integer(self, p, vp, var_ptr(self, int, p));

        case kArg_Enum:
            return set_enum(self, p, vp);

        case kArg_String:
            return set_string(self, p, vp);

        case kArg_Typed:
            return set_typed_value(self, p, vp);

        case kArg_Value:
            *var_ptr(self, const Value*, p) = vp;
            return kParse_Ok;

        default:
            abort();
            return kParse_Error;
    }
}


////////////////////////////////////////////////////////////////////////////////
// Labels
////////////////////////////////////////////////////////////////////////////////

static bool is_dash_dash(const Value* _Nonnull vp)
{
    return ((vp->flags & kValueFlag_Word) != 0 && vp->type == kValue_String && !strcmp(Value_GetCharacters(vp), "--")) ? true : false;
}

// '-', '-5' and '-0' are values
static bool is_label(const Value* _Nonnull vp)
{
    if ((vp->flags & kValueFlag_Word) == 0 || vp->type != kValue_String) {
        return false;
    }

    const char* str = Value_GetCharacters(vp);
    return (str[0] == '-' && str[1] != '\0' && !isdigit((unsigned char)str[1])) ? true : false;
}

static const arg_param_t* _Nullable find_long_label(const ArgParser* _Nonnull self, const char* _Nonnull label, size_t len)
{
    for (size_t i = self->begin; i < self->end; i++) {
        const arg_param_t* p = &self->params[i];

        if (p->long_label && strlen(p->long_label) == len && !memcmp(p->long_label, label, len)) {
            return p;
        }
    }

    return NULL;
}

static const arg_param_t* _Nullable find_short_label(const ArgParser* _Nonnull self, char label)
{
    for (size_t i = self->begin; i < self->end; i++) {
        if (self->params[i].short_label == label) {
            return &self->params[i];
        }
    }

    return NULL;
}

// 'val' is the text behind the '=' and NULL if there is none
static ParseResult parse_labeled_param(ArgParser* _Nonnull self, const arg_param_t* _Nonnull p, const char* _Nullable val, bool isUnset)
{
    Value* vp;

    self->appeared |= (uint32_t)1 << (p - self->params);

    if (p->type == kArg_Bool || p->type == kArg_Version) {
        if (val) {
            return param_error(self, p, "does not take a value");
        }
        if (p->type == kArg_Version) {
            fiprintf(self->vm->out, "%s\n", p->text);
            return kParse_Done;
        }

        *var_ptr(self, bool, p) = !isUnset;
        return kParse_Ok;
    }

    if (val) {
        // The value is a temporary that belongs to the frame
        if (OpStack_PushString(self->vm->opStack, val, strlen(val)) != 0) {
            return param_error(self, p, shell_strerror(ESTACKOVERFLOW));
        }

        vp = OpStack_GetTos(self->vm->opStack);
        Value_FromLiteral(vp);
        vp->flags |= kValueFlag_Word;
    }
    else if (self->argIdx < self->frame->argc) {
        vp = &self->frame->args[self->argIdx++];
    }
    else {
        return param_error(self, p, "expected a value");
    }

    return set_value(self, p, vp);
}

// --foo, --no-foo, --foo=x
static ParseResult parse_long_label(ArgParser* _Nonnull self, const char* _Nonnull label)
{
    const char* eq = strchr(label, '=');
    const size_t len = (eq) ? eq - label : strlen(label);
    const arg_param_t* p = find_long_label(self, label, len);
    bool isUnset = false;

    if (p == NULL && len > 3 && !memcmp(label, "no-", 3)) {
        p = find_long_label(self, label + 3, len - 3);
        if (p && p->type != kArg_Bool) {
            p = NULL;
        }
        isUnset = true;
    }
    if (p == NULL) {
        if (!strcmp(label, "help")) {
            print_help(self);
            return kParse_Done;
        }

        Frame_SetError(self->frame, "unknown option '--%.*s'", (int)len, label);
        return kParse_Error;
    }

    return parse_labeled_param(self, p, (eq) ? eq + 1 : NULL, isUnset);
}

// -a, -abc, -a=x, -abc=x
static ParseResult parse_short_labels(ArgParser* _Nonnull self, const char* _Nonnull labels)
{
    ParseResult r = kParse_Ok;

    while (r == kParse_Ok && *labels != '\0') {
        const char label = *labels++;
        const char* val = (*labels == '=') ? labels + 1 : NULL;
        const arg_param_t* p = find_short_label(self, label);

        if (p == NULL) {
            if (label == 'h') {
                print_help(self);
                return kParse_Done;
            }

            Frame_SetError(self->frame, "unknown option '-%c'", label);
            return kParse_Error;
        }

        r = parse_labeled_param(self, p, val, false);
        if (val) {
            break;
        }
    }

    return r;
}


////////////////////////////////////////////////////////////////////////////////
// Positional Arguments
////////////////////////////////////////////////////////////////////////////////

static ParseResult check_required_params(const ArgParser* _Nonnull self)
{
    for (size_t i = self->begin; i < self->end; i++) {
        const arg_param_t* p = &self->params[i];

        if ((p->flags & kArgFlag_Required) != 0 && (self->appeared & ((uint32_t)1 << i)) == 0) {
            if (p->long_label) {
                Frame_SetError(self->frame, "expected the option '--%s'", p->long_label);
            }
            else if (p->short_label != '\0') {
                Frame_SetError(self->frame, "expected the option '-%c'", p->short_label);
            }
            else if (p->type == kArg_Typed) {
                Frame_SetError(self->frame, "expected a value for the parameter '$%s'", p->text);
            }
            else {
                Frame_SetError(self->frame, "%s", p->help);
            }
            return kParse_Error;
        }
    }

    return kParse_Ok;
}

static ParseResult parse_command(ArgParser* _Nonnull self, Value* _Nonnull vp)
{
    const arg_param_t* p = &self->params[self->firstCmdIdx];

    Value_ToString(vp);
    const char* name = Value_GetCharacters(vp);

    while (p->type != kArg_End && (p->type != kArg_Command || strcmp(p->long_label, name))) {
        p++;
    }
    if (p->type == kArg_End) {
        Frame_SetError(self->frame, "unknown command '%s'", name);
        return kParse_Error;
    }

    const ParseResult r = check_required_params(self);
    if (r != kParse_Ok) {
        return r;
    }

    *var_ptr(self, int, p) = p->id;
    self->isCommandSelected = true;

    // Activate the parameters of the command
    self->begin = (p - self->params) + 1;
    self->end = self->begin;
    while (self->params[self->end].type != kArg_End && self->params[self->end].type != kArg_Command) {
        self->end++;
    }
    self->posIdx = self->begin;

    return kParse_Ok;
}

// Replaces every array with its elements. An element that is an array or a
// dictionary itself turns into JSON text if 'isText' is true. The new list is made up of
// temporaries that belong to the frame. Returns false if there are too many values.
static bool expand_arrays(ArgParser* _Nonnull self, arg_list_t* _Nonnull list, bool isText)
{
    OpStack* stack = self->vm->opStack;
    bool hasArray = false;
    size_t count = 0;

    for (size_t i = 0; i < list->count; i++) {
        if (list->values[i].type == kValue_Array) {
            hasArray = true;
        }
    }
    if (!hasArray) {
        return true;
    }

    for (size_t i = 0; i < list->count; i++) {
        const Value* vp = &list->values[i];
        const bool isArray = (vp->type == kValue_Array) ? true : false;
        const size_t n = (isArray) ? Value_GetCount(vp) : 1;

        for (size_t j = 0; j < n; j++) {
            if (OpStack_Push(stack, (isArray) ? Value_GetElement(vp, j) : vp) != 0) {
                return false;
            }

            Value* ep = OpStack_GetTos(stack);
            if (isText && isArray && (ep->type == kValue_Array || ep->type == kValue_Dictionary)) {
                Value_ToString(ep);
            }
            count++;
        }
    }

    list->values = (count > 0) ? OpStack_GetNth(stack, count - 1) : NULL;
    list->count = count;
    return true;
}

// Converts the values to the type of the parameter and stores them as an array.
static ParseResult set_typed_vararg(ArgParser* _Nonnull self, const arg_param_t* _Nonnull p, arg_list_t* _Nonnull list)
{
    OpStack* stack = self->vm->opStack;
    Value array;

    if (p->id != kValue_Array && !expand_arrays(self, list, false)) {
        return param_error(self, p, shell_strerror(ESTACKOVERFLOW));
    }

    for (size_t i = 0; i < list->count; i++) {
        const ParseResult r = convert_to_type(self, p, &list->values[i]);

        if (r != kParse_Ok) {
            return r;
        }
    }

    int err = Value_InitArray(&array, list->values, list->count);
    if (err == 0) {
        // The array is a temporary that belongs to the frame
        err = OpStack_Push(stack, &array);
        Value_Deinit(&array);
    }
    if (err != 0) {
        return param_error(self, p, shell_strerror(err));
    }

    *var_ptr(self, const Value*, p) = OpStack_GetTos(stack);
    return kParse_Ok;
}

// Takes all arguments beginning with the one at 'firstIdx'.
static ParseResult set_vararg(ArgParser* _Nonnull self, const arg_param_t* _Nonnull p, size_t firstIdx)
{
    arg_list_t typedList;
    arg_list_t* list = (p->type == kArg_TypedVarArg) ? &typedList : var_ptr(self, arg_list_t, p);
    Value* args = self->frame->args;
    size_t endIdx = self->frame->argc;

    if (self->isLabelAllowed) {
        // The first '--' is not a value. Move it behind the last value because the list
        // has to be contiguous
        for (size_t i = firstIdx; i < endIdx; i++) {
            if (is_dash_dash(&args[i])) {
                const Value dashDash = args[i];

                memmove(&args[i], &args[i + 1], sizeof(Value) * (endIdx - i - 1));
                args[--endIdx] = dashDash;
                break;
            }
        }
    }

    list->values = &args[firstIdx];
    list->count = endIdx - firstIdx;
    self->argIdx = self->frame->argc;

    if (p->type == kArg_TypedVarArg) {
        return set_typed_vararg(self, p, list);
    }

    if ((p->flags & kArgFlag_Strings) != 0) {
        if (!expand_arrays(self, list, true)) {
            return param_error(self, p, shell_strerror(ESTACKOVERFLOW));
        }

        for (size_t i = 0; i < list->count; i++) {
            const ParseResult r = convert_to_string(self, p, &list->values[i]);

            if (r != kParse_Ok) {
                return r;
            }
        }
    }

    return kParse_Ok;
}

static bool can_take_positional_argument(const arg_param_t* _Nonnull p)
{
    switch (p->type) {
        case kArg_Integer:
        case kArg_Enum:
        case kArg_String:
        case kArg_Value:
        case kArg_VarArg:
        case kArg_Typed:
        case kArg_TypedVarArg:
            return is_positional(p);

        default:
            return false;
    }
}

static ParseResult parse_positional_argument(ArgParser* _Nonnull self)
{
    const size_t idx = self->argIdx++;
    Value* vp = &self->frame->args[idx];

    while (self->posIdx < self->end && !can_take_positional_argument(&self->params[self->posIdx])) {
        self->posIdx++;
    }

    if (self->posIdx < self->end) {
        const arg_param_t* p = &self->params[self->posIdx];

        self->appeared |= (uint32_t)1 << self->posIdx;
        self->posIdx++;

        if (p->type == kArg_VarArg || p->type == kArg_TypedVarArg) {
            return set_vararg(self, p, idx);
        }
        return set_value(self, p, vp);
    }

    if (self->hasCommands && !self->isCommandSelected) {
        return parse_command(self, vp);
    }

    Value_ToString(vp);
    Frame_SetError(self->frame, "superfluous argument '%s'", Value_GetCharacters(vp));
    return kParse_Error;
}


////////////////////////////////////////////////////////////////////////////////

static ParseResult parse_args(ArgParser* _Nonnull self)
{
    ParseResult r = kParse_Ok;

    while (r == kParse_Ok && self->argIdx < self->frame->argc) {
        const Value* vp = &self->frame->args[self->argIdx];

        if (self->isLabelAllowed && is_dash_dash(vp)) {
            self->isLabelAllowed = false;
            self->argIdx++;
        }
        else if (self->isLabelAllowed && is_label(vp)) {
            const char* str = Value_GetCharacters(vp);

            self->argIdx++;
            r = (str[1] == '-') ? parse_long_label(self, &str[2]) : parse_short_labels(self, &str[1]);
        }
        else {
            r = parse_positional_argument(self);
        }
    }

    if (r == kParse_Ok) {
        r = check_required_params(self);
    }
    if (r == kParse_Ok && self->hasCommands && !self->isCommandSelected) {
        Frame_SetError(self->frame, "expected a command");
        r = kParse_Error;
    }

    return r;
}

bool Frame_ParseArgs(VM* _Nonnull vm, Frame* _Nonnull f, const arg_param_t* _Nonnull params, void* _Nullable args)
{
    ArgParser parser;
    size_t count = 0;

    memset(&parser, 0, sizeof(parser));
    parser.vm = vm;
    parser.frame = f;
    parser.dst = args;
    parser.params = params;
    parser.isLabelAllowed = true;

    while (params[count].type != kArg_End) {
        if (params[count].type == kArg_Command && !parser.hasCommands) {
            parser.firstCmdIdx = count;
            parser.hasCommands = true;
        }
        count++;
    }
    assert(count <= 32);

    if (!parser.hasCommands) {
        parser.firstCmdIdx = count;
    }
    parser.end = parser.firstCmdIdx;

    const ParseResult r = parse_args(&parser);
    f->status = (r == kParse_Error) ? EXIT_FAILURE : EXIT_SUCCESS;

    return (r == kParse_Ok) ? true : false;
}
