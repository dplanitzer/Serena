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
// Graphics Queue Commands
//

// The commands are executed one after the other, as soon as possible. They do not wait
// for the display. Call gdWaitQueue() before you access the pixels of an image with the
// CPU that a submitted command reads or changes.
// Rectangles are clipped to the images. A single call may record more than one command.
// E.g. on OCS if the rectangle is more than about 1000 pixels wide or high.
// Amiga: executed by the blitter. Images with the format GD_RGB_SPRITE_2 are not
// supported, the commands have no effect.

// Fills the rectangle with the color index 'color'.
extern void gdCmdFillRect(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull dst, int x, int y, int width, int height, int color);

// Sets all pixels to the color index 0. This includes the unused bits at the end of a row
// if the width of the image isn't a multiple of 16.
extern void gdCmdClearPixels(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull dst);


// Minterms of gdCmdCopyRect() and of the line commands: how the bits of the source S and the destination D are
// combined.
// Amiga: this is the minterm of the blitter with A = 1 inside of the rectangle and 0
// outside, B = S and C = D. All minterms must preserve the destination if A is 0. So the
// lower 4 bits are always $A.
#define GD_MINTERM_COPY         0xca    // S
#define GD_MINTERM_COPY_NOT     0x3a    // ~S
#define GD_MINTERM_AND          0x8a    // S & D
#define GD_MINTERM_AND_NOT      0x2a    // ~S & D
#define GD_MINTERM_OR           0xea    // S | D
#define GD_MINTERM_XOR          0x6a    // S ^ D

// Copies the rectangle 'width' x 'height' at 'sx', 'sy' in 'src' to 'dx', 'dy' in 'dst'.
// The source and destination may overlap. Planes that only one of the images has are
// ignored.
extern void gdCmdCopyRect(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull dst, int dx, int dy, gd_image_t _Nonnull src, int sx, int sy, int width, int height, int minterm);


// Draw a horizontal line with 'length' pixels from 'x', 'y' to the right, or a vertical line
// from 'x', 'y' down. Additional line width is added below or to the right.
extern void gdCmdDrawHLine(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull dst, int x, int y, int length, const gd_hvline_attrs_t* _Nonnull attrs);
extern void gdCmdDrawVLine(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull dst, int x, int y, int length, const gd_hvline_attrs_t* _Nonnull attrs);

// Draws the outline of a rectangle. The outline is inside of the rectangle. Every pixel is
// drawn once. So drawing the same outline twice with GD_MINTERM_XOR removes it again.
extern void gdCmdDrawRect(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull dst, int x, int y, int width, int height, const gd_hvline_attrs_t* _Nonnull attrs);

// Draws a line from 'x0', 'y0' to 'x1', 'y1'. Both end points are part of the line. The pixels
// do not depend on the direction, nor on whether a part of the line is outside of the image.
// Nothing is drawn if the line is more than 16384 pixels wide or high.
extern void gdCmdDrawLine(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull dst, int x0, int y0, int x1, int y1, const gd_line_attrs_t* _Nonnull attrs);


//
// VBL Queue Commands
//

// The changes of a command buffer appear together at the start of a frame.
// Limit: about 60 commands are executed per frame. The remaining commands are executed
// on the next frame. Setting 4 colors counts as one command. All sprites and all colors
// together are less than 40.

// The front and the back buffer trade places. The content is not copied: the back buffer
// contains the picture before the last one after that. Has no effect without double buffering.
// The command buffer waits until everything that was submitted to the graphics queue before it
// is done. So only complete pictures appear on the screen. There is one swap per vertical
// blank. A second one waits for the next vertical blank, together with everything behind it.
// The swap is done when gdWaitQueue() returns or when the command buffer is available again.
// Don't submit commands that draw the next picture before that, because they would still draw
// to the old back buffer.
// Record this command first if the command buffer changes more than about 200 colors. All
// changes appear in the same frame in this case.
extern void gdCmdSwapBuffers(gd_cmdbuf_t _Nonnull cmdbuf);

// Shows the image 'img' in the sprite. NULL removes the current image. The sprite keeps
// the image alive, even if the image is destroyed. An image can only be bound to a single
// sprite at a time.
// Amiga: the image must have the format GD_RGB_SPRITE_2.
extern void gdCmdBindSpriteImage(gd_cmdbuf_t _Nonnull cmdbuf, gd_sprite_t _Nonnull spr, gd_image_t _Nullable img);
extern void gdCmdMoveSprite(gd_cmdbuf_t _Nonnull cmdbuf, gd_sprite_t _Nonnull spr, int16_t x, int16_t y);
extern void gdCmdShowSprite(gd_cmdbuf_t _Nonnull cmdbuf, gd_sprite_t _Nonnull spr, bool isVisible);

// Sets what counts as a collision, starting with the next frame. This applies to the whole
// display. The command has no effect if you don't own a sprite. See gdGetSpriteCollisions().
// Amiga: the odd and the even planes are checked separately. So a color that uses both kinds
// of planes leads to two collisions, and each of them may also be caused by other colors.
// Example: planeMask = 1, planeValues = 1 reports all colors with an odd number.
extern void gdCmdSetCollisionMode(gd_cmdbuf_t _Nonnull cmdbuf, const gd_collision_mode_t* _Nonnull mode);

// Replaces 'count' colors of the CLUT, starting with the entry 'idx'. The command has no
// effect if one of the entries doesn't exist. See gdGetClutInfo().
// Amiga: the color registers of OCS and ECS store 4 bits per color component. The lower 4
// bits are dropped. AGA stores all 8 bits.
extern void gdCmdClut(gd_cmdbuf_t _Nonnull cmdbuf, size_t idx, size_t count, const gd_rgb32_t* _Nonnull entries);

#endif /* _GD_CMDS_H */
