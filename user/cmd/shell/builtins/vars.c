// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Args.h"
#include <stdio.h>

struct Context {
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

    fputs(v->name, stdout);
    fputc('=', stdout);
    Value_Write(&v->value, stdout);
    fputc('\n', stdout);

    ctx->outVarCount++;

    return 0;
}

static void do_vars(VM* _Nonnull vm)
{
    struct Context ctx;

    // Internal vars
    ctx.matchPublic = false;
    ctx.outVarCount = 0;
    RunStack_Iterate(vm->runStack, iter_vars, &ctx);

    if (ctx.outVarCount > 0) {
        puts("");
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
