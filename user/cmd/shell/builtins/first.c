// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Args.h"
#include "Stream.h"
#include <stdlib.h>


typedef struct args {
    int             count;
    const Value*    array;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("first <count> [array]"),

    ARG_REQUIRED_POSITIONAL_INT(count, "expected the number of elements"),
    ARG_POSITIONAL_VALUE(array)
);


typedef struct FirstStream {
    Stream          super;
    ElementReader   reader;
    int             count;
} FirstStream;


static int FirstStream_Next(Stream* _Nonnull stream, Value* _Nonnull pOutPiece)
{
    FirstStream* self = (FirstStream*)stream;

    if (self->count == 0) {
        // Don't ask for an element that nobody needs. This may take a while
        return ElementReader_Close(&self->reader, true);
    }

    self->count--;
    return ElementReader_Next(&self->reader, pOutPiece);
}

static int FirstStream_Close(Stream* _Nonnull stream, bool canRaise)
{
    return ElementReader_Close(&((FirstStream*)stream)->reader, canRaise);
}

static void FirstStream_Deinit(Stream* _Nonnull stream)
{
    ElementReader_Deinit(&((FirstStream*)stream)->reader);
}

static const StreamClass gFirstStreamClass = {
    FirstStream_Next,
    FirstStream_Close,
    FirstStream_Deinit
};


// Returns the first elements of an array.
int cmd_first(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};
    ElementReader reader;

    if (!Frame_ParseArgs(vm, f, params, &args)) {
        return 0;
    }
    if (args.count < 0) {
        Frame_SetError(f, "invalid number of elements '%d'", args.count);
        return 0;
    }

    const Value* vp = Frame_GetSource(f, args.array, "expected an array");
    if (vp == NULL) {
        return 0;
    }

    const int err = ElementReader_Init(&reader, vp);
    if (err != 0) {
        return err;
    }

    FirstStream* self = malloc(sizeof(FirstStream));

    Stream_Init(&self->super, &gFirstStreamClass, kStreamKind_Elements);
    self->reader = reader;
    self->count = args.count;
    Value_InitStream(&f->result, &self->super);

    return 0;
}
