// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Args.h"
#include <stdio.h>

struct Context {
    FILE*   out;
    bool    matchPublic;
    size_t  outVarCount;
};

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("vars")
);


static int iter_vars(void* _Nullable context, const Variable* _Nonnull v, int level, bool* _Nonnull pOutDone)
{
    struct Context* ctx = context;

    if (ctx->matchPublic && (v->modifiers & kVarModifier_Public) == 0) {
        return 0;
    }
    if (!ctx->matchPublic && (v->modifiers & kVarModifier_Public) == kVarModifier_Public) {
        return 0;
    }

    fputs(v->name, ctx->out);
    fputc('=', ctx->out);
    Value_Write(&v->value, ctx->out);
    fputc('\n', ctx->out);

    ctx->outVarCount++;

    return 0;
}

static void do_vars(VM* _Nonnull vm)
{
    struct Context ctx;

    ctx.out = vm->out;

    // Internal vars
    ctx.matchPublic = false;
    ctx.outVarCount = 0;
    RunStack_Iterate(vm->runStack, iter_vars, &ctx);

    if (ctx.outVarCount > 0) {
        fputc('\n', ctx.out);
    }

    // Public vars
    ctx.matchPublic = true;
    ctx.outVarCount = 0;
    RunStack_Iterate(vm->runStack, iter_vars, &ctx);
}

int cmd_vars(VM* _Nonnull vm, Frame* _Nonnull f)
{
    if (Frame_ParseArgs(vm, f, params, NULL)) {
        do_vars(vm);
    }

    return 0;
}
