// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _GD_CMDBUF_H
#define _GD_CMDBUF_H 1

#include <gd/types.h>

// Commands are recorded in command buffers. Command buffers come from a pool and go
// through this life cycle:
// - gdAcquireCommandBuffer() takes a free command buffer out of the pool
// - the application records commands. See gd/cmds.h
// - gdSubmitCommandBuffer() hands the command buffer to the driver
// - the driver executes the commands and returns the command buffer to its pool
//
// Commands may refer to images and sprites. The driver keeps an image alive until all
// submitted commands that refer to it have been executed. So it is fine to destroy an
// image right after the command buffer was submitted.
//
// Limits:
// - a pool has at most 64 command buffers
// - a command buffer has a size of at most 8KB
// - the commands in a command buffer may refer to at most 64 different images

// Creates a pool of up to 'capacity' command buffers. 'byteSize' is the size of every
// command buffer. A command buffer is allocated when it is needed for the first time,
// unless 'flags' contains GD_POOL_PREALLOCATE: all command buffers are allocated right
// away in this case. An application that should not be interrupted by memory
// allocations later on should use it.
// Returns NULL with errno set on failure.
extern gd_cmdpool_t _Nullable gdCreateCommandBufferPool(gd_device_t _Nonnull device, size_t capacity, size_t byteSize, int flags);

// Destroys the pool and all its command buffers. This includes command buffers that
// are still acquired: the application must not use them anymore. Commands that were
// submitted but haven't been executed yet are discarded. Call gdWaitQueue() first if
// they should be executed.
extern void gdDestroyCommandBufferPool(gd_cmdpool_t _Nullable pool);


// Acquires a command buffer. Waits until one is available if all command buffers of
// the pool are in use. Fails with EAGAIN instead if 'flags' contains GD_NONBLOCK.
// May fail with ENOMEM if the pool was created without GD_POOL_PREALLOCATE.
// Returns NULL with errno set on failure.
extern gd_cmdbuf_t _Nullable gdAcquireCommandBuffer(gd_cmdpool_t _Nonnull pool, int flags);

// Returns an acquired command buffer to its pool without executing it. The application
// must not use the command buffer anymore after this call.
extern void gdReleaseCommandBuffer(gd_cmdbuf_t _Nullable cmdbuf);

// Submits the command buffer to the queue 'queue_id'. The command buffer belongs to the
// driver if this call succeeds and the application must not use it anymore. It still
// belongs to the application if the call fails: record the commands again or release it.
// Fails with ENOSPC if a command did not fit into the buffer since the last
// gdCmdBegin().
// Returns 0 on success and -1 with errno set on failure.
extern int gdSubmitCommandBuffer(gd_cmdbuf_t _Nonnull cmdbuf, int queue_id);

// Waits until everything that the application has submitted to the queue before this call
// has been executed. Waiting for the GD_VBL_QUEUE right after submitting a command buffer
// waits for the start of the next frame.
// Returns 0 on success and -1 with errno set on failure.
extern int gdWaitQueue(gd_device_t _Nonnull device, int queue_id);

// Removes all command buffers of the application that haven't been executed yet from the
// queue. They return to their pools. Execution may stop in the middle of a command
// buffer. So the application doesn't know which commands were executed: it should set all
// sprites, colors and pixels that it cares about again.
// Returns 0 on success and -1 with errno set on failure.
extern int gdDrainQueue(gd_device_t _Nonnull device, int queue_id);

#endif /* _GD_CMDBUF_H */
