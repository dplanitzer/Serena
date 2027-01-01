// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _GDC_PRIV_H
#define _GDC_PRIV_H

#include "gdc.h"
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <ext/queue.h>
#include <kern/errno.h>
#include <hal/hw/m68k-amiga/chipset.h>
#include <sched/mtx.h>
#include <sched/vcpu.h>
#include <sched/waitqueue.h>
#include "video_conf.h"

// Image
// Number of slots in the image table. Must be a power of 2. This is also the maximum
// number of different images that a single command buffer can refer to
#define IMAGE_TABLE_SIZE    64

// Returns the number of the image table slot that belongs to the image id. This is
// always a valid slot number, even if the id is not valid
#define _gdcGetImageSlot(__id) \
((__id) & (IMAGE_TABLE_SIZE - 1))

#define GD_IMAGE_MAPPED 2   // Image is mapped

// A blit may have to read and write back one word more than it changes. This word may be
// right before the first or right after the last word of a plane. Must be a multiple of 4
#define IMAGE_GUARD_SIZE    4

// Every plane starts at a multiple of this. Required by the 64 bit fetches of AGA
#define PLANE_ALIGNMENT     8

typedef struct image {
    int                 id;
    pid_t               ownerPid;
    pid_t               mapperPid;  // Process that has the image mapped. Only valid if GD_IMAGE_MAPPED is set
    int                 refCount;
    uint8_t* _Nullable  mem;        // The memory of all planes, with room for at least IMAGE_GUARD_SIZE more bytes at both ends
    uint8_t* _Nullable  plane[8];   // Pointers into 'mem'. Aligned to PLANE_ALIGNMENT
    int                 width;
    int                 height;
    size_t              bytesPerRow;
    gd_pixfmt_t         pixelFormat;
    int8_t              planeCount;
    uint8_t             flags;
} image_t;

// Whoever needs an image after the gdc lock has been dropped has to retain it:
// - image table: on behalf of the application, until the image is destroyed
// - command buffer: from submit until it has been executed
// - sprite: while the image is bound to it. Retained by _gdcRetire()
// - Copper program: the front and back buffer, until the program is retired
// The reference count is protected by the gdc lock. Thus interrupt handlers can not
// retain or release images.
#define _gdcRetainImage(__self) \
(((image_t*)(__self))->refCount++)

extern void _gdcReleaseImage(image_t* _Nullable self);

extern void _gdcPublishImage(image_t* _Nonnull self, int id);
extern void _gdcConcealImage(image_t* _Nonnull self);
extern image_t* _Nullable _gdcGetImageById(pid_t pid, int id);


#define _gdcGetImageId(__self) \
(((image_t*)(__self))->id)

// Returns the pixel width of the surface.
#define _gdcGetImageWidth(__self) \
((__self)->width)

// Returns the pixel height of the surface.
#define _gdcGetImageHeight(__self) \
((__self)->height)

// Returns the number of planes in the surface.
#define _gdcGetImagePlaneCount(__self) \
((__self)->planeCount)

// Returns the bytes-per-row value
#define _gdcGetImageBytesPerRow(__self) \
((__self)->bytesPerRow)

// Returns the pixel format
#define _gdcGetImagePixelFormat(__self) \
((__self)->pixelFormat)

// Returns the n-th plane of the surface.
#define _gdcGetImagePlane(__self, __idx) \
((__self)->plane[__idx])

// A GD_RGB_SPRITE_2 image has a single plane in memory with this layout:
//
//  sprxpos, 0...   sprxctl, 0...
//  row 0 of plane 0    row 0 of plane 1
//  ...
//  0...            0...
//
// Every one of these entries is as wide as the sprite fetch: 1 word on OCS/ECS and 4 words
// on AGA. This is also the 'bytesPerRow' of the image. So all images on AGA have room for
// 64 pixels, no matter how wide they are. The pixels to the right of the image are 0.
#define _gdcGetMaxSpriteWidth() \
((g_is_aga) ? MAX_AGA_SPRITE_WIDTH : MAX_SPRITE_WIDTH)

// Sets the control words of a sprite image
#define _gdcSetSpriteControl(__self, __pos, __ctl) \
do { \
    uint8_t* __p = (__self)->plane[0]; \
    *(volatile uint16_t*)__p = (__pos); \
    *(volatile uint16_t*)(__p + (__self)->bytesPerRow) = (__ctl); \
} while (0)

// Returns a mask with one bit per plane
#define _gdcGetPlaneMask(__self) \
((uint8_t)((1 << (__self)->planeCount) - 1))

// Returns the plane pointers and the layout of the surface
extern void _gdcGetImageData(const image_t* _Nonnull self, gd_image_data_t* _Nonnull pOutData);

// Returns true if the surface is currently mapped
#define _gdcIsImageMapped(__self) \
(((__self)->flags & GD_IMAGE_MAPPED) == GD_IMAGE_MAPPED)


// Sprite channel. The vertical blank interrupt handler owns 'image', 'x', 'y' and
// 'isVisible'. The gdc lock protects 'ownerPid' and 'retainedImage'.
typedef struct sprite_channel {
    image_t* _Nullable volatile image;      // Image holding the sprite image data and control words
    image_t* _Nullable  retainedImage;      // The image that we hold a reference to. _gdcRetire() makes it the same as 'image'
    pid_t               ownerPid;
    int16_t             x;
    int16_t             y;
    bool                isVisible;
    char                id;
} sprite_channel_t;

extern uint32_t _calc_sprite_ctl(const sprite_channel_t* _Nonnull self);

// Returns by how much a display x coordinate has to be shifted to get a sprite x coordinate.
// All sprites have the same resolution: AGA sprites have the resolution of the display and
// OCS/ECS sprites always have 320 pixels per line.
extern int _gdcGetSpriteXShift(void);

// Returns the address that the hardware sprite pointer should be set to
extern uint32_t _gdcGetSpritePointer(const sprite_channel_t* _Nonnull self);


// Cursor
extern errno_t _gdcInitCursor(void);

// Recalculates the position of the mouse cursor. Has to be called after the display mode
// has changed, because the size of the cursor pixels depends on it.
extern void _gdcRefreshCursor(void);


// Copper program instruction
typedef uint32_t  copper_instr_t;

#define COP_MOVE(reg, val)              (((reg) << 16) | (val))
#define COP_WAIT_MASKED(vp, hp, ve, he) ((((vp & 0x00ff) << 24) | (((hp & 0x007f) << 17) | 0x10000)) | (((ve & 0x007f) << 8) | (((he & 0x007f) << 1) | 0x8000)))
#define COP_WAIT(vp, hp)                COP_WAIT_MASKED(vp, hp, 0x7f, 0x7f)
#define COP_END()                       0xfffffffe


// Copper program state
#define COP_STATE_IDLE      0
#define COP_STATE_READY     1
#define COP_STATE_RUNNING   2
#define COP_STATE_RETIRED   3


// Same for the odd and the even field program
typedef struct copper_locs {
    int16_t     bplcon0;
    int16_t     bplptr;
    int16_t     sprptr;
} copper_locs_t;


// A Copper program consists of at least an odd field sub-program and optionally
// an additional even field sub-program. We assume that both field programs have
// the same number of instructions and are pretty much identical except for the
// differences that are required to make the fields work correctly.
// A Copper program holds references to the front and back buffer while it is alive. The
// vertical blank interrupt handler swaps them by editing the running program. _gdcRetire()
// updates g_cur_front_buffer, g_cur_back_buffer and the ids of the images after that.
struct copper_prog {
    struct copper_prog* _Nullable   next;
    
    copper_instr_t* _Nonnull        prog;
    copper_instr_t* _Nonnull        odd_entry;  // odd field entry point has to exist
    copper_instr_t* _Nullable       even_entry; // event field entry point only exists for interlaced programs

    volatile int8_t                 state;
    volatile int8_t                 shown;      // index of the buffer that is on the screen
    int8_t                          reserved[2];

    copper_locs_t                   loc;        // locations of instructions that may be edited

    const video_conf_t* _Nonnull    video_config;
    image_t* _Nullable              buffer[2];  // the second one only exists with double buffering
};
typedef struct copper_prog* copper_prog_t;


// Creates a Copper program for the given video configuration and framebuffers. There will
// always be at least an odd field program. The even field program will only exist for
// an interlaced screen. The sprites and the light pen bit are not set up.
// See copper_prog_sync().
extern errno_t copper_prog_create(const video_conf_t* _Nonnull vc, image_t* _Nonnull pFrontBuffer, image_t* _Nullable pBackBuffer, copper_prog_t _Nullable * _Nonnull pOutProg);

// Frees the given Copper program.
extern void copper_prog_destroy(copper_prog_t _Nullable prog);


// These functions edit a Copper program. It may be running.
// @IRQ Context Safe
extern void copper_prog_set_lp_enabled(copper_prog_t _Nonnull self, bool isEnabled);
extern void copper_prog_set_sprptr(copper_prog_t _Nonnull self, int spridx, uint32_t ptr);

// Shows the other buffer, starting with the field that is about to begin. Returns false if
// there is no other buffer. The program must be running. Only for the vertical blank
// interrupt handler.
extern bool copper_prog_swap_buffers(copper_prog_t _Nonnull self);

// Copies the current sprite pointers and the light pen state to the program.
// @IRQ Context Safe
extern void copper_prog_sync(copper_prog_t _Nonnull self);


// Replaces the running Copper program with 'prog' at the beginning of the next video
// frame. Waits until 'prog' has started running.
extern void copper_switch_prog(copper_prog_t _Nonnull prog);

// Called by the vertical blank interrupt handler
extern bool copper_run_field(void);

extern void _gdcFreeRetiredCopperProgs(void);

// The currently running Copper program. NULL until the first program has started
// running, which is the case once the initial display mode has been set.
extern copper_prog_t _Nullable  g_copper_running_prog;


// Command buffer state
#define CMDBUF_STATE_FREE       0   // in the free list of its pool
#define CMDBUF_STATE_ACQUIRED   1   // owned by the application
#define CMDBUF_STATE_SUBMITTED  2   // owned by the driver

typedef struct cmdbuf {
    struct cmdbuf* _Nullable    next;
    struct cmdpool* _Nonnull    pool;
    int                         index;      // index in the pool
    int8_t                      state;
    int8_t                      imageCount; // number of images in 'images'
    int8_t                      queueId;    // the queue that it was submitted to
    bool                        hasSwap;    // contains a GD_OP_SWAP_BUFFERS. Only valid for the VBL queue
    unsigned int                seqNo;      // submission sequence number
    char* _Nonnull              op;
    char* _Nonnull              opEnd;
    const char* _Nonnull        ip;         // next command to execute

    // The images that the commands refer to. They are retained from the time the
    // command buffer is submitted until it is retired. An image is stored at the index
    // of its image table slot. So an image id in a command leads directly to the image.
    // This is not stored in the command itself because the application is able to write
    // to the commands at any time.
    image_t* _Nullable          images[IMAGE_TABLE_SIZE];
} cmdbuf_t;


typedef struct cmdpool {
    deque_node_t            chain;
    int                     id;
    pid_t                   ownerPid;
    size_t                  byteSize;   // size of a command buffer
    size_t                  capacity;   // maximum number of command buffers
    size_t                  count;      // number of allocated command buffers
    cmdbuf_t* _Nullable     free;
    cmdbuf_t* _Nullable     cmdbuf[1];  // 'capacity' entries
} cmdpool_t;


// Returns the size of the command at 'ip' or 0 if it is not valid. Note that there is
// always room for a command header at 'ip' as long as 'ip' < 'opEnd' because the size
// of the buffer and the sizes of all commands are multiples of the header size.
// @IRQ Context Safe
extern size_t _gdcGetCmdSize(const cmdbuf_t* _Nonnull cmdbuf, const char* _Nonnull ip);

// Minimum size of a GD_OP_CLUT_RGB8 command with 'count' colors
#define _gdcGetClutCmdSize(__count) \
(offsetof(gd_op_clut_rgb8_t, color) + (__count) * sizeof(gd_clut_rgb8_t))

// Cleans up after the interrupt handlers: frees retired Copper programs, updates the names
// of the front and back buffer and the image references of the sprites, releases the images
// of all executed command buffers and returns the command buffers to their pools. Called by
// the gdc vcpu.
// @Entry Condition: gdc lock is held
extern void _gdcRetire(void);

// Waits until the images that are about to be freed have been freed. Does nothing if
// there are none. Drops the gdc lock while it is waiting.
extern errno_t _gdcWaitForPendingImages(void);


// Vertical blank queue
extern void _gdcStartVbl(void);

// Writes the colors 'idx' to 'idx' + 'count' - 1 of g_clut to the color registers. Only
// the vertical blank interrupt handler may do this once it is running.
extern void _gdcWriteColors(size_t idx, size_t count);

// Adds the command buffer to the end of the queue
extern void _gdcEnqueueVblCmds(cmdbuf_t* _Nonnull cmdbuf);

// Moves the command buffers of the process 'pid' that are still waiting in the queue to
// the list of executed command buffers. Limited to the command buffers of 'pool' if it
// isn't NULL.
extern void _gdcDrainVblQueue(pid_t pid, const cmdpool_t* _Nullable pool);

// Returns the list of executed command buffers and clears it
extern cmdbuf_t* _Nullable _gdcTakeExecutedVblCmds(void);

// Returns true if there is something that will release images soon
extern bool _gdcIsVblWorkPending(void);

// Turns the sprite off and resets its state on the next vertical blank. This is done
// before any command is executed.
extern void _gdcResetSprite(int spriteId);

// Returns the collisions since the last call and clears them. Returns 0 if the current
// collision mode wasn't set by the process 'pid'.
extern unsigned int _gdcTakeCollisions(pid_t pid);

// Stops looking for collisions if the current collision mode was set by the process 'pid'
extern void _gdcStopCollisions(pid_t pid);

// Changes the sprite of the mouse cursor on the next vertical blank. Replaces earlier
// changes of the same kind that haven't been executed yet.
#define CURSOR_CHANGED_IMAGE        1
#define CURSOR_CHANGED_POSITION     2
#define CURSOR_CHANGED_VISIBILITY   4
extern void _gdcChangeCursor(unsigned int changes, image_t* _Nullable img, int16_t x, int16_t y, bool isVisible);


// Graphics queue. Driven by the blitter interrupt
// Keep in sync with gdc_blit_asm.s
typedef struct gfx_queue {
    // Submitted command buffers in the order of their submission
    cmdbuf_t* _Nullable             first;
    cmdbuf_t* _Nullable             last;

    // Executed command buffers
    cmdbuf_t* _Nullable             executed;

    // The command buffer that is executing right now
    cmdbuf_t* _Nullable             cur;

    // The command that is executing right now. Only valid if 'planes' isn't 0
    const gd_op_blit_t* _Nullable   op;
    uint8_t* const* _Nullable       dstPlane;   // address of the next destination plane
    uint8_t* const* _Nullable       srcPlane;   // address of the next source plane. NULL if there is no source
    uint16_t                        bltcon0;    // the minterm isn't valid
    uint8_t                         planes;     // planes that are left. Bit 0 is the next plane
    uint8_t                         color;      // color bits of these planes

    // The interrupt handler waits for the end of a blit if it isn't bigger than this. In
    // words. 0 means that it never waits
    uint16_t                        smallBlit;

    // Not 0 if the blitter only has the BLTSIZE register. ECS and AGA have BLTSIZV and
    // BLTSIZH for bigger blits
    uint8_t                         isOcs;
} gfx_queue_t;

// The maximum size of a blit
extern gd_blit_constraints_t    g_blit_limits;

extern void _gdcInitBlitter(void);

// Stops the blitter for good. Only meant to be used by the fatal error path.
extern void _gdcStopBlitter(void);

// Adds the command buffer to the end of the queue
extern void _gdcEnqueueGfxCmds(cmdbuf_t* _Nonnull cmdbuf);

// Same as _gdcDrainVblQueue(), but one of the command buffers may still be executing.
// Its remaining commands are skipped. It moves to the list of executed command buffers
// once the blit that is running right now is done.
extern void _gdcDrainGfxQueue(pid_t pid, const cmdpool_t* _Nullable pool);

// Returns the list of executed command buffers and clears it
extern cmdbuf_t* _Nullable _gdcTakeExecutedGfxCmds(void);

// Returns true if all command buffers that were submitted to the graphics queue before the
// command buffer with the sequence number 'seqNo' are done.
// @IRQ Context Safe if the blitter interrupt isn't able to preempt the caller
extern bool _gdcIsDrawingDone(unsigned int seqNo);


// Sent to the gdc vcpu when there is work for _gdcRetire()
#define SIG_RETIRE  0
extern vcpu_t _Nonnull  g_gdc_vp;


#define MOUSE_SPRITE_PRI 0
#define CLUT_SIZE   256     // AGA. See g_clut_size

extern uint16_t* _Nonnull       g_null_sprite_data;
extern sprite_channel_t         g_sprite[SPRITE_COUNT];
extern bool                     g_light_pen_enabled;
extern bool                     g_is_aga;
extern gd_clut_rgb8_t           g_clut[CLUT_SIZE];
extern uint16_t                 g_clut_size;            // number of colors that exist
extern image_t*                 g_cur_front_buffer;
extern image_t* _Nullable       g_cur_back_buffer;      // only with double buffering
extern const video_conf_t*      g_cur_video_config;

// Makes sure that GD_FRONT_BUFFER is the image that is on the screen
// @Entry Condition: gdc lock is held
extern void _gdcUpdateBufferNames(void);

extern void _gdcInitCopper(void);

#endif /* _GDC_PRIV_H */
