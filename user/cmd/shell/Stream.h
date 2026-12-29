// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef Stream_h
#define Stream_h

#include "Value.h"

struct Stream;


typedef enum StreamKind {
    kStreamKind_Output,     // Text. The output of a command
    kStreamKind_Text,       // Text. This is the exact text and not something that was printed
    kStreamKind_Elements    // The elements of an array
} StreamKind;


typedef struct StreamClass {
    // Returns the next piece in 'pOutPiece', which the caller then owns. This is a string if the
    // stream produces text and an element otherwise.
    // Doesn't touch 'pOutPiece' at the end of the stream
    int (* _Nonnull next)(struct Stream* _Nonnull self, Value* _Nonnull pOutPiece);

    // See Stream_Close(). An exception must not be raised if 'canRaise' is false. NULL if there
    // is nothing to do
    int (* _Nullable close)(struct Stream* _Nonnull self, bool canRaise);

    // Frees everything except for the stream itself. The stream is already closed
    void (* _Nonnull deinit)(struct Stream* _Nonnull self);
} StreamClass;


// A stream produces text or the elements of an array piece by piece and only when somebody asks for the next piece. It
// is what a command receives from the command to its left in a pipe.
//
// A stream may be a value (kValue_Stream) while a pipe is executed. A script never sees such
// a value: a stream turns into a string or an array before it is assigned to a variable, used as an
// argument, etc.
//
// Errors: a stream may fail long after the command that has created it has returned. So it
// raises the exception itself, in the name of this command, and returns ERAISED.
typedef struct Stream {
    const StreamClass* _Nonnull cls;
    int32_t                     retainCount;
    StreamKind                  kind;
    bool                        isDone;     // The stream has reached its end, has failed or was closed
} Stream;


// Initializes the base of a stream.
extern void Stream_Init(Stream* _Nonnull self, const StreamClass* _Nonnull cls, StreamKind kind);

// Closes the stream if this is the last reference. Errors are ignored in this case.
extern void Stream_Release(Stream* _Nonnull self);

#define Stream_Retain(__self) \
    (__self)->retainCount++

#define Stream_IsShared(__self) \
    (((__self)->retainCount > 1) ? true : false)

// Returns the next piece of text or the next element. The type of the value is kValue_Never if there are no
// more pieces.
extern int Stream_Next(Stream* _Nonnull self, Value* _Nonnull pOutPiece);

// Tells the stream that nobody is interested in the rest of its text. Does nothing if the
// stream has already reached its end. Returns an error if the source of the stream has
// failed. It doesn't count as a failure if this happened because of the close.
extern int Stream_Close(Stream* _Nonnull self, bool canRaise);

// Reads the rest of the stream and turns it into a string or an array. Removes a single newline
// from the end of the output of a command. 'pOutValue' is not initialized if this fails.
extern int Stream_Collect(Stream* _Nonnull self, Value* _Nonnull pOutValue);


// Creates a stream that produces a copy of the given text, which is the output of a command.
extern Stream* _Nonnull TextStream_Create(const char* _Nonnull text, size_t len);


// Turns any value into text, piece by piece:
//
// - string:      as it is
// - array:       every element on a line of its own
// - dictionary:  JSON text
// - null:        nothing
// - stream:      like a string or an array
typedef struct TextReader {
    Value                   source;         // kValue_Never if there is none
    size_t                  index;          // Next element of an array
    bool                    addsNewline;
    bool                    needsNewline;
    Value                   piece;          // Owns 'text'
    const char* _Nullable   text;           // The user of the reader may move this forward
    size_t                  length;
} TextReader;

// A string, number, etc. ends with a newline if 'addsNewline' is true. This doesn't apply to
// a stream.
extern void TextReader_Init(TextReader* _Nonnull self, const Value* _Nullable source, bool addsNewline);
extern void TextReader_Deinit(TextReader* _Nonnull self);

// Replaces 'text' with the next piece, which may be empty. 'text' is NULL at the end.
extern int TextReader_Next(TextReader* _Nonnull self);

// See Stream_Close().
extern int TextReader_Close(TextReader* _Nonnull self, bool canRaise);


// Returns the elements of an array or a stream one after the other.
typedef struct ElementReader {
    Value   source;
    size_t  index;
} ElementReader;

// Returns ENOTELEMENTS if 'source' is text and ETYPEMISMATCH if it is something else that has
// no elements. There's no need to call ElementReader_Deinit() in this case.
extern int ElementReader_Init(ElementReader* _Nonnull self, const Value* _Nonnull source);
extern void ElementReader_Deinit(ElementReader* _Nonnull self);

// Returns the next element. The caller owns it. Its type is kValue_Never at the end.
extern int ElementReader_Next(ElementReader* _Nonnull self, Value* _Nonnull pOutElement);

// See Stream_Close().
extern int ElementReader_Close(ElementReader* _Nonnull self, bool canRaise);

#endif  /* Stream_h */
