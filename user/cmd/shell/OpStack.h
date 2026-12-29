// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef OpStack_h
#define OpStack_h

#include "Errors.h"
#include "Value.h"


// The operand stack has a fixed size. So a value on the stack never moves and a pointer
// to it is good until the value is popped.
#define OPSTACK_CAPACITY    1024

typedef struct OpStack {
    Value* _Nonnull values;
    size_t          capacity;
    size_t          count;
} OpStack;


extern OpStack* _Nonnull OpStack_Create(void);
extern void OpStack_Destroy(OpStack* _Nullable self);

// Pushes the given value on top of the operand stack. The push functions return
// ESTACKOVERFLOW and push nothing if the stack is full.
extern int OpStack_Push(OpStack* _Nonnull self, const Value* _Nonnull value);

extern int OpStack_PushVoid(OpStack* _Nonnull self);
extern int OpStack_PushBool(OpStack* _Nonnull self, bool flag);
extern int OpStack_PushInteger(OpStack* _Nonnull self, int32_t i32);
extern int OpStack_PushCString(OpStack* _Nonnull self, const char* str);
extern int OpStack_PushString(OpStack* _Nonnull self, const char* str, size_t len);

// Pops all values from the stack.
extern void OpStack_PopAll(OpStack* _Nonnull self);

// Pops the top-most entry off the operand stack.
extern int OpStack_Pop(OpStack* _Nonnull self);

// Pops the top-most 'count' entries off the operand stack.
extern int OpStack_PopSome(OpStack* _Nonnull self, size_t count);

// Pops all entries above the first (bottom-most) 'count' entries.
#define OpStack_PopToCount(__self, __count) \
    (void)OpStack_PopSome(__self, (__self)->count - (__count))

// Returns the number of entries on the operand stack.
#define OpStack_GetCount(__self) (__self)->count

// Returns true if the operand stack is empty
#define OpStack_IsEmpty(__self) (((__self)->count == 0) ? true : false)

// Returns a pointer to the top-most entry on the operand stack. NULL is returned
// if the stack is empty.
extern Value* _Nullable OpStack_GetTos(OpStack* _Nonnull self);

// Returns a pointer to the entry at index 'idx' relative to the top of the
// operand stack. NULL is returned on an underflow.
extern Value* _Nullable OpStack_GetNth(OpStack* _Nonnull self, size_t idx);

//extern void OpStack_Print(OpStack* _Nonnull self);

#endif  /* OpStack_h */
