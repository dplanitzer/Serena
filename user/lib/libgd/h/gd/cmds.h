// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _GD_CMDS_H
#define _GD_CMDS_H 1

#include <stdbool.h>
#include <stdint.h>
#include <gd/types.h>

// Commands are recorded between gdCmdBegin() and gdCmdEnd(). A command that
// does not fit into the command buffer is not recorded. It sets errno to ENOSPC
// and marks the buffer as overflowed. gdSubmitCommandBuffer() refuses to submit
// an overflowed buffer. gdCmdBegin() clears the overflow state. Space for the
// end command is always reserved.
//
// Every command may be recorded in every command buffer. A queue skips the commands
// that it does not support.

//
// Universal Commands
//

extern void gdCmdBegin(gd_cmdbuf_t _Nonnull cmdbuf);
extern void gdCmdEnd(gd_cmdbuf_t _Nonnull cmdbuf);


//
// VBL Queue Commands
//

extern void gdCmdBindSpriteImage(gd_cmdbuf_t _Nonnull cmdbuf, gd_sprite_t _Nonnull spr, gd_image_t _Nonnull img);
extern void gdCmdMoveSprite(gd_cmdbuf_t _Nonnull cmdbuf, gd_sprite_t _Nonnull spr, int16_t x, int16_t y);
extern void gdCmdShowSprite(gd_cmdbuf_t _Nonnull cmdbuf, gd_sprite_t _Nonnull spr, bool isVisible);

#endif /* _GD_CMDS_H */
