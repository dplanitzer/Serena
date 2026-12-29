// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Value.h"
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

    self->retainCount = 1;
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
    self->retainCount++;
}

static void RCString_Release(RCString* _Nonnull self)
{
    self->retainCount--;
    if (self->retainCount == 0) {
        free(self);
    }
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

void Value_InitCopy(Value* _Nonnull self, const Value* _Nonnull other)
{
    *self = *other;

    switch (self->type) {
        case kValue_String:
            if ((self->flags & kValueFlag_NoCopy) == 0) {
                RCString_Retain(self->u.rcString);
            }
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
    // Nil can be compared with a value of any type. It is only equal to itself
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
    else if (len == 3 && !memcmp(str, "nil", 3)) {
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
        case kValue_Void:       return 3;   // 'nil'
        case kValue_Bool:       return 5;   // 'true' or 'false'
        case kValue_Integer:    return __INT_MAX_BASE_10_DIGITS + 1;    // decimal digits plus sign
        case kValue_String:     return Value_GetLength(self);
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
            src = "nil";
            nchars = __min(3, bufSize - 1);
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
            fputs("nil", stream);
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

        default:
            break;
    }
}
