// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Value.h"
#include "Stream.h"
#include "Utilities.h"
#include <assert.h>
#include <string.h>
#include <ext/limits.h>
#include <ext/math.h>
#include <ext/stdlib.h>

#define TUPLE_2(__1, __2) (((__2) << 8) | (__1))
#define TUPLE_3(__1, __2, __3) (((__3) << 16) | ((__2) << 8) | (__1))

// Size of a buffer that can hold any int32_t in decimal including the sign and
// the trailing nul
#define I32_STRING_BUFFER_SIZE  (__INT_MAX_BASE_10_DIGITS + 2)

// Integer arithmetic wraps around on overflow. The operations are done on
// unsigned values because signed overflow is undefined behavior in C
#define I32_WRAP(__u32) ((int32_t)(__u32))

// Note that non-trivial values (e.g. strings) use a copy-on-write strategy to
// defer copying the backing store until really needed. The backing store is
// reference counted. If a mutation should be done on a non-trivial value then
// the reference count is checked whether it is > 1 before the mutation is
// allowed. If the count is > 1, a copy of the backing store is made and the
// copy is assigned to the value that we want to mutate. Then the mutation can
// proceed on the value.


////////////////////////////////////////////////////////////////////////////////
// Reference Counted String
////////////////////////////////////////////////////////////////////////////////

static RCString* _Nonnull RCString_CreateWithCapacity(size_t capacity)
{
    RCString* self = malloc(sizeof(RCString) + capacity);

    atomic_init(&self->retainCount, 1);
    self->capacity = capacity;
    self->length = 0;

    return self;
}

static void RCString_SetCharacters(RCString* _Nonnull self, const char* _Nonnull buf, size_t nbytes)
{
    assert(self->capacity > nbytes);

    memcpy(self->characters, buf, nbytes);
    self->characters[nbytes] = '\0';
    self->length = nbytes;
}

static void RCString_Retain(RCString* _Nonnull self)
{
    (void)atomic_int_fetch_add(&self->retainCount, 1);
}

static void RCString_Release(RCString* _Nonnull self)
{
    if (atomic_int_fetch_sub(&self->retainCount, 1) == 1) {
        free(self);
    }
}


////////////////////////////////////////////////////////////////////////////////
// Reference Counted Array and Dictionary
////////////////////////////////////////////////////////////////////////////////

// An array can not contain itself because it is copied before it is changed if there is
// more than one reference to it.
// A dictionary is an array that holds the keys and values: key 1, value 1, key 2, ... This
// keeps the order of the keys and dictionaries are small enough for a linear search.
typedef struct RCArray {
    atomic_int  retainCount;
    int         depth;          // Number of nested arrays including this one. May be too big after an element was replaced
    size_t      count;
    Value       values[1];
} RCArray;


static RCArray* _Nonnull RCArray_Create(size_t count)
{
    RCArray* self = malloc(sizeof(RCArray) + sizeof(Value) * count);

    atomic_init(&self->retainCount, 1);
    self->depth = 1;
    self->count = count;

    return self;
}

static int get_depth(const Value* _Nonnull vp)
{
    return (vp->type == kValue_Array || vp->type == kValue_Dictionary) ? vp->u.rcArray->depth : 0;
}

static void RCArray_InitElements(RCArray* _Nonnull self, size_t idx, const Value* _Nullable values, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        Value* vp = &self->values[idx + i];

        Value_InitCopy(vp, &values[i]);
        vp->flags &= ~kValueFlag_Word;
        self->depth = __max(self->depth, get_depth(vp) + 1);
    }
}

// Returns the index of the key. The value follows the key. Returns the number of elements if
// the dictionary doesn't have this key.
static size_t RCArray_FindKey(const RCArray* _Nonnull self, const Value* _Nonnull key)
{
    const char* str = Value_GetCharacters(key);
    const size_t len = Value_GetLength(key);
    size_t i = 0;

    while (i < self->count) {
        const Value* vp = &self->values[i];

        if (Value_GetLength(vp) == len && !memcmp(Value_GetCharacters(vp), str, len)) {
            break;
        }
        i += 2;
    }

    return i;
}

static void RCArray_Release(RCArray* _Nonnull self)
{
    if (atomic_int_fetch_sub(&self->retainCount, 1) == 1) {
        for (size_t i = 0; i < self->count; i++) {
            Value_Deinit(&self->values[i]);
        }
        free(self);
    }
}


////////////////////////////////////////////////////////////////////////////////
// JSON
////////////////////////////////////////////////////////////////////////////////

typedef struct JSONWriter {
    char* _Nullable buf;    // Only counts the characters if NULL
    size_t          length;
} JSONWriter;


static void json_put(JSONWriter* _Nonnull self, const char* _Nonnull str, size_t len)
{
    if (self->buf) {
        memcpy(&self->buf[self->length], str, len);
    }
    self->length += len;
}

static void json_put_string(JSONWriter* _Nonnull self, const char* _Nonnull str, size_t len)
{
    static const char hexDigits[] = "0123456789abcdef";
    char esc[6] = {'\\', 'u', '0', '0', '0', '0'};

    json_put(self, "\"", 1);
    for (size_t i = 0; i < len; i++) {
        const unsigned char ch = (unsigned char)str[i];

        switch (ch) {
            case '"':   json_put(self, "\\\"", 2); break;
            case '\\':  json_put(self, "\\\\", 2); break;
            case '\b':  json_put(self, "\\b", 2); break;
            case '\f':  json_put(self, "\\f", 2); break;
            case '\n':  json_put(self, "\\n", 2); break;
            case '\r':  json_put(self, "\\r", 2); break;
            case '\t':  json_put(self, "\\t", 2); break;

            default:
                if (ch < 0x20) {
                    esc[4] = hexDigits[ch >> 4];
                    esc[5] = hexDigits[ch & 0x0f];
                    json_put(self, esc, sizeof(esc));
                }
                else {
                    json_put(self, &str[i], 1);
                }
                break;
        }
    }
    json_put(self, "\"", 1);
}

// Writes a value that is not an array or dictionary. This is a separate function so that the buffer
// doesn't take up stack space on every level of a nested array
static void json_put_scalar(JSONWriter* _Nonnull self, const Value* _Nonnull vp)
{
    if (vp->type == kValue_String) {
        json_put_string(self, Value_GetCharacters(vp), Value_GetLength(vp));
    }
    else {
        char buf[I32_STRING_BUFFER_SIZE];

        json_put(self, buf, Value_GetString(vp, sizeof(buf), buf));
    }
}

static void json_put_value(JSONWriter* _Nonnull self, const Value* _Nonnull vp)
{
    const bool isDict = (vp->type == kValue_Dictionary) ? true : false;

    if (vp->type != kValue_Array && !isDict) {
        json_put_scalar(self, vp);
        return;
    }

    json_put(self, (isDict) ? "{" : "[", 1);
    for (size_t i = 0; i < vp->u.rcArray->count; i++) {
        if (i > 0) {
            json_put(self, (isDict && (i & 1) == 1) ? ": " : ", ", 2);
        }
        json_put_value(self, &vp->u.rcArray->values[i]);
    }
    json_put(self, (isDict) ? "}" : "]", 1);
}

static size_t json_length(const Value* _Nonnull vp)
{
    JSONWriter w = {NULL, 0};

    json_put_value(&w, vp);
    return w.length;
}

void Value_InitJSON(Value* _Nonnull self, const Value* _Nonnull other)
{
    const size_t len = json_length(other);
    RCString* str = RCString_CreateWithCapacity(len + 1);
    JSONWriter w = {str->characters, 0};

    json_put_value(&w, other);
    str->characters[len] = '\0';
    str->length = len;

    self->type = kValue_String;
    self->flags = 0;
    self->u.rcString = str;
}


////////////////////////////////////////////////////////////////////////////////
// Value
////////////////////////////////////////////////////////////////////////////////

void Value_InitCString(Value* _Nonnull self, const char* str, ValueFlags flags)
{
    const size_t len = strlen(str);

    self->type = kValue_String;
    self->flags = flags;

    if ((flags & kValueFlag_NoCopy) == kValueFlag_NoCopy) {
        self->u.noCopyString.characters = str;
        self->u.noCopyString.length = len;
    }
    else {
        self->u.rcString = RCString_CreateWithCapacity(len + 1);
        RCString_SetCharacters(self->u.rcString, str, len);
    }
}

void Value_InitString(Value* _Nonnull self, const char* buf, size_t nbytes, ValueFlags flags)
{
    self->type = kValue_String;
    self->flags = flags;

    if ((flags & kValueFlag_NoCopy) == kValueFlag_NoCopy) {
        self->u.noCopyString.characters = buf;
        self->u.noCopyString.length = nbytes;
    }
    else {
        self->u.rcString = RCString_CreateWithCapacity(nbytes + 1);
        RCString_SetCharacters(self->u.rcString, buf, nbytes);
    }
}

int Value_InitArray(Value* _Nonnull self, const Value* _Nullable values, size_t count)
{
    RCArray* array = RCArray_Create(count);

    RCArray_InitElements(array, 0, values, count);
    if (array->depth > MAX_ARRAY_DEPTH) {
        RCArray_Release(array);
        return ETOODEEP;
    }

    self->type = kValue_Array;
    self->flags = 0;
    self->u.rcArray = array;
    return 0;
}

int Value_InitDictionary(Value* _Nonnull self, const Value* _Nullable values, size_t count)
{
    RCArray* dict = RCArray_Create(count);
    int err = 0;

    dict->count = 0;
    for (size_t i = 0; i < count; i += 2) {
        if (values[i].type != kValue_String) {
            err = ETYPEMISMATCH;
            break;
        }

        const size_t idx = RCArray_FindKey(dict, &values[i]);
        if (idx < dict->count) {
            Value_Deinit(&dict->values[idx + 1]);
            RCArray_InitElements(dict, idx + 1, &values[i + 1], 1);
        }
        else {
            RCArray_InitElements(dict, idx, &values[i], 2);
            dict->count += 2;
        }
    }

    if (err == 0 && dict->depth > MAX_ARRAY_DEPTH) {
        err = ETOODEEP;
    }
    if (err != 0) {
        RCArray_Release(dict);
        return err;
    }

    self->type = kValue_Dictionary;
    self->flags = 0;
    self->u.rcArray = dict;
    return 0;
}

void Value_InitCopy(Value* _Nonnull self, const Value* _Nonnull other)
{
    *self = *other;

    switch (self->type) {
        case kValue_String:
            if ((self->flags & kValueFlag_NoCopy) == 0) {
                RCString_Retain(self->u.rcString);
            }
            break;

        case kValue_Array:
        case kValue_Dictionary:
            (void)atomic_int_fetch_add(&self->u.rcArray->retainCount, 1);
            break;

        case kValue_Stream:
            Stream_Retain(self->u.stream);
            break;

        default:
            break;
    }
}


void Value_Deinit(Value* _Nonnull self)
{
    switch (self->type) {
        case kValue_String:
            if ((self->flags & kValueFlag_NoCopy) == 0) {
                RCString_Release(self->u.rcString);
                self->u.rcString = NULL;
            }
            break;

        case kValue_Array:
        case kValue_Dictionary:
            RCArray_Release(self->u.rcArray);
            self->u.rcArray = NULL;
            break;

        case kValue_Stream:
            Stream_Release(self->u.stream);
            self->u.stream = NULL;
            break;

        default:
            break;
    }

    self->type = kValue_Never;
}

size_t Value_GetLength(const Value* _Nonnull self)
{
    if (self->type == kValue_String) {
        return ((self->flags & kValueFlag_NoCopy) == 0) ? self->u.rcString->length : self->u.noCopyString.length;
    }
    else {
        return 0;
    }
}

// Returns a pointer to the immutable characters of a string value; a pointer to
// an empty string is returned if the value is not a string value.
const char* _Nonnull Value_GetCharacters(const Value* _Nonnull self)
{
    if (self->type == kValue_String) {
        return ((self->flags & kValueFlag_NoCopy) == 0) ? self->u.rcString->characters : self->u.noCopyString.characters;
    }
    else {
        return "";
    }
}

size_t Value_GetCount(const Value* _Nonnull self)
{
    switch (self->type) {
        case kValue_Array:      return self->u.rcArray->count;
        case kValue_Dictionary: return self->u.rcArray->count / 2;
        default:                return 0;
    }
}

const Value* _Nonnull Value_GetElement(const Value* _Nonnull self, size_t idx)
{
    assert(self->type == kValue_Array && idx < self->u.rcArray->count);

    return &self->u.rcArray->values[idx];
}

int Value_LookupElement(const Value* _Nonnull self, const Value* _Nonnull idx, const Value* _Nullable * _Nonnull pOutElement)
{
    static const Value gNull = {kValue_Void, 0};

    *pOutElement = NULL;

    if (self->type == kValue_Dictionary && idx->type == kValue_String) {
        const RCArray* dict = self->u.rcArray;
        const size_t i = RCArray_FindKey(dict, idx);

        *pOutElement = (i < dict->count) ? &dict->values[i + 1] : &gNull;
        return 0;
    }

    if (self->type != kValue_Array || idx->type != kValue_Integer) {
        return ETYPEMISMATCH;
    }
    if (idx->u.i32 < 0 || (size_t)idx->u.i32 >= self->u.rcArray->count) {
        return EINDEX;
    }

    *pOutElement = &self->u.rcArray->values[idx->u.i32];
    return 0;
}

int Value_SetElement(Value* _Nonnull self, const Value* _Nonnull indices, size_t nIndices, const Value* _Nonnull newElement)
{
    Value* vp = self;
    const Value* ep = self;
    Value oldElement;

    // Don't change anything if this can't work
    for (size_t i = 0; i < nIndices; i++) {
        const int err = Value_LookupElement(ep, &indices[i], &ep);

        if (err != 0) {
            return err;
        }
    }
    if (nIndices + get_depth(newElement) > MAX_ARRAY_DEPTH) {
        return ETOODEEP;
    }

    for (size_t i = 0; i < nIndices; i++) {
        RCArray* array = vp->u.rcArray;

        if (atomic_int_load(&array->retainCount) > 1) {
            // Someone else uses this array too. Continue with our own copy
            RCArray* copy = RCArray_Create(array->count);

            RCArray_InitElements(copy, 0, array->values, array->count);
            RCArray_Release(array);
            vp->u.rcArray = copy;
            array = copy;
        }

        array->depth = __max(array->depth, (int)(nIndices - i) + get_depth(newElement));

        if (vp->type == kValue_Dictionary) {
            const size_t idx = RCArray_FindKey(array, &indices[i]);

            if (idx == array->count) {
                // Add the key. The value is set below
                array = realloc(array, sizeof(RCArray) + sizeof(Value) * (idx + 2));
                RCArray_InitElements(array, idx, &indices[i], 1);
                Value_InitVoid(&array->values[idx + 1]);
                array->count += 2;
                vp->u.rcArray = array;
            }
            vp = &array->values[idx + 1];
        }
        else {
            vp = &array->values[indices[i].u.i32];
        }
    }

    oldElement = *vp;
    Value_InitCopy(vp, newElement);
    vp->flags &= ~kValueFlag_Word;
    Value_Deinit(&oldElement);

    return 0;
}

// Elements with different types are not equal. This is not an error
static bool Value_IsEqual(const Value* _Nonnull self, const Value* _Nonnull other)
{
    if (self->type != other->type) {
        return false;
    }

    switch (self->type) {
        case kValue_Bool:
            return (self->u.b == other->u.b) ? true : false;

        case kValue_Integer:
            return (self->u.i32 == other->u.i32) ? true : false;

        case kValue_String: {
            const size_t len = Value_GetLength(self);

            return (len == Value_GetLength(other) && !memcmp(Value_GetCharacters(self), Value_GetCharacters(other), len)) ? true : false;
        }

        case kValue_Array: {
            const RCArray* lhs = self->u.rcArray;
            const RCArray* rhs = other->u.rcArray;

            if (lhs->count != rhs->count) {
                return false;
            }
            for (size_t i = 0; i < lhs->count; i++) {
                if (!Value_IsEqual(&lhs->values[i], &rhs->values[i])) {
                    return false;
                }
            }
            return true;
        }

        case kValue_Dictionary: {
            // The order of the keys doesn't matter
            const RCArray* lhs = self->u.rcArray;
            const RCArray* rhs = other->u.rcArray;

            if (lhs->count != rhs->count) {
                return false;
            }
            for (size_t i = 0; i < lhs->count; i += 2) {
                const size_t idx = RCArray_FindKey(rhs, &lhs->values[i]);

                if (idx == rhs->count || !Value_IsEqual(&lhs->values[i + 1], &rhs->values[idx + 1])) {
                    return false;
                }
            }
            return true;
        }

        default:
            return true;
    }
}

// Assumes that the receiver and 'other' are arrays and adds the elements of 'other' to the
// end of 'self'
static void Value_AppendingArray(Value* _Nonnull self, const Value* _Nonnull other)
{
    RCArray* lhs = self->u.rcArray;
    const RCArray* rhs = other->u.rcArray;
    RCArray* array = RCArray_Create(lhs->count + rhs->count);

    RCArray_InitElements(array, 0, lhs->values, lhs->count);
    RCArray_InitElements(array, lhs->count, rhs->values, rhs->count);
    RCArray_Release(lhs);
    self->u.rcArray = array;
}

void Value_Appending(Value* _Nonnull self, const Value* _Nonnull other)
{
    assert(self->type == kValue_String && other->type == kValue_String);

    const size_t lLen = Value_GetLength(self);
    const size_t rLen = Value_GetLength(other);

    if (rLen == 0) {
        return;
    }

    if (lLen == 0) {
        Value_Deinit(self);
        Value_InitCopy(self, other);
        return;
    }

    RCString* newString = RCString_CreateWithCapacity(lLen + rLen + 1);

    // Note that either string may be a no-copy string
    memcpy(newString->characters, Value_GetCharacters(self), lLen);
    memcpy(&newString->characters[lLen], Value_GetCharacters(other), rLen);
    newString->characters[lLen + rLen] = '\0';
    newString->length = lLen + rLen;

    Value_Deinit(self);
    self->type = kValue_String;
    self->flags = 0;
    self->u.rcString = newString;
}

static int xStrcmp(const char* _Nonnull lhs, size_t lhs_len, const char* _Nonnull rhs, size_t rhs_len)
{
    const size_t common_len = __min(lhs_len, rhs_len);
    const int r = memcmp(lhs, rhs, common_len);

    if (r != 0) {
        return r;
    }
    else {
        if (lhs_len < rhs_len) {
            return -1;
        }
        else if (lhs_len > rhs_len) {
            return 1;
        }
        else {
            return 0;
        }
    }
}

int Value_UnaryOp(Value* _Nonnull self, UnaryOperation op)
{
    switch (TUPLE_2(self->type, op)) {
        // Negation
        case TUPLE_2(kValue_Integer, kUnaryOp_Negative):
            self->u.i32 = I32_WRAP(0u - (uint32_t)self->u.i32);
            return 0;


        // Not
        case TUPLE_2(kValue_Bool, kUnaryOp_Not):
            self->u.b = !self->u.b;
            return 0;


        // Others
        default:
            return (self->type == kValue_Never) ? ENOVAL : ETYPEMISMATCH;
    }
}

int Value_BinaryOp(Value* _Nonnull lhs_r, const Value* _Nonnull rhs, BinaryOperation op)
{
    // Null can be compared with a value of any type. It is only equal to itself
    if ((op == kBinaryOp_Equals || op == kBinaryOp_NotEquals)
        && (lhs_r->type == kValue_Void || rhs->type == kValue_Void)
        && lhs_r->type != kValue_Never && rhs->type != kValue_Never) {
        const bool isEqual = (lhs_r->type == rhs->type) ? true : false;

        Value_Deinit(lhs_r);
        Value_InitBool(lhs_r, (op == kBinaryOp_Equals) ? isEqual : !isEqual);
        return 0;
    }

    switch (TUPLE_3(lhs_r->type, rhs->type, op)) {
        // Equals
        case TUPLE_3(kValue_Bool, kValue_Bool, kBinaryOp_Equals):
            lhs_r->u.b = (lhs_r->u.b == rhs->u.b) ? true : false;
            return 0;

        case TUPLE_3(kValue_Integer, kValue_Integer, kBinaryOp_Equals):
            lhs_r->type = kValue_Bool;
            lhs_r->u.b = (lhs_r->u.i32 == rhs->u.i32) ? true : false;
            return 0;

        case TUPLE_3(kValue_String, kValue_String, kBinaryOp_Equals): {
            const char* lhs_chars = Value_GetCharacters(lhs_r);
            const char* rhs_chars = Value_GetCharacters(rhs);
            const size_t lhs_len = Value_GetLength(lhs_r);
            const size_t rhs_len = Value_GetLength(rhs);
            const bool r = (lhs_len == rhs_len && !memcmp(lhs_chars, rhs_chars, lhs_len)) ? true : false;

            Value_Deinit(lhs_r);
            Value_InitBool(lhs_r, r);
            return 0;
        }


        case TUPLE_3(kValue_Array, kValue_Array, kBinaryOp_Equals):
        case TUPLE_3(kValue_Array, kValue_Array, kBinaryOp_NotEquals):
        case TUPLE_3(kValue_Dictionary, kValue_Dictionary, kBinaryOp_Equals):
        case TUPLE_3(kValue_Dictionary, kValue_Dictionary, kBinaryOp_NotEquals): {
            const bool isEqual = Value_IsEqual(lhs_r, rhs);

            Value_Deinit(lhs_r);
            Value_InitBool(lhs_r, (op == kBinaryOp_Equals) ? isEqual : !isEqual);
            return 0;
        }


        // NotEquals
        case TUPLE_3(kValue_Bool, kValue_Bool, kBinaryOp_NotEquals):
            lhs_r->u.b = (lhs_r->u.b != rhs->u.b) ? true : false;
            return 0;

        case TUPLE_3(kValue_Integer, kValue_Integer, kBinaryOp_NotEquals):
            lhs_r->type = kValue_Bool;
            lhs_r->u.b = (lhs_r->u.i32 != rhs->u.i32) ? true : false;
            return 0;

        case TUPLE_3(kValue_String, kValue_String, kBinaryOp_NotEquals): {
            const char* lhs_chars = Value_GetCharacters(lhs_r);
            const char* rhs_chars = Value_GetCharacters(rhs);
            const size_t lhs_len = Value_GetLength(lhs_r);
            const size_t rhs_len = Value_GetLength(rhs);
            const bool r = (lhs_len != rhs_len || memcmp(lhs_chars, rhs_chars, lhs_len)) ? true : false;

            Value_Deinit(lhs_r);
            Value_InitBool(lhs_r, r);
            return 0;
        }


        // LessEquals
        case TUPLE_3(kValue_Integer, kValue_Integer, kBinaryOp_LessEquals):
            lhs_r->type = kValue_Bool;
            lhs_r->u.b = (lhs_r->u.i32 <= rhs->u.i32) ? true : false;
            return 0;

        case TUPLE_3(kValue_String, kValue_String, kBinaryOp_LessEquals): {
            const char* lhs_chars = Value_GetCharacters(lhs_r);
            const char* rhs_chars = Value_GetCharacters(rhs);
            const size_t lhs_len = Value_GetLength(lhs_r);
            const size_t rhs_len = Value_GetLength(rhs);
            const bool r = (xStrcmp(lhs_chars, lhs_len, rhs_chars, rhs_len) <= 0) ? true : false;

            Value_Deinit(lhs_r);
            Value_InitBool(lhs_r, r);
            return 0;
        }


        // GreaterEquals
        case TUPLE_3(kValue_Integer, kValue_Integer, kBinaryOp_GreaterEquals):
            lhs_r->type = kValue_Bool;
            lhs_r->u.b = (lhs_r->u.i32 >= rhs->u.i32) ? true : false;
            return 0;

        case TUPLE_3(kValue_String, kValue_String, kBinaryOp_GreaterEquals): {
            const char* lhs_chars = Value_GetCharacters(lhs_r);
            const char* rhs_chars = Value_GetCharacters(rhs);
            const size_t lhs_len = Value_GetLength(lhs_r);
            const size_t rhs_len = Value_GetLength(rhs);
            const bool r = (xStrcmp(lhs_chars, lhs_len, rhs_chars, rhs_len) >= 0) ? true : false;

            Value_Deinit(lhs_r);
            Value_InitBool(lhs_r, r);
            return 0;
        }


        // Less
        case TUPLE_3(kValue_Integer, kValue_Integer, kBinaryOp_Less):
            lhs_r->type = kValue_Bool;
            lhs_r->u.b = (lhs_r->u.i32 < rhs->u.i32) ? true : false;
            return 0;

        case TUPLE_3(kValue_String, kValue_String, kBinaryOp_Less): {
            const char* lhs_chars = Value_GetCharacters(lhs_r);
            const char* rhs_chars = Value_GetCharacters(rhs);
            const size_t lhs_len = Value_GetLength(lhs_r);
            const size_t rhs_len = Value_GetLength(rhs);
            const bool r = (xStrcmp(lhs_chars, lhs_len, rhs_chars, rhs_len) < 0) ? true : false;

            Value_Deinit(lhs_r);
            Value_InitBool(lhs_r, r);
            return 0;
        }


        // Greater
        case TUPLE_3(kValue_Integer, kValue_Integer, kBinaryOp_Greater):
            lhs_r->type = kValue_Bool;
            lhs_r->u.b = (lhs_r->u.i32 > rhs->u.i32) ? true : false;
            return 0;

        case TUPLE_3(kValue_String, kValue_String, kBinaryOp_Greater): {
            const char* lhs_chars = Value_GetCharacters(lhs_r);
            const char* rhs_chars = Value_GetCharacters(rhs);
            const size_t lhs_len = Value_GetLength(lhs_r);
            const size_t rhs_len = Value_GetLength(rhs);
            const bool r = (xStrcmp(lhs_chars, lhs_len, rhs_chars, rhs_len) > 0) ? true : false;

            Value_Deinit(lhs_r);
            Value_InitBool(lhs_r, r);
            return 0;
        }


        // Addition
        case TUPLE_3(kValue_Integer, kValue_Integer, kBinaryOp_Addition):
            lhs_r->u.i32 = I32_WRAP((uint32_t)lhs_r->u.i32 + (uint32_t)rhs->u.i32);
            return 0;

        case TUPLE_3(kValue_String, kValue_String, kBinaryOp_Addition):
            Value_Appending(lhs_r, rhs);
            return 0;


        case TUPLE_3(kValue_Array, kValue_Array, kBinaryOp_Addition):
            Value_AppendingArray(lhs_r, rhs);
            return 0;


        // Subtraction
        case TUPLE_3(kValue_Integer, kValue_Integer, kBinaryOp_Subtraction):
            lhs_r->u.i32 = I32_WRAP((uint32_t)lhs_r->u.i32 - (uint32_t)rhs->u.i32);
            return 0;


        // Multiplication
        case TUPLE_3(kValue_Integer, kValue_Integer, kBinaryOp_Multiplication):
            lhs_r->u.i32 = I32_WRAP((uint32_t)lhs_r->u.i32 * (uint32_t)rhs->u.i32);
            return 0;


        // Division
        case TUPLE_3(kValue_Integer, kValue_Integer, kBinaryOp_Division):
            if (rhs->u.i32 == -1) {
                // INT32_MIN / -1 overflows. Wraps around to INT32_MIN
                lhs_r->u.i32 = I32_WRAP(0u - (uint32_t)lhs_r->u.i32);
                return 0;
            }
            else if (rhs->u.i32 != 0) {
                lhs_r->u.i32 = lhs_r->u.i32 / rhs->u.i32;
                return 0;
            } else {
                return EDIVBYZERO;
            }


        // Modulo
        case TUPLE_3(kValue_Integer, kValue_Integer, kBinaryOp_Modulo):
            if (rhs->u.i32 == -1) {
                // INT32_MIN % -1 overflows. The result is always 0
                lhs_r->u.i32 = 0;
                return 0;
            }
            else if (rhs->u.i32 != 0) {
                lhs_r->u.i32 = lhs_r->u.i32 % rhs->u.i32;
                return 0;
            } else {
                return EDIVBYZERO;
            }


        // Others
        default:
            if (lhs_r->type == kValue_Never || rhs->type == kValue_Never) {
                return ENOVAL;
            }
            else {
                return ETYPEMISMATCH;
            }
    }
}

// Converts the provided value to its string representation. Does nothing if the
// value is already a string.
void Value_ToString(Value* _Nonnull self)
{
    ValueArray_ToString(self, 1);
}

// Converts the first value in the provided value array to a string that
// represents the string value of all values in the provided array.
void ValueArray_ToString(Value _Nonnull values[], size_t nValues)
{
    Value* self = &values[0];
    size_t nchars = 0;

    if (nValues == 1 && self->type == kValue_String) {
        return;
    }

    for (size_t i = 0; i < nValues; i++) {
        nchars += Value_GetMaxStringLength(&values[i]);
    }

    RCString* newString = RCString_CreateWithCapacity(nchars + 1);

    nchars = 0;
    for (size_t i = 0; i < nValues; i++) {
        nchars += Value_GetString(&values[i], SIZE_MAX, &newString->characters[nchars]);
    }
    newString->characters[nchars] = '\0';
    newString->length = nchars;

    Value_Deinit(self);
    self->type = kValue_String;
    self->flags = 0;
    self->u.rcString = newString;
}

// Parses a decimal integer. Only accepts what itoa() would generate for the integer.
static bool parse_canonical_i32(const char* _Nonnull str, size_t len, int32_t* _Nonnull pOutVal)
{
    const bool isNegative = (len > 0 && str[0] == '-') ? true : false;
    uint32_t maxVal = INT32_MAX;
    uint32_t val = 0;
    size_t i = 0;

    if (isNegative) {
        maxVal++;
        i++;
    }

    if (i == len || (str[i] == '0' && len > 1)) {
        return false;
    }

    for (; i < len; i++) {
        if (str[i] < '0' || str[i] > '9') {
            return false;
        }

        const uint32_t digit = str[i] - '0';
        if (val > (maxVal - digit) / 10u) {
            return false;
        }
        val = val * 10u + digit;
    }

    if (isNegative) {
        val = ~val + 1;
    }

    *pOutVal = I32_WRAP(val);
    return true;
}

void Value_FromLiteral(Value* _Nonnull self)
{
    const char* str = Value_GetCharacters(self);
    const size_t len = Value_GetLength(self);
    int32_t i32;

    if (self->type != kValue_String) {
        return;
    }

    if (parse_canonical_i32(str, len, &i32)) {
        Value_Deinit(self);
        Value_InitInteger(self, i32);
    }
    else if (len == 4 && !memcmp(str, "true", 4)) {
        Value_Deinit(self);
        Value_InitBool(self, true);
    }
    else if (len == 5 && !memcmp(str, "false", 5)) {
        Value_Deinit(self);
        Value_InitBool(self, false);
    }
    else if (len == 4 && !memcmp(str, "null", 4)) {
        Value_Deinit(self);
        Value_InitVoid(self);
    }
}

// Returns the max length of the string that represents the value of the Value.
// Note that the actual string returned by Value_GetString() may be shorter,
// although it will never be longer than the value returned by this function.
size_t Value_GetMaxStringLength(const Value* _Nonnull self)
{
    switch (self->type) {
        case kValue_Void:       return 4;   // 'null'
        case kValue_Bool:       return 5;   // 'true' or 'false'
        case kValue_Integer:    return __INT_MAX_BASE_10_DIGITS + 1;    // decimal digits plus sign
        case kValue_String:     return Value_GetLength(self);
        case kValue_Array:
        case kValue_Dictionary: return json_length(self);
        default:                return 0;
    }
}

// Copies up to 'bufSize' - 1 characters of the Value's value converted to a
// string to the given buffer. Returns the number of characters written to 'buf'
// (excluding the nul-terminator).
size_t Value_GetString(const Value* _Nonnull self, size_t bufSize, char* _Nonnull buf)
{
    char d[I32_STRING_BUFFER_SIZE];
    const char* src;
    size_t nchars = 0;

    if (bufSize < 1) {
        return 0;
    }

    switch (self->type) {
        case kValue_Void:
            src = "null";
            nchars = __min(4, bufSize - 1);
            break;

        case kValue_Bool: {
            const size_t src_len = (self->u.b) ? 4 : 5;

            src = (self->u.b) ? "true" : "false";
            nchars = __min(src_len, bufSize - 1);
            break;
        }

        case kValue_Integer: {
            itoa(self->u.i32, d, 10);
            const size_t len = strlen(d);
            src = d;
            nchars = __min(len, bufSize - 1);
            break;
        }

        case kValue_String:
            src = Value_GetCharacters(self);
            nchars = __min(Value_GetLength(self), bufSize - 1);
            break;

        case kValue_Array:
        case kValue_Dictionary: {
            Value json;

            Value_InitJSON(&json, self);
            nchars = Value_GetString(&json, bufSize, buf);
            Value_Deinit(&json);
            return nchars;
        }

        default:
            src = "";
            nchars = 0;
            break;
    }

    memcpy(buf, src, nchars);
    buf[nchars] = '\0';
    return nchars;
}

void Value_Write(const Value* _Nonnull self, FILE* _Nonnull stream)
{
    char buf[I32_STRING_BUFFER_SIZE];

    switch (self->type) {
        case kValue_Void:
            fputs("null", stream);
            break;
            
        case kValue_Bool: 
            fputs((self->u.b) ? "true" : "false", stream);
            break;

        case kValue_Integer:
            itoa(self->u.i32, buf, 10);
            fputs(buf, stream);
            break;

        case kValue_String:
            fputs(Value_GetCharacters(self), stream);
            break;

        case kValue_Array:
        case kValue_Dictionary: {
            Value json;

            Value_InitJSON(&json, self);
            fputs(Value_GetCharacters(&json), stream);
            Value_Deinit(&json);
            break;
        }

        default:
            break;
    }
}
