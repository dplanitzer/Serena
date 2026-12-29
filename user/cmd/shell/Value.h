// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef Value_h
#define Value_h

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <ext/atomic.h>

typedef enum ValueType {
    kValue_Never = 0,           // Bottom type (uninhabited)
    //kValue_Any,                  Top type (default for variable without explicit type information)
    kValue_Void,                // Has a single value: null
    kValue_Bool,
    kValue_Integer,
    kValue_String,
    kValue_Array,
    kValue_Dictionary,
    kValue_Stream,              // Only exists inside of a pipe. See Stream.h
} ValueType;


typedef enum ValueFlags {
    kValueFlag_NoCopy = 1,      // Set if the value does not own the string backing store (it's provided and owned by someone outside the VM)
    kValueFlag_Word = 2,        // Set if the value is an argument that starts with unquoted text. Only a word can be an option
} ValueFlags;


// The retain counts of strings, arrays and dictionaries are atomic because VMs on different
// vcpus may share them. A stream always belongs to a single VM.
typedef struct RCString {
    atomic_int  retainCount;
    size_t      capacity;       // Includes the trailing nul
    size_t      length;         // Excludes the trailing nul
    char        characters[1];
} RCString;


struct RCArray;
struct Stream;

// Arrays and dictionaries can not be nested deeper than this. Code that works on the elements
// is recursive and has to get by with the stack space that is left for it
#define MAX_ARRAY_DEPTH 16


// Internal value data representation
typedef union ValueData {
    struct NoCopyString {
        const char* _Nonnull    characters;
        size_t                  length;
    }                   noCopyString;
    RCString* _Nonnull  rcString;
    struct RCArray* _Nonnull    rcArray;    // Array and dictionary
    struct Stream* _Nonnull     stream;
    bool                b;
    int32_t             i32;
} ValueData;


// A typed value
typedef struct Value {
    uint8_t     type;
    uint8_t     flags;
    uint8_t     reserved[2];
    ValueData   u;
} Value;


#define Value_InitNever(__self) \
    (__self)->type = kValue_Never; \
    (__self)->flags = 0

#define Value_InitVoid(__self) \
    (__self)->type = kValue_Void; \
    (__self)->flags = 0

#define Value_InitBool(__self, __b) \
    (__self)->type = kValue_Bool; \
    (__self)->flags = 0; \
    (__self)->u.b = (__b)

#define Value_InitInteger(__self, __i32) \
    (__self)->type = kValue_Integer; \
    (__self)->flags = 0; \
    (__self)->u.i32 = (__i32)

#define Value_InitEmptyString(__self) \
    Value_InitCString(__self, "", kValueFlag_NoCopy)

// Takes ownership of the stream.
#define Value_InitStream(__self, __stream) \
    (__self)->type = kValue_Stream; \
    (__self)->flags = 0; \
    (__self)->u.stream = (__stream)

extern void Value_InitCString(Value* _Nonnull self, const char* str, ValueFlags flags);
extern void Value_InitString(Value* _Nonnull self, const char* buf, size_t nbytes, ValueFlags flags);

// Creates an array with copies of the values 'values'. Returns ETOODEEP if the array would
// be nested too deeply. 'self' is not initialized in this case.
extern int Value_InitArray(Value* _Nonnull self, const Value* _Nullable values, size_t count);

// Creates a dictionary. 'values' is a list of 'count' keys and values: key 1, value 1, key 2,
// value 2, ... The last value wins if a key appears more than once. Returns ETYPEMISMATCH if
// a key is not a string and ETOODEEP if the dictionary would be nested too deeply. 'self' is
// not initialized in these cases.
extern int Value_InitDictionary(Value* _Nonnull self, const Value* _Nullable values, size_t count);

// Creates a string with the JSON text of 'other'.
extern void Value_InitJSON(Value* _Nonnull self, const Value* _Nonnull other);

// Creates an efficient copy of 'other'. The copy is in the sense efficient that
// 'other' and 'self' will share the same backing store if 'other' is a string,
// an array or a dictionary.
// The backing store is only copied if either value is mutated later on.
extern void Value_InitCopy(Value* _Nonnull self, const Value* _Nonnull other);

extern void Value_Deinit(Value* _Nonnull self);


typedef enum UnaryOperation {
    kUnaryOp_Negative,          // (kArithmetic_Negative)
    kUnaryOp_Not,               // (kArithmetic_Not)
} UnaryOperation;

extern int Value_UnaryOp(Value* _Nonnull self, UnaryOperation op);


typedef enum BinaryOperation {
    kBinaryOp_Equals,           // (kArithmetic_Equals)
    kBinaryOp_NotEquals,        // .
    kBinaryOp_LessEquals,       // .
    kBinaryOp_GreaterEquals,    // .
    kBinaryOp_Less,             // .
    kBinaryOp_Greater,          // .
    kBinaryOp_Addition,         // .
    kBinaryOp_Subtraction,      // .
    kBinaryOp_Multiplication,   // .
    kBinaryOp_Division,         // .
    kBinaryOp_Modulo,           // (kArithmetic_Modulo)
} BinaryOperation;

extern int Value_BinaryOp(Value* _Nonnull lhs_r, const Value* _Nonnull rhs, BinaryOperation op);

// Converts the provided value to its string representation. Does nothing if the
// value is already a string. The string representation of an array or
// dictionary is its JSON text.
extern void Value_ToString(Value* _Nonnull self);

// Converts the first value in the provided value array to a string that
// represents the string value of all values in the provided array.
extern void ValueArray_ToString(Value _Nonnull values[], size_t nValues);

// Converts a string value to an integer, bool or null if the text of the string is
// exactly what we would get if we would convert the new value back to a string. So
// '7' and '-5' become integers. '007', '-0' and a number that is too big for an
// integer stay strings.
extern void Value_FromLiteral(Value* _Nonnull self);

// Writes the string representation of the given value to the given I/O stream.
extern void Value_Write(const Value* _Nonnull self, FILE* _Nonnull stream);

// Returns the length of a string value; 0 is returned if the value is not a
// string.
extern size_t Value_GetLength(const Value* _Nonnull self);

// Returns a pointer to the immutable characters of a string value; a pointer to
// an empty string is returned if the value is not a string value.
extern const char* _Nonnull Value_GetCharacters(const Value* _Nonnull self);

// Returns the number of elements of an array or the number of keys of a dictionary; 0 is
// returned if the value is neither.
extern size_t Value_GetCount(const Value* _Nonnull self);

// Returns the element at 'idx' of an array. The index has to be valid.
extern const Value* _Nonnull Value_GetElement(const Value* _Nonnull self, size_t idx);

// Returns a reference to the element with the index or key 'idx'. An array needs an integer
// and a dictionary a string. Returns ETYPEMISMATCH otherwise. Returns EINDEX if an array has no
// such element. The element is Void if a dictionary doesn't have the key.
extern int Value_LookupElement(const Value* _Nonnull self, const Value* _Nonnull idx, const Value* _Nullable * _Nonnull pOutElement);

// Replaces an element. 'indices' leads to the element: the first index applies to 'self',
// the second one to the element that the first one selects, and so on. Adds the last key to
// its dictionary if it doesn't exist yet.
extern int Value_SetElement(Value* _Nonnull self, const Value* _Nonnull indices, size_t nIndices, const Value* _Nonnull newElement);

// Assumes that the receiver and 'other' are strings and concatenates the string
// values and assigns the result to 'self'.
extern void Value_Appending(Value* _Nonnull self, const Value* _Nonnull other);

// Returns the max length of the string that represents the value of the Value.
// Note that the actual string returned by Value_GetString() may be shorter,
// although it will never be longer than the value returned by this function.
extern size_t Value_GetMaxStringLength(const Value* _Nonnull self);

// Copies up to 'bufSize' - 1 characters of the Value's value converted to a
// string to the given buffer. Returns the number of characters written to 'buf'
// (excluding the nul-terminator).
extern size_t Value_GetString(const Value* _Nonnull self, size_t bufSize, char* _Nonnull buf);

#endif  /* Value_h */
