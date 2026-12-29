// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Args.h"
#include "Script.h"
#include <string.h>


static const char* _Nonnull get_type_name(ValueType type)
{
    switch (type) {
        case kValue_Bool:       return "Bool";
        case kValue_Integer:    return "Int";
        case kValue_String:     return "String";
        case kValue_Array:      return "Array";
        case kValue_Dictionary: return "Dictionary";
        default:                return "";
    }
}

static bool is_required(const FunctionParam* _Nonnull p)
{
    return (p->defaultExpr == NULL && !p->isVarArg) ? true : false;
}

static bool is_switch(const FunctionParam* _Nonnull p)
{
    return (p->label && p->type == kValue_Bool) ? true : false;
}

// Creates the usage text. E.g. 'resize --to <size> [--verbose] [<files> ...]'
static const char* _Nonnull create_usage(StackAllocatorRef _Nonnull pAllocator, const char* _Nonnull name, const FunctionParam* _Nonnull params, size_t paramCount)
{
    size_t len = strlen(name);

    for (size_t i = 0; i < paramCount; i++) {
        // Space, brackets, dashes, space, angle brackets, dots
        len += ((params[i].label) ? strlen(params[i].label) : 0) + strlen(params[i].name) + 12;
    }

    char* str = StackAllocator_ClearAlloc(pAllocator, len + 1);

    strcpy(str, name);
    for (size_t i = 0; i < paramCount; i++) {
        const FunctionParam* p = &params[i];
        const bool isOptional = (is_switch(p) || !is_required(p)) ? true : false;

        strcat(str, (isOptional) ? " [" : " ");
        if (p->label) {
            strcat(str, (p->label[1] == '\0') ? "-" : "--");
            strcat(str, p->label);
            strcat(str, (is_switch(p)) ? "" : " ");
        }
        if (!is_switch(p)) {
            strcat(str, "<");
            strcat(str, p->name);
            strcat(str, (p->isVarArg) ? "> ..." : ">");
        }
        strcat(str, (isOptional) ? "]" : "");
    }

    return str;
}

// Turns the parameters into a table for the argument parser
static const arg_param_t* _Nonnull create_param_table(StackAllocatorRef _Nonnull pAllocator, const char* _Nonnull name, const FunctionParam* _Nonnull params, size_t paramCount)
{
    arg_param_t* table = StackAllocator_ClearAlloc(pAllocator, sizeof(arg_param_t) * (paramCount + 2));
    arg_param_t* tp = table;

    for (size_t i = 0; i < paramCount; i++, tp++) {
        const FunctionParam* p = &params[i];

        if (is_switch(p)) {
            tp->type = kArg_Bool;
        }
        else {
            tp->type = (p->isVarArg) ? kArg_TypedVarArg : kArg_Typed;
            tp->flags = (is_required(p)) ? kArgFlag_Required : 0;
        }

        if (p->label && p->label[1] == '\0') {
            tp->short_label = p->label[0];
        }
        else {
            tp->long_label = p->label;
        }
        tp->id = p->type;
        tp->offset = i * sizeof(FunctionArg);
        tp->help = get_type_name(p->type);
        tp->text = p->name;
    }

    tp->type = kArg_Usage;
    tp->text = create_usage(pAllocator, name, params, paramCount);
    tp++;
    tp->type = kArg_End;

    return table;
}

// 'name' and the strings in 'params' have to belong to the allocator.
Function* _Nonnull Function_Create(StackAllocatorRef _Nonnull pAllocator, const char* _Nonnull name, const FunctionParam* _Nonnull params, size_t paramCount, Block* _Nonnull body, int line, bool usesInput)
{
    Function* self = StackAllocator_ClearAlloc(pAllocator, sizeof(Function));
    FunctionParam* ownParams = NULL;

    if (paramCount > 0) {
        ownParams = StackAllocator_ClearAlloc(pAllocator, sizeof(FunctionParam) * paramCount);
        memcpy(ownParams, params, sizeof(FunctionParam) * paramCount);
    }

    self->name = name;
    self->params = ownParams;
    self->paramCount = paramCount;
    self->argParams = create_param_table(pAllocator, name, params, paramCount);
    self->body = body;
    self->line = line;
    self->usesInput = usesInput;

    return self;
}
