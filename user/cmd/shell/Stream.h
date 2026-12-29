// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef Stream_h
#define Stream_h

#include "Value.h"

struct Stream;


typedef struct StreamClass {
    // Returns the next piece of text in 'pOutPiece', which is a string that the caller owns.
    // Doesn't touch 'pOutPiece' at the end of the stream
    int (* _Nonnull next)(struct Stream* _Nonnull self, Value* _Nonnull pOutPiece);

    // See Stream_Close(). An exception must not be raised if 'canRaise' is false. NULL if there
    // is nothing to do
    int (* _Nullable close)(struct Stream* _Nonnull self, bool canRaise);

    // Frees everything except for the stream itself. The stream is already closed
    void (* _Nonnull deinit)(struct Stream* _Nonnull self);
} StreamClass;


// A stream produces text piece by piece and only when somebody asks for the next piece. It
// is what a command receives from the command to its left in a pipe.
//
// A stream may be a value (kValue_Stream) while a pipe is executed. A script never sees such
// a value: a stream turns into a string before it is assigned to a variable, used as an
// argument, etc.
//
// Errors: a stream may fail long after the command that has created it has returned. So it
// raises the exception itself, in the name of this command, and returns ERAISED.
typedef struct Stream {
    const StreamClass* _Nonnull cls;
    int32_t                     retainCount;
    bool                        isDone;     // The stream has reached its end, has failed or was closed
} Stream;


// Initializes the base of a stream.
extern void Stream_Init(Stream* _Nonnull self, const StreamClass* _Nonnull cls);

// Closes the stream if this is the last reference. Errors are ignored in this case.
extern void Stream_Release(Stream* _Nonnull self);

#define Stream_Retain(__self) \
    (__self)->retainCount++

#define Stream_IsShared(__self) \
    (((__self)->retainCount > 1) ? true : false)

// Returns the next piece of text. The type of the value is kValue_Never if there are no
// more pieces.
extern int Stream_Next(Stream* _Nonnull self, Value* _Nonnull pOutPiece);

// Tells the stream that nobody is interested in the rest of its text. Does nothing if the
// stream has already reached its end. Returns an error if the source of the stream has
// failed. It doesn't count as a failure if this happened because of the close.
extern int Stream_Close(Stream* _Nonnull self, bool canRaise);

// Reads the rest of the stream and turns it into a string. Removes a single newline from the
// end. 'pOutValue' is not initialized if this fails.
extern int Stream_Collect(Stream* _Nonnull self, Value* _Nonnull pOutValue);


// Creates a stream that produces a copy of the given text.
extern Stream* _Nonnull TextStream_Create(const char* _Nonnull text, size_t len);

#endif  /* Stream_h */
