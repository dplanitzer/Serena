// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "VM.h"
#include "Utilities.h"
#include <stdlib.h>
#include <clap.h>

struct Context {
    bool    matchPublic;
    size_t  outVarCount;
};

static CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("vars")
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

static int do_vars(VM* _Nonnull vm)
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

    return 0;
}

int cmd_vars(VM* _Nonnull vm, Frame* _Nonnull f)
{
    char** argv;
    const int argc = Frame_GetArgv(f, &argv);
    const int status = clap_parse(clap_option_no_exit, params, argc, argv);
    int exitCode;

    if (!clap_should_exit(status)) {
        exitCode = exit_code(do_vars(vm));
    }
    else {
        exitCode = clap_exit_code(status);
    }
    
    f->status = exitCode;
    return 0;
}
