// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Stream.h"
#include "Errors.h"
#include <stdlib.h>
#include <string.h>
#include <ext/math.h>


void Stream_Init(Stream* _Nonnull self, const StreamClass* _Nonnull cls)
{
    self->cls = cls;
    self->retainCount = 1;
    self->isDone = false;
}

void Stream_Release(Stream* _Nonnull self)
{
    self->retainCount--;
    if (self->retainCount == 0) {
        (void)Stream_Close(self, false);
        self->cls->deinit(self);
        free(self);
    }
}

int Stream_Next(Stream* _Nonnull self, Value* _Nonnull pOutPiece)
{
    int err = 0;

    Value_InitNever(pOutPiece);
    if (!self->isDone) {
        err = self->cls->next(self, pOutPiece);
        if (err != 0 || pOutPiece->type == kValue_Never) {
            self->isDone = true;
        }
    }

    return err;
}

int Stream_Close(Stream* _Nonnull self, bool canRaise)
{
    if (self->isDone) {
        return 0;
    }

    self->isDone = true;
    return (self->cls->close) ? self->cls->close(self, canRaise) : 0;
}

int Stream_Collect(Stream* _Nonnull self, Value* _Nonnull pOutValue)
{
    size_t capacity = 0;
    size_t len = 0;
    char* text = NULL;
    Value piece;
    int err;

    for (;;) {
        err = Stream_Next(self, &piece);
        if (err != 0 || piece.type == kValue_Never) {
            break;
        }

        const size_t n = Value_GetLength(&piece);
        if (n > capacity - len) {
            capacity = __max(capacity * 2, len + n);
            text = realloc(text, capacity);
        }
        memcpy(&text[len], Value_GetCharacters(&piece), n);
        len += n;
        Value_Deinit(&piece);
    }

    if (err == 0) {
        if (len > 0 && text[len - 1] == '\n') {
            len--;
        }
        Value_InitString(pOutValue, (text) ? text : "", len, 0);
    }
    free(text);

    return err;
}


////////////////////////////////////////////////////////////////////////////////
// TextStream
////////////////////////////////////////////////////////////////////////////////

typedef struct TextStream {
    Stream  super;
    Value   text;       // kValue_Never once it was handed out
} TextStream;


static int TextStream_Next(Stream* _Nonnull stream, Value* _Nonnull pOutPiece)
{
    TextStream* self = (TextStream*)stream;

    *pOutPiece = self->text;
    Value_InitNever(&self->text);
    return 0;
}

static void TextStream_Deinit(Stream* _Nonnull stream)
{
    Value_Deinit(&((TextStream*)stream)->text);
}

static const StreamClass gTextStreamClass = {
    TextStream_Next,
    NULL,
    TextStream_Deinit
};

Stream* _Nonnull TextStream_Create(const char* _Nonnull text, size_t len)
{
    TextStream* self = malloc(sizeof(TextStream));

    Stream_Init(&self->super, &gTextStreamClass);
    Value_InitString(&self->text, text, len, 0);
    return &self->super;
}
