// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Stream.h"
#include "Errors.h"
#include <stdlib.h>
#include <string.h>
#include <ext/math.h>


void Stream_Init(Stream* _Nonnull self, const StreamClass* _Nonnull cls, StreamKind kind)
{
    self->cls = cls;
    self->retainCount = 1;
    self->kind = kind;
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

static int Stream_CollectText(Stream* _Nonnull self, Value* _Nonnull pOutValue)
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
        if (self->kind == kStreamKind_Output && len > 0 && text[len - 1] == '\n') {
            len--;
        }
        Value_InitString(pOutValue, (text) ? text : "", len, 0);
    }
    free(text);

    return err;
}

static int Stream_CollectElements(Stream* _Nonnull self, Value* _Nonnull pOutValue)
{
    size_t capacity = 0;
    size_t count = 0;
    Value* values = NULL;
    Value element;
    int err;

    for (;;) {
        err = Stream_Next(self, &element);
        if (err != 0 || element.type == kValue_Never) {
            break;
        }

        if (count == capacity) {
            capacity = __max(capacity * 2, 16);
            values = realloc(values, capacity * sizeof(Value));
        }
        values[count++] = element;
    }

    if (err == 0) {
        err = Value_InitArray(pOutValue, values, count);
    }
    for (size_t i = 0; i < count; i++) {
        Value_Deinit(&values[i]);
    }
    free(values);

    return err;
}

int Stream_Collect(Stream* _Nonnull self, Value* _Nonnull pOutValue)
{
    return (self->kind == kStreamKind_Elements) ? Stream_CollectElements(self, pOutValue) : Stream_CollectText(self, pOutValue);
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

    Stream_Init(&self->super, &gTextStreamClass, kStreamKind_Output);
    Value_InitString(&self->text, text, len, 0);
    return &self->super;
}


////////////////////////////////////////////////////////////////////////////////
// TextReader
////////////////////////////////////////////////////////////////////////////////

static int close_value(const Value* _Nonnull vp, bool canRaise)
{
    return (vp->type == kValue_Stream) ? Stream_Close(vp->u.stream, canRaise) : 0;
}

void TextReader_Init(TextReader* _Nonnull self, const Value* _Nullable source, bool addsNewline)
{
    if (source) {
        Value_InitCopy(&self->source, source);
    }
    else {
        Value_InitNever(&self->source);
    }
    Value_InitNever(&self->piece);
    self->index = 0;
    self->addsNewline = addsNewline;
    self->needsNewline = false;
    self->text = NULL;
    self->length = 0;
}

void TextReader_Deinit(TextReader* _Nonnull self)
{
    Value_Deinit(&self->piece);
    Value_Deinit(&self->source);
}

int TextReader_Next(TextReader* _Nonnull self)
{
    const Value* source = &self->source;
    int err = 0;

    if (self->needsNewline) {
        self->needsNewline = false;
        self->text = "\n";
        self->length = 1;
        return 0;
    }

    Value_Deinit(&self->piece);
    self->text = NULL;
    self->length = 0;

    switch (source->type) {
        case kValue_Never:
        case kValue_Void:
            return 0;

        case kValue_Stream:
            err = Stream_Next(source->u.stream, &self->piece);
            self->needsNewline = (source->u.stream->kind == kStreamKind_Elements) ? true : false;
            break;

        case kValue_Array:
            if (self->index < Value_GetCount(source)) {
                Value_InitCopy(&self->piece, Value_GetElement(source, self->index++));
                self->needsNewline = true;
            }
            break;

        default:
            if (self->index++ == 0) {
                Value_InitCopy(&self->piece, source);
                self->needsNewline = self->addsNewline;
            }
            break;
    }

    if (err != 0 || self->piece.type == kValue_Never) {
        self->needsNewline = false;
        return err;
    }

    Value_ToString(&self->piece);
    self->text = Value_GetCharacters(&self->piece);
    self->length = Value_GetLength(&self->piece);
    if (self->needsNewline && source->type == kValue_String && self->length > 0 && self->text[self->length - 1] == '\n') {
        self->needsNewline = false;
    }

    return 0;
}

int TextReader_Close(TextReader* _Nonnull self, bool canRaise)
{
    return close_value(&self->source, canRaise);
}


////////////////////////////////////////////////////////////////////////////////
// ElementReader
////////////////////////////////////////////////////////////////////////////////

int ElementReader_Init(ElementReader* _Nonnull self, const Value* _Nonnull source)
{
    const bool isStream = (source->type == kValue_Stream) ? true : false;

    if (source->type == kValue_String || (isStream && source->u.stream->kind != kStreamKind_Elements)) {
        return ENOTELEMENTS;
    }
    if (!isStream && source->type != kValue_Array) {
        return ETYPEMISMATCH;
    }

    Value_InitCopy(&self->source, source);
    self->index = 0;
    return 0;
}

void ElementReader_Deinit(ElementReader* _Nonnull self)
{
    Value_Deinit(&self->source);
}

int ElementReader_Next(ElementReader* _Nonnull self, Value* _Nonnull pOutElement)
{
    if (self->source.type == kValue_Stream) {
        return Stream_Next(self->source.u.stream, pOutElement);
    }

    if (self->index < Value_GetCount(&self->source)) {
        Value_InitCopy(pOutElement, Value_GetElement(&self->source, self->index++));
    }
    else {
        Value_InitNever(pOutElement);
    }
    return 0;
}

int ElementReader_Close(ElementReader* _Nonnull self, bool canRaise)
{
    return close_value(&self->source, canRaise);
}
