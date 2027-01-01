// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _GD_CMDS_H
#define _GD_CMDS_H 1

#include <stdbool.h>
#include <stddef.h>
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

// The changes of a command buffer appear together at the start of a frame.
// Limit: about 60 commands are executed per frame. The remaining commands are executed
// on the next frame. Setting 4 colors counts as one command. All sprites and all colors
// together are less than 40.

// Shows the image 'img' in the sprite. NULL removes the current image. The sprite keeps
// the image alive, even if the image is destroyed. An image can only be bound to a single
// sprite at a time.
// Amiga: the image must have the format GD_RGB_SPRITE_2 and a width of 16 pixels.
extern void gdCmdBindSpriteImage(gd_cmdbuf_t _Nonnull cmdbuf, gd_sprite_t _Nonnull spr, gd_image_t _Nullable img);
extern void gdCmdMoveSprite(gd_cmdbuf_t _Nonnull cmdbuf, gd_sprite_t _Nonnull spr, int16_t x, int16_t y);
extern void gdCmdShowSprite(gd_cmdbuf_t _Nonnull cmdbuf, gd_sprite_t _Nonnull spr, bool isVisible);

// Replaces 'count' colors of the CLUT, starting with the entry 'idx'. The command has no
// effect if one of the entries doesn't exist. See gdGetClutInfo().
// Amiga: the color registers store 4 bits per color component. The lower 4 bits are
// dropped.
extern void gdCmdClut(gd_cmdbuf_t _Nonnull cmdbuf, size_t idx, size_t count, const gd_rgb32_t* _Nonnull entries);

#endif /* _GD_CMDS_H */
