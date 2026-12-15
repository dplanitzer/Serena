//
//  gd/cmdbuf.h
//  libgd
//
//  Created by Dietmar Planitzer on 8/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef _GD_CMDBUF_H
#define _GD_CMDBUF_H 1

#include <gd/types.h>

extern gd_cmdbuf_t _Nullable gdCreateCommandBuffer(gd_device_t _Nonnull device, size_t byteSize);
extern void gdDestroyCommandBuffer(gd_cmdbuf_t _Nullable cmdbuf);

// Submits the command buffer to the queue 'queue_id'. Fails with ENOSPC if a
// command did not fit into the buffer since the last gdCmdBegin().
// Returns 0 on success and -1 with errno set on failure.
extern int gdSubmitCommandBuffer(gd_cmdbuf_t _Nonnull cmdbuf, int queue_id);

#endif /* _GD_CMDBUF_H */
