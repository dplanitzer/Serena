// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "OpStack.h"
#include <string.h>
#include <ext/stdio.h>


OpStack* _Nonnull OpStack_Create()
{
    OpStack* self = calloc(1, sizeof(OpStack));

    self->values = malloc(sizeof(Value) * OPSTACK_CAPACITY);
    self->capacity = OPSTACK_CAPACITY;
    self->count = 0;
    
    return self;
}

void OpStack_Destroy(OpStack* _Nullable self)
{
    if (self) {
        OpStack_PopAll(self);

        free(self->values);
        self->values = NULL;

        free(self);
    }
}

static Value* _Nullable _OpStack_Push(OpStack* _Nonnull self)
{
    return (self->count < self->capacity) ? &self->values[self->count++] : NULL;
}

int OpStack_Push(OpStack* _Nonnull self, const Value* _Nonnull value)
{
    Value* vp = _OpStack_Push(self);

    if (vp == NULL) {
        return ESTACKOVERFLOW;
    }
    Value_InitCopy(vp, value);
    return 0;
}

int OpStack_PushVoid(OpStack* _Nonnull self)
{
    Value* vp = _OpStack_Push(self);

    if (vp == NULL) {
        return ESTACKOVERFLOW;
    }
    Value_InitVoid(vp);
    return 0;
}

int OpStack_PushBool(OpStack* _Nonnull self, bool flag)
{
    Value* vp = _OpStack_Push(self);

    if (vp == NULL) {
        return ESTACKOVERFLOW;
    }
    Value_InitBool(vp, flag);
    return 0;
}

int OpStack_PushInteger(OpStack* _Nonnull self, int32_t i32)
{
    Value* vp = _OpStack_Push(self);

    if (vp == NULL) {
        return ESTACKOVERFLOW;
    }
    Value_InitInteger(vp, i32);
    return 0;
}

int OpStack_PushCString(OpStack* _Nonnull self, const char* str)
{
    Value* vp = _OpStack_Push(self);

    if (vp == NULL) {
        return ESTACKOVERFLOW;
    }

    if (*str != '\0') {
        Value_InitCString(vp, str, 0);
    }
    else {
        Value_InitEmptyString(vp);
    }
    return 0;
}

int OpStack_PushString(OpStack* _Nonnull self, const char* str, size_t len)
{
    Value* vp = _OpStack_Push(self);

    if (vp == NULL) {
        return ESTACKOVERFLOW;
    }

    if (len > 0) {
        Value_InitString(vp, str, len, 0);
    }
    else {
        Value_InitEmptyString(vp);
    }
    return 0;
}

void OpStack_PopAll(OpStack* _Nonnull self)
{
    for (size_t i = 0; i < self->count; i++) {
        Value_Deinit(&self->values[i]);
    }
    self->count = 0;
}

int OpStack_Pop(OpStack* _Nonnull self)
{
    if (self->count > 0) {
        Value_Deinit(&self->values[--self->count]);
        return 0;
    }
    else {
        return EUNDERFLOW;
    }
}

int OpStack_PopSome(OpStack* _Nonnull self, size_t count)
{
    if (self->count < count) {
        return EUNDERFLOW;
    }

    while (count-- > 0) {
        Value_Deinit(&self->values[--self->count]);
    }
    return 0;
}

Value* _Nullable OpStack_GetTos(OpStack* _Nonnull self)
{
    return (self->count > 0) ? &self->values[self->count - 1] : NULL;
}

Value* _Nullable OpStack_GetNth(OpStack* _Nonnull self, size_t idx)
{
    return (self->count > idx) ? &self->values[self->count - (1 + idx)] : NULL;
} 

#if 0
void OpStack_Print(OpStack* _Nonnull self)
{
    iprintf("op-stack(%d) {\n", (int)self->count);
    for (int i = self->count - 1; i >= 0; i--) {
        fputs("  ", stdout);
        Value_Write(&self->values[i], stdout);
        putchar('\n');
    }
    puts("}");
}
#endif
