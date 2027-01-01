// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _KPI_GD_TYPES_H
#define _KPI_GD_TYPES_H 1

#include <_cmndef.h>
#include <stdint.h>
#include <kpi/types.h>

// Image pixel formats
#define GD_COLOR_INDEX1 1  // planar indexed with 1 bit per pixel
#define GD_COLOR_INDEX2 2  // planar indexed with 2 bits per pixel
#define GD_COLOR_INDEX3 3  // planar indexed with 3 bits per pixel
#define GD_COLOR_INDEX4 4  // planar indexed with 4 bits per pixel
#define GD_COLOR_INDEX5 5  // planar indexed with 5 bits per pixel
#define GD_COLOR_INDEX6 6  // planar indexed with 6 bits per pixel
#define GD_COLOR_INDEX7 7  // planar indexed with 7 bits per pixel
#define GD_COLOR_INDEX8 8  // planar indexed with 8 bits per pixel

#ifdef MACHINE_AMIGA
#define GD_RGB_HAM_6    10  // planar RGB Hold-And-Modify mode with 6 planes
#define GD_RGB_EHB_6    11  // planar RGB Extra-Half-Bright mode with 6 planes
#define GD_RGB_SPRITE_2 12  // interleaved planar indexed RGB with 2 planes
#define GD_RGB_HAM_8    13  // planar RGB Hold-And-Modify mode with 8 planes. AGA only. The modify bits are in the planes 0 and 1
#endif
typedef int gd_pixfmt_t;


// Pre-defined image names. The ids 3 and 4 are reserved.
// The names stay the same when the buffers are swapped: GD_FRONT_BUFFER is always the image
// that is on the screen, and GD_BACK_BUFFER is always the other one.
#define GD_FRONT_BUFFER 1
#define GD_BACK_BUFFER  2       // exists only if the display mode was set with GD_CAP_DOUBLE_BUFFERED


// Geometry and pixel encoding of a pixel buffer
typedef struct gd_image_info {
    int         width;
    int         height;
    gd_pixfmt_t pixelFormat;
} gd_image_info_t;


// Specifies what you want to do with the pixels when you call gdcMapImage()
#define GD_MAP_RDONLY  0
#define GD_MAP_RW      1


// Provides access to the pixels of a pixel buffer
typedef struct gd_image_data {
    void* _Nonnull  plane[8];
    size_t          planeCount;
    size_t          bytesPerRow;    // distance in bytes from one row of a plane to the next one
} gd_image_data_t;


//
// Colors
//

// 32bit opaque RGB color
typedef unsigned int gd_rgb32_t;


// Returns a packed 32bit RGB color value
#define GD_RGB32_MAKE(__r, __g, __b) \
    ((((__r) & 0xff) << 16) | (((__g) & 0xff) << 8) | ((__b) & 0xff))

// Returns the red component of a RGB32
#define GD_RGB32_RED(__clr) \
    (((__clr) >> 16) & 0xff)

// Returns the green component of a RGB32
#define GD_RGB32_GREEN(__clr) \
    (((__clr) >> 8) & 0xff)

// Returns the blue component of a RGB32
#define GD_RGB32_BLUE(__clr) \
    ((__clr) & 0xff)


#define GD_RGB32_BLACK  0xff000000
#define GD_RGB32_WHITE  0xffffffff


// Describes what kind of sprites the display supports. 'xShift' and 'yShift' tell how big a
// sprite pixel is. They depend on the current display mode and are the same for all sprites.
typedef struct gd_sprite_constraints {
    int minWidth, maxWidth;
    int minHeight, maxHeight;
    int maxPriority;
    int xShift;         // Convert display coordinates to sprite coordinates by shifting display pixels by 'xShift'/'yShift' to get sprite coordinates
    int yShift;
} gd_sprite_constraints_t;


// gdcGetSpriteCollisions() result: which objects have touched each other. The hardware only
// knows pairs of sprites: 0 and 1, 2 and 3, 4 and 5, 6 and 7. The planes 1, 3, 5 and 7 are one
// object, and the planes 2, 4, 6 and 8 are another one.
// Amiga: same as CLXDAT
#define GD_COLLISION_ODD_EVEN_PLANES        0x0001
#define GD_COLLISION_ODD_PLANES_SPRITE_01   0x0002
#define GD_COLLISION_ODD_PLANES_SPRITE_23   0x0004
#define GD_COLLISION_ODD_PLANES_SPRITE_45   0x0008
#define GD_COLLISION_ODD_PLANES_SPRITE_67   0x0010
#define GD_COLLISION_EVEN_PLANES_SPRITE_01  0x0020
#define GD_COLLISION_EVEN_PLANES_SPRITE_23  0x0040
#define GD_COLLISION_EVEN_PLANES_SPRITE_45  0x0080
#define GD_COLLISION_EVEN_PLANES_SPRITE_67  0x0100
#define GD_COLLISION_SPRITE_01_23           0x0200
#define GD_COLLISION_SPRITE_01_45           0x0400
#define GD_COLLISION_SPRITE_01_67           0x0800
#define GD_COLLISION_SPRITE_23_45           0x1000
#define GD_COLLISION_SPRITE_23_67           0x2000
#define GD_COLLISION_SPRITE_45_67           0x4000

// Controls what counts as a collision. All pixels of a sprite count that aren't transparent.
// A pixel of the planes counts if all planes of its object that we look at match.
typedef struct gd_collision_mode {
    uint8_t spriteMask;     // bit N -> sprite N counts. Sprites with an even number always count
    uint8_t planeMask;      // bit N -> look at plane N + 1. 0 -> no collisions with planes
    uint8_t planeValues;    // bit N -> value that the pixel must have in plane N + 1
} gd_collision_mode_t;


// The maximum size of a single GD_OP_BLIT command
typedef struct gd_blit_constraints {
    int maxWidth;       // in words
    int maxHeight;      // in rows
} gd_blit_constraints_t;


// gdDisplayMode() apply options
#define GD_APPLY    0
#define GD_CHECK    1

typedef struct gd_display_mode {
	int	        width;
	int	        height;
	int	        refreshRate;
	gd_pixfmt_t pixelFormat;
} gd_display_mode_t;


#define GD_CAP_GENLOCK          1
#define GD_CAP_DOUBLE_BUFFERED  2
#define GD_CAP_SPRITES          4
#define GD_CAP_CURSOR           8

// Only 'capabilities' is supported at this time, and everything except for GD_CAP_GENLOCK.
// The other fields must be 0.
typedef struct gd_display_params {
	gd_pixfmt_t overlayPixelFormat;
	int	        panWidth;
	int	        panHeight;
	int         overscanWidth;
	int         overscanHeight;
	int         capabilities;   // [requires genlock, requires double buffering, requires sprites, requires mouse cursor]
} gd_display_params_t;


// gdGetDisplayInfo() flavors
#define GD_DISPLAY_MODE     1
#define GD_DISPLAY_PARAMS   2

typedef void* gd_display_info_ref;


// gdGetClutInfo()
typedef struct gd_clut_info {
    size_t  entryCount;
    size_t  redBits;
    size_t  greenBits;
    size_t  blueBits;
} gd_clut_info_t;



//
// Command Buffers
//

// Every command starts with this header. 'size' is the size of the whole command
// in bytes, including the header. It must be a multiple of 4. A command queue uses
// it to skip commands that it does not support.
typedef struct gd_op {
    uint16_t    opcode;
    uint16_t    size;
} gd_op_t;


// Common command set
#define GD_OP_NOP           0       // gd_op_t
#define GD_OP_END           1       // gd_op_t

// Graphics queue command set
#define GD_OP_BLIT          200     // gd_op_blit_t
#define GD_OP_LINE          201     // gd_op_line_t

// VBL queue command set
#define GD_OP_SPRITE_MOVE   300     // gd_op_sprite_move_t
#define GD_OP_SPRITE_SHOW   301     // gd_op_sprite_show_t
#define GD_OP_SPRITE_IMAGE  302     // gd_op_sprite_image_t
#define GD_OP_CLUT_RGB8     303     // gd_op_clut_rgb8_t
#define GD_OP_COLLISION     304     // gd_op_collision_t
#define GD_OP_SWAP_BUFFERS  305     // gd_op_t


// Graphics queue command set

// Amiga: executes one blit per plane. The values go straight to the registers of the
// blitter. All offsets and modulos are even. The command is skipped if an image doesn't
// exist, if the blit is too big or if it leaves one of the images. Exception: a blit may
// include the word right before the first word of a plane and the word right after its last
// word.
// The channels C and D use the destination image and the channels A and B the source
// image. Channel A supplies 0xffff if it is turned off.
typedef struct gd_op_blit {
    gd_op_t     op;
    int         dstImageId;
    int         srcImageId;     // 0 -> none
    int32_t     dstOffset;      // byte offset of the first word that is processed, relative to the start of a plane
    int32_t     srcOffset;
    uint16_t    bltcon0;        // shift and channels. The minterm is ignored
    uint16_t    bltcon1;        // shift and direction. Everything else is ignored
    uint16_t    bltafwm;
    uint16_t    bltalwm;
    int16_t     dstModulo;
    int16_t     srcModulo;
    uint16_t    height;         // in rows. See GDC_GET_BLIT_CONSTRAINTS for the limits. 0 is not valid
    uint16_t    width;          // in words
    uint8_t     planeMask;      // planes to process. Planes that don't exist are ignored
    uint8_t     color;          // bit N selects the minterm for plane N
    uint8_t     minterm[2];
} gd_op_blit_t;

// Amiga: draws one line per plane with the line mode of the blitter. The values go straight
// to the registers of the blitter. With dMax and dMin = length of the longer and shorter
// axis of the line in pixels, minus 1:
//   bltaptl = 2*dMin - dMax, rounded down to an even number. This is the value for a line
//             that starts at its first pixel. A line that starts later has the value that the
//             accumulator has at this point. Must be >= bltamod and < bltbmod
//   bltamod = 2*(dMin - dMax)
//   bltbmod = 2*dMin
//   bltcmod = bltdmod = bytes per row
// The command is skipped if the image doesn't exist, if one of the values isn't valid or if
// the line leaves the image.
typedef struct gd_op_line {
    gd_op_t     op;
    int         dstImageId;
    uint16_t    pattern;        // $ffff -> all pixels
    int16_t     bltaptl;
    int32_t     dstOffset;      // byte offset of the word with the first pixel, relative to the start of a plane
    int32_t     reserved;
    uint16_t    bltcon0;        // number of the first pixel in its word << 12. The rest is ignored
    uint16_t    bltcon1;        // first pixel of the pattern, sign of 'bltaptl' and octant. Everything else is ignored
    int16_t     bltcmod;
    int16_t     bltbmod;
    int16_t     bltamod;
    int16_t     bltdmod;
    uint16_t    height;         // number of pixels. At most the maximum height of a blit
    uint16_t    width;          // always 2
    uint8_t     planeMask;      // these 3 are the same as in gd_op_blit_t
    uint8_t     color;
    uint8_t     minterm[2];     // A = the pixel is part of the line, B = pattern, C = destination
} gd_op_line_t;


// VBL queue command set
typedef struct gd_op_sprite_image {
    gd_op_t op;
    int     spriteId;
    int     imageId;    // 0 -> the sprite shows nothing
} gd_op_sprite_image_t;

typedef struct gd_op_sprite_move {
    gd_op_t op;
    int     spriteId;
    int16_t x;
    int16_t y;
} gd_op_sprite_move_t;

typedef struct gd_op_sprite_show {
    gd_op_t op;
    int     spriteId;
    int     visible;    // 'visible' != 0 -> show; otherwise hide
} gd_op_sprite_show_t;

// Amiga: a 24 bit color in the format of the color registers. OCS and ECS only have the
// upper 4 bits of a component and ignore 'lo'.
typedef struct gd_clut_rgb8 {
    uint16_t    hi;         // 0x0RGB: upper 4 bits of every component
    uint16_t    lo;         // 0x0RGB: lower 4 bits of every component
} gd_clut_rgb8_t;

// Sets the CLUT entries 'index' to 'index' + 'count' - 1. The command is skipped if not
// all of them exist.
typedef struct gd_op_clut_rgb8 {
    gd_op_t         op;
    uint16_t        index;
    uint16_t        count;
    gd_clut_rgb8_t  color[1];   // 'count' entries
} gd_op_clut_rgb8_t;

// Sets the collision mode. The command is skipped if the process doesn't own a sprite.
typedef struct gd_op_collision {
    gd_op_t             op;
    gd_collision_mode_t mode;
    uint8_t             reserved;
} gd_op_collision_t;

// GD_OP_SWAP_BUFFERS: the front and the back buffer trade places. A command buffer with this
// command isn't executed before all command buffers that were submitted to the graphics queue
// earlier are done. There is one swap per vertical blank: a second one waits for the next
// vertical blank, together with everything behind it. Has no effect without a back buffer.


// gdCreateCommandBufferPool() flags
#define GD_POOL_PREALLOCATE 1   // allocate all command buffers when the pool is created

// gdAcquireCommandBuffer() flags
#define GD_NONBLOCK         1   // fail with EAGAIN if no command buffer is available

typedef struct gd_cmdbuf_desc {
    void* _Nonnull  addr;
    size_t          size;
    int             index;  // index of the command buffer in its pool
} gd_cmdbuf_desc_t;


// gdSubmitCommandBuffer() command queues. Every queue accepts every command buffer
// and skips the commands that it does not support.
#define GD_GRAPHICS_QUEUE   0       // 2d drawing commands
#define GD_VBL_QUEUE        1       // commands that take effect at the start of a frame: sprites and colors

#endif /* _KPI_GD_TYPES_H */
