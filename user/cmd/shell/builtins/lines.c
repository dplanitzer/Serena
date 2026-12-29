// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Args.h"
#include "Stream.h"
#include <stdlib.h>
#include <string.h>
#include <ext/math.h>


typedef struct args {
    const Value* text;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("lines [text]"),

    ARG_POSITIONAL_VALUE(text)
);


typedef struct LinesStream {
    Stream              super;
    TextReader          reader;
    char* _Nullable     line;       // Start of a line that continues in the next piece of text
    size_t              length;
    size_t              capacity;
    bool                hasLine;
} LinesStream;


static void LinesStream_Append(LinesStream* _Nonnull self, const char* _Nonnull text, size_t len)
{
    if (len > self->capacity - self->length) {
        self->capacity = __max(self->capacity * 2, self->length + len);
        self->line = realloc(self->line, self->capacity);
    }
    memcpy(&self->line[self->length], text, len);
    self->length += len;
    self->hasLine = true;
}

static void LinesStream_TakeLine(LinesStream* _Nonnull self, Value* _Nonnull pOutLine)
{
    Value_InitString(pOutLine, self->line, self->length, 0);
    self->length = 0;
    self->hasLine = false;
}

static int LinesStream_Next(Stream* _Nonnull stream, Value* _Nonnull pOutPiece)
{
    LinesStream* self = (LinesStream*)stream;
    TextReader* reader = &self->reader;

    for (;;) {
        while (reader->length == 0) {
            const int err = TextReader_Next(reader);

            if (err != 0) {
                return err;
            }
            if (reader->text == NULL) {
                // The last line doesn't have to end with a newline
                if (self->hasLine) {
                    LinesStream_TakeLine(self, pOutPiece);
                }
                return 0;
            }
        }

        const char* text = reader->text;
        const char* end = memchr(text, '\n', reader->length);
        const size_t len = (end) ? (size_t)(end - text) : reader->length;
        const size_t consumed = (end) ? len + 1 : len;

        reader->text += consumed;
        reader->length -= consumed;

        if (end && !self->hasLine) {
            Value_InitString(pOutPiece, text, len, 0);
            return 0;
        }

        LinesStream_Append(self, text, len);
        if (end) {
            LinesStream_TakeLine(self, pOutPiece);
            return 0;
        }
    }
}

static int LinesStream_Close(Stream* _Nonnull stream, bool canRaise)
{
    return TextReader_Close(&((LinesStream*)stream)->reader, canRaise);
}

static void LinesStream_Deinit(Stream* _Nonnull stream)
{
    LinesStream* self = (LinesStream*)stream;

    TextReader_Deinit(&self->reader);
    free(self->line);
}

static const StreamClass gLinesStreamClass = {
    LinesStream_Next,
    LinesStream_Close,
    LinesStream_Deinit
};


static bool is_text(const Value* _Nonnull vp)
{
    switch (vp->type) {
        case kValue_String: return true;
        case kValue_Stream: return (vp->u.stream->kind != kStreamKind_Elements) ? true : false;
        default:            return false;
    }
}

// Splits text into an array of lines. The lines do not include the newline.
int cmd_lines(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};

    if (!Frame_ParseArgs(vm, f, params, &args)) {
        return 0;
    }

    const Value* vp = Frame_GetSource(f, args.text, "expected text");
    if (vp == NULL) {
        return 0;
    }
    // The input is null if the previous command has not printed anything
    if (!is_text(vp) && !(vp == f->input && vp->type == kValue_Void)) {
        Frame_SetError(f, "expected text");
        return 0;
    }

    LinesStream* self = calloc(1, sizeof(LinesStream));

    Stream_Init(&self->super, &gLinesStreamClass, kStreamKind_Elements);
    TextReader_Init(&self->reader, vp, false);
    Value_InitStream(&f->result, &self->super);

    return 0;
}
