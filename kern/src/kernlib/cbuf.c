//
//  cbuf.c
//  kernel
//
//  Created by Dietmar Planitzer on 5/30/21.
//  Copyright © 2021 Dietmar Planitzer. All rights reserved.
//

#include <assert.h>
#include <ext/bit.h>
#include <kern/cbuf.h>
#include <kern/kalloc.h>
#include <kern/kernlib.h>

#define kFlag_OwnsBuffer    1


errno_t cbuf_init(cbuf_t* _Nonnull self, size_t capacity)
{
    decl_try_err();
    const size_t pow2_capacity = pow2_ceil_sz(capacity);

    self->data = NULL;
    self->capacity = 0;
    self->readIdx = 0;
    self->writeIdx = 0;
    self->flags = 0;

    if (capacity == 0) {
        return EINVAL;
    }
    if (pow2_capacity == 0) {
        // 'capacity' is too big to be rounded up to a power of 2
        return ENOMEM;
    }

    err = kalloc(pow2_capacity, (void**) &self->data);
    if (err == EOK) {
        self->capacity = pow2_capacity;
        self->flags = kFlag_OwnsBuffer;
    }

    return err;
}

void cbuf_init_extbuf(cbuf_t* _Nonnull _Restrict self, char* _Nonnull _Restrict buf, size_t capacity)
{
    assert(capacity > 0 && (capacity & (capacity - 1)) == 0);

    self->data = buf;
    self->capacity = capacity;
    self->readIdx = 0;
    self->writeIdx = 0;
    self->flags = 0;
}

void cbuf_deinit(cbuf_t* _Nonnull self)
{
    if ((self->flags & kFlag_OwnsBuffer) == kFlag_OwnsBuffer) {
        kfree(self->data);
    }
    self->data = NULL;
    self->capacity = 0;
    self->readIdx = 0;
    self->writeIdx = 0;
    self->flags = 0;
}

size_t cbuf_put(cbuf_t* _Nonnull self, char byte)
{
    return _cbuf_put(self, byte);
}

size_t cbuf_puts(cbuf_t* _Nonnull _Restrict self, const void* _Nonnull _Restrict pBytes, size_t count)
{
    const size_t avail = cbuf_writable(self);
    
    if (count == 0 || avail == 0) {
        return 0;
    }
    
    const size_t nBytesToCopy = __min(avail, count);
    for (size_t i = 0; i < nBytesToCopy; i++) {
        self->data[__cbuf_mask_index(self, self->writeIdx + i)] = ((const char*)pBytes)[i];
    }
    self->writeIdx += nBytesToCopy;
    
    return nBytesToCopy;
}

size_t cbuf_get(cbuf_t* _Nonnull _Restrict self, char* _Nonnull _Restrict pByte)
{
    return _cbuf_get(self, pByte);
}

size_t cbuf_gets(cbuf_t* _Nonnull _Restrict self, void* _Nonnull _Restrict pBytes, size_t count)
{
    const size_t avail = cbuf_readable(self);
    
    if (count == 0 || avail == 0) {
        return 0;
    }
    
    const size_t nBytesToCopy = __min(avail, count);
    for (size_t i = 0; i < nBytesToCopy; i++) {
        ((char*)pBytes)[i] = self->data[__cbuf_mask_index(self, self->readIdx + i)];
    }
    self->readIdx += nBytesToCopy;
    
    return nBytesToCopy;
}
