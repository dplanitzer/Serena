// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef ConstantsPool_h
#define ConstantsPool_h

#include "Errors.h"
#include "Value.h"


typedef struct Constant {
    struct Constant* _Nullable  next;       // Next constant in hash chain
    Value                       value;
} Constant;


typedef struct ConstantsPool {
    Constant **     hashtable;
    size_t          hashtableCapacity;
    size_t          count;                  // Number of constants in the pool
} ConstantsPool;


extern ConstantsPool* _Nonnull ConstantsPool_Create(void);
extern void ConstantsPool_Destroy(ConstantsPool* _Nullable self);

// Returns the number of constants in the pool.
#define ConstantsPool_GetCount(__self) (__self)->count

// Removes all constants from the pool.
extern void ConstantsPool_RemoveAll(ConstantsPool* _Nonnull self);

// Returns a uniqued string value from the constant pool. The string is added to
// the pool if it doesn't already exist there. Note that the pool owns the returned
// value: do not call Value_Deinit() on it and do not use it anymore once the
// constant has been removed from the pool. Use Value_InitCopy() to create a copy
// that is independent of the pool.
extern void ConstantsPool_GetStringValue(ConstantsPool* _Nonnull self, const char* _Nonnull str, size_t len, Value* _Nonnull vp);

#endif  /* ConstantsPool_h */
