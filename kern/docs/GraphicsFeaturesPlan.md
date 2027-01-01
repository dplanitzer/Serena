# More Graphics Features: Design and Implementation Plan

**Status:** 2027-01-01. Reviewed. The steps 1 to 5 are agreed, everything else is deferred. The steps 1 to 4 are done. Step 5 is implemented but not tested yet.

This plan adds more features of the Amiga graphics hardware to the graphics driver and `libgd`: 1280 pixel modes, bigger blits, lines, sprite collisions, double buffering, hardware scrolling, 15 color sprites, overlays and 31 kHz modes. It builds on [GraphicsPlan.md](GraphicsPlan.md) and [AGAPlan.md](AGAPlan.md).

## Principles

* **Memory.** An application only pays for what it uses. New `libgd` functions go into source files of their own, so that e.g. `consoled` doesn't get bigger because of line drawing. Features that need more graphics memory only use it if an application asks for them.
* Everything that changes what is on the screen is a command for the VBL queue. So a game sets up sprites, colors and the scroll position in one command buffer, and all of it appears in the same frame.
* An application asks what the hardware can do and never has to ask for the chipset.
* The driver rejects what it can't do. Today `gdDisplayMode()` ignores its `params` completely. With double buffering it starts to return `ENOTSUP` for everything that isn't supported.

## Overview

| Step | Feature | Chipset | Effort | State |
|---|---|---|---|---|
| 1 | 1280 pixel modes | AGA | small | done |
| 2 | Bigger blits | ECS, AGA | small | done |
| 3 | Lines and rectangle outlines | all | medium | done |
| 4 | Sprite collisions | all | small | done |
| 5 | Double buffering | all | small to medium | implemented |
| | 15 color sprites | all | medium | design agreed, deferred |
| | Overlay | all | medium | design agreed, deferred |
| | Hardware scrolling | all | medium | deferred, API open |
| | 31 kHz mode | AGA | large, with risks | deferred, comes last |

Sprite sizes are no longer part of the plan. The hardware has no zoom per sprite. AGA can only change the size of the sprite pixels for all sprites at the same time, including the mouse pointer.

The steps 1 to 5 don't depend on each other. The overlay needs the part of the scrolling design that is about the bitplane pointers.

## 1. 1280 pixel modes

1280 x 200/256 and 1280 x 400/512 (interlaced), on AGA with all pixel formats that the other AGA modes have.

* Two new table entries each for NTSC and PAL in `video_conf.c`, with a new flag `VCFLAG_SHRES`. `hSprScale` is 2.
* `BPLCON0`: `SHRES` instead of `HIRES`.
* Fetch: a unit of 64 pixels takes 8 color clocks instead of 16. `_calc_fetch_window()` returns `$38` and `$d0`, which are the standard values.
* Sprites have 1280 pixels per line too. `SPRES` and `_calc_sprite_ctl()` already support this. An image that was made for a 640 pixel display appears half as wide. An application learns about this from `xShift` and uses a wider image.

| Framebuffer | Memory |
|---|---|
| 1280 x 256, 3 planes | 120 KB |
| 1280 x 512, 3 planes | 240 KB |
| 1280 x 512, 8 planes | 640 KB |

**Bus cycles:** a line needs 20 fetches per plane. This is 26% of the bus cycles of a scanline with 3 planes and 70% with 8 planes. With 8 planes there are no free cycles left while a line is displayed, so the blitter and the CPU can only access graphics memory between the lines and in the vertical blank. Drawing is much slower in this mode.

**Switching:** the old and the new framebuffer exist at the same time for a moment. Between two modes with 1280 x 512 pixels and 8 planes, this is 1.3 MB of the 2 MB of graphics memory.

**Not on ECS.** ECS can do 1280 pixels too, but with at most 2 planes and 64 colors, and every color has to be spread over several color registers in a special format. This isn't worth the code for a mode with 4 colors. See *Later*.

`consoled` and the `display` tool pick the new modes up on their own. Text has 160 columns and is very narrow.

## 2. Bigger blits

The bigger blits came with ECS, not with AGA. The A3000 has them too.

| | Width | Height |
|---|---|---|
| OCS | 64 words (1024 pixels) | 1024 rows |
| ECS, AGA | 2048 words (32768 pixels) | 32768 rows |

**This gains very little for existing programs.** `libgd` already splits big rectangles, and a full screen of 640 x 512 is a single blit per plane today. It helps with 1280 pixel displays (80 words per row), big scrolling framebuffers, and long lines. It is cheap to do, and the line command should use the new size format from the start.

* `gd_op_blit_t`: `height` and `width` (in words) replace `bltsize` and `reserved`. The size of the command doesn't change.
* `BLTSIZV` and `BLTSIZH` are next to each other, and the write to the second one starts the blitter. So the interrupt handler writes both with a single `move.l`. This is as fast as today.
* OCS: the handler combines the two values for `BLTSIZE`. This needs one more test per blit.
* The pre-flight rejects sizes that the chipset can't do. 0 no longer stands for the maximum and is not valid.
* `libgd` has to know the limits. New: `GDC_GET_BLIT_CONSTRAINTS`, `gdGetBlitConstraints()`. `libgd` asks once when it opens the device. Images are at most 8192 x 8192 pixels, so it never splits a rectangle on ECS and AGA.

## 3. Lines and rectangle outlines

The blitter has a line mode. Its lines are **always one pixel wide**, and it needs about 1.1 us per pixel and plane. Filling a rectangle is faster for horizontal and vertical lines and supports any width. So there are two different implementations behind the API:

```c
// Attributes of horizontal lines, vertical lines and rectangle outlines
typedef struct gd_hvline_attrs {
    int     color;
    int     lineWidth;
    int     minterm;        // GD_MINTERM_XXX
} gd_hvline_attrs_t;

// Attributes of all other lines. They are always one pixel wide
typedef struct gd_line_attrs {
    int     color;
    int     minterm;        // GD_MINTERM_XXX
} gd_line_attrs_t;


// Horizontal and vertical lines. The line width extends down or to the right
extern void gdCmdDrawHLine(cmdbuf, dst, int x, int y, int length, const gd_hvline_attrs_t* attrs);
extern void gdCmdDrawVLine(cmdbuf, dst, int x, int y, int length, const gd_hvline_attrs_t* attrs);

// The outline is inside of the rectangle
extern void gdCmdDrawRect(cmdbuf, dst, int x, int y, int width, int height, const gd_hvline_attrs_t* attrs);

// Any line. Includes both end points
extern void gdCmdDrawLine(cmdbuf, dst, int x0, int y0, int x1, int y1, const gd_line_attrs_t* attrs);
```

### Minterms

The minterms of `gdCmdCopyRect()` are used without a change. The source S is the line color. Examples:

| Minterm | Result |
|---|---|
| `GD_MINTERM_COPY` | the line has the given color |
| `GD_MINTERM_XOR` | inverts the planes that are 1 in the color. Drawing the line again removes it. Good for selection rectangles |
| `GD_MINTERM_OR`, `GD_MINTERM_AND` | sets or clears single planes |

This costs nothing in the kernel: `GD_OP_BLIT` already has one minterm for planes with a color bit of 0 and one for planes with a 1. `libgd` calculates both from the given minterm. A plane that wouldn't change, e.g. XOR with 0, is removed from `planeMask` and isn't drawn at all.

### Implementation

**The first three** only need `libgd`: one or four fills with a minterm. Every pixel of an outline is drawn exactly once, which matters for XOR. `gdCmdDrawRect()` becomes a single fill if the lines touch each other.

**`gdCmdDrawLine()`** draws horizontal and vertical lines with a fill, and everything else with a new command `GD_OP_LINE`:

* It doesn't fit into `GD_OP_BLIT`. In line mode, channel A is an accumulator that the blitter changes while it draws. So the accumulator and the sign bit in `BLTCON1` have to be set up again for every plane.
* The command has the register values, like `GD_OP_BLIT`. It also has the same size and most fields are at the same place. So the handler needs very little additional code.
* The accumulator has 16 bits. So a line can be at most 16384 pixels wide and high. `gdCmdDrawLine()` doesn't draw longer ones.
* A line is always drawn from top to bottom. So it has the same pixels in both directions. This matters for XOR.
* **Clipping** in `libgd`: it calculates where the line enters and leaves the image, and the error at that point. So the visible part has exactly the same pixels as an unclipped line. Lines with more than 1024 pixels are split up in the same way on OCS.
* **Pre-flight:** the driver calculates the last pixel from the deltas and the error, and checks that both ends are inside of the image.

An outline needs 4 fills per used plane. With about 35 us (A4000T) and 170 us (A1200) per small fill, this is about 0.15 ms and 0.7 ms.

### Patterns

Not part of this plan, but the blitter supports them. In line mode, channel B holds a pattern of 16 pixels that repeats along the line, with a selectable start position. So dashes and dots cost no extra time. The details:

* The pattern counts pixels along the longer axis. So dashes on a diagonal look up to 1.4 times longer.
* A pattern can also be used for a horizontal fill, but not for a vertical one. Dashed vertical lines have to use the line mode and are one pixel wide.
* The gaps are transparent, or have a second color with another pair of minterms.

It can be added later as another field in both structures. `GD_OP_LINE` gets a field for the pattern right away, which is always `$ffff` for now.

## 4. Sprite collisions

`CLXDAT` tells which objects have touched each other, and reading it clears it. It knows these objects: 4 pairs of sprites (0/1, 2/3, 4/5, 6/7), the odd planes, and the even planes.

`CLXCON` (and `CLXCON2` for the planes 7 and 8) controls:

* whether the odd sprite of a pair counts. The even one always does
* which planes are looked at, and whether a pixel has to be 0 or 1 in them

```c
// VBL queue: what counts as a collision, starting with the next frame
extern void gdCmdSetCollisionMode(cmdbuf, const gd_collision_mode_t* mode);

// The collisions since the last call
extern int gdGetSpriteCollisions(device, unsigned int* pOutCollisions);     // GDC_GET_SPRITE_COLLISIONS
```

* The mode is a VBL queue command, because it belongs to the colors and images of a frame.
* **The VBL handler reads `CLXDAT` once per frame** and collects the bits. The system call returns the collected bits and clears them. So the result always covers complete frames, and a slow program doesn't miss a collision. The handler does this only after a program has set a mode.
* The bits have the same layout as the register, with names like `GD_COLLISION_SPRITE_23_45`.
* A process has to own at least one sprite. It only gets the bits of sprite pairs in which it owns a sprite.
* There is only one mode for the whole display. So only the process that has set it last gets collisions.
* The hardware reports collisions all the time for the odd or even planes if none of them is looked at. The driver removes these bits.

Limits of the hardware, which the documentation has to mention:

* It doesn't tell which sprite of a pair it was. Sprite 0 is the mouse pointer, so the pair 0/1 isn't useful for a game while the pointer is visible.
* On a normal display, a color usually uses odd and even planes, but the hardware checks them separately. "Sprite touches color 5" is only exact if the planes that are looked at are all odd or all even.

## 5. Double buffering

An application asks for it when it sets the display mode, and swaps the buffers with a command.

```c
#define GD_FRONT_BUFFER         1       // what is on the screen
#define GD_BACK_BUFFER          2       // exists only with double buffering
#define GD_OVERLAY_BUFFER       3       // reserved, see Overlay
#define GD_OVERLAY_BACK_BUFFER  4       // reserved

params.capabilities = GD_CAP_DOUBLE_BUFFERED;           // already exists
gdDisplayMode(device, &mode, &params, GD_APPLY);

// Replace gdCreateFrontBufferImage(). Nothing is allocated
extern gd_image_t _Nonnull gdGetFrontBufferImage(device);
extern gd_image_t _Nullable gdGetBackBufferImage(device);     // NULL without double buffering

// VBL queue: the front and back buffer trade places
extern void gdCmdSwapBuffers(cmdbuf);                   // GD_OP_SWAP_BUFFERS
```

### What the names mean

`GD_FRONT_BUFFER` is always the picture on the screen, and `GD_BACK_BUFFER` is always the one that isn't. So an application gets the image object of the back buffer once, and always draws to it.

### The image objects

The front and back buffer always exist at most once per display. So their image objects are not allocated dynamically.

* They are part of `struct gd_device`. Global variables were the first idea, but an image object contains the file descriptor of its device, and `gdCreateDevice()` takes a path. So there may be more than one device, e.g. with a graphics card.
* `gdGetFrontBufferImage()` and `gdGetBackBufferImage()` ask the driver for the current size and format, update the object and return it. The pointer never changes. There is always a front buffer, because the driver sets a display mode when it starts. So only the getter for the back buffer may return NULL. An application calls them once, and again after the display mode has changed. `gdDisplayMode()` updates both objects on its own.
* `gdDestroyImage()` returns an `int` from now on: -1 with `EINVAL` for these two images, because passing them is a bug in the application.

### The main loop of a game

```c
vblPool = gdCreateCommandBufferPool(device, 1, 1024, 0);    // exactly one buffer
back = gdGetBackBufferImage(device);

for (;;) {
    cb = gdAcquireCommandBuffer(vblPool, 0);        // blocks until the previous swap is done

    draw the picture to 'back' and submit it        // graphics queue, a pool of its own

    gdCmdBegin(cb);
    gdCmdSwapBuffers(cb);
    gdCmdMoveSprite(cb, ...);                       // appears in the same frame
    gdCmdEnd(cb);
    gdSubmitCommandBuffer(cb, GD_VBL_QUEUE);

    calculate the next frame                        // while the blitter is still drawing
}
```

The same loop with `gdWaitQueue()`. It works with any number of command buffers in the pool, and it is the right choice if the application draws with the CPU, because the CPU has to wait for the blitter anyway:

```c
back = gdGetBackBufferImage(device);

for (;;) {
    draw the picture to 'back' and submit it        // graphics queue
    gdWaitQueue(device, GD_GRAPHICS_QUEUE);         // the picture is complete

    cb = gdAcquireCommandBuffer(vblPool, 0);
    gdCmdBegin(cb);
    gdCmdSwapBuffers(cb);
    gdCmdMoveSprite(cb, ...);                       // appears in the same frame
    gdCmdEnd(cb);
    gdSubmitCommandBuffer(cb, GD_VBL_QUEUE);

    gdWaitQueue(device, GD_VBL_QUEUE);              // the swap is done, 'back' is free
}
```

The first version is better for a game that draws with the blitter: the application never waits for the blitter and uses this time to calculate the next frame. Notes:

* **In the first version, the buffer has to be acquired before the drawing starts.** A command buffer returns to its pool after the swap, so this is the point at which the back buffer is free. If the drawing commands are submitted earlier, they still draw to the old back buffer, which is about to appear on the screen.
* The first version only works with a pool of one buffer.
* **A swap waits for the drawing.** The driver doesn't execute a command buffer with a swap before all command buffers that were submitted to the graphics queue earlier are done. If the picture isn't complete at the start of a frame, the old one stays for one more frame, and the sprites of the same command buffer wait too. Without this rule the application would have to call `gdWaitQueue(device, GD_GRAPHICS_QUEUE)` before every swap, and couldn't use the time.
* An application that draws with the CPU still has to call `gdWaitQueue(device, GD_GRAPHICS_QUEUE)` before it touches pixels that the blitter is working on.

More rules:

* **The names change when the swap is executed.** The driver looks up the image of a drawing command when the command buffer is submitted. So drawing commands that are submitted before the swap is done still draw to the old back buffer.
* **The content is not copied.** After a swap, the back buffer contains the picture before the last one. A game that only draws changes has to draw the changes of two frames.
* **One swap per vertical blank.** A second swap waits for the next one, together with everything behind it. On an interlaced display this means one swap per field, 50 or 60 per second. Every picture of a fast animation is then shown with half of its rows, like on a TV.
* Without double buffering, the command has no effect.

### CPU access

A mapping belongs to the memory, not to the name. An application that draws with the CPU has two possibilities:

* map the back buffer, draw, unmap it and swap
* map both buffers once and trade the two addresses after every swap

The mapping is never invalid, but after a swap the mapped memory is the one on the screen.

### Implementation

* The two buffers are separate images. Two blocks of half the size are easier to find in fragmented memory than a big one.
* **The VBL handler** writes the addresses of the other image to the running Copper program and to the bitplane pointers, in the same way as it changes sprites today. The display window opens in line 44, so there is enough time. An interlaced display has two field programs, and both are changed.
* **The names** are exchanged by the gdc vcpu in `_gdcRetire()`, which holds the gdc lock. This happens before the command buffer returns to its pool and before `gdWaitQueue()` returns. So the image table is still only changed while the lock is held, and the lookup of images stays as it is.
* **Waiting for the drawing:** every command buffer gets a sequence number when it is submitted, and the graphics queue executes them in order. So the VBL handler compares the number of the command buffer with the swap with the number of the oldest one in the graphics queue that isn't done. Commands of other processes behind it in the VBL queue wait too, but not the mouse pointer.
* The Copper program holds a reference to both images. The display mode can't be changed while one of them is mapped (`EBUSY`), as today.
* The fatal error screen uses the buffer that is being shown.
* Both buffers are cleared when the display mode is set.
* **`consoled` always has the front buffer mapped**, so that an application isn't able to change the display mode. Until there is a window server, the control sequence for the display mode takes a fourth parameter: `CSI = Pw ; Ph ; Pf ; 2 z` selects double buffering. `consoled` doesn't map the buffers and doesn't draw anything until another display mode is selected. So the screen belongs to the application.
* `gdDisplayMode()` returns `ENOTSUP` for parameters that aren't supported yet: overlay, pan and overscan sizes, and genlock.

**This is straightforward.** All the pieces exist, and I expect about 1 KB of kernel code. `consoled` and the boot screen don't use it and need no more memory.

| | One buffer | Two buffers |
|---|---|---|
| 320 x 256, 4 planes | 40 KB | 80 KB |
| 320 x 256, 8 planes | 80 KB | 160 KB |
| 640 x 256, 4 planes | 80 KB | 160 KB |

### Together with an overlay

All four names are reserved now.

* **First version:** only the framebuffer can have a back buffer. The overlay has a single buffer, and commands that draw to it are visible right away. This fits the typical use, a status display that rarely changes.
* **Later:** a new capability `GD_CAP_OVERLAY_DOUBLE_BUFFERED` adds `GD_OVERLAY_BACK_BUFFER`. Without it, nothing changes for existing applications.
* **A swap always swaps every layer that has a back buffer.** So one command is enough, and the layers never get out of step.

The hardware has no problem with any of these combinations. The bitplane pointers of both layers are independent, so the only price is memory.

### Together with scrolling

A swap changes which image is shown, and scrolling changes which part of it. The address in the bitplane pointers is the sum of both, so the two features don't get in each other's way, and a game can change both in the same frame. Whether the two buffers need different scroll positions is one of the questions that a side scrolling game will answer.

## Steps

Every step leaves a working system, and is built, tested and committed separately. OCS/ECS must still work after every step (A3000).

1. **1280 pixel modes.** *Test:* picture, mouse pointer and text cursor in all new modes, interlaced and with 8 planes; `consoled` with 160 columns; light pen position if possible.
2. **Bigger blits.** *Test:* the random blit tests with images wider than 1024 pixels and higher than 1024 rows; `blit_screen` before and after; WinUAE with an OCS configuration.
3. **Lines.** *Test:* random lines with all minterms compared with lines drawn by the CPU, also clipped ones; outlines with all line widths; XOR twice restores the picture; pre-flight with lines that leave the image; time per line.
4. **Collisions.** *Test:* sprites that touch each other, and planes; two sprites of a pair; no lost collisions with a slow reader.
5. **Double buffering.** *Test:* an animation without tearing in all modes including interlaced; the names after one and two swaps; two swaps in one command buffer; a swap right after a lot of drawing commands shows only complete pictures; `gdDestroyImage()` fails for both buffers; mapping both buffers; sprites, colors and swap in the same frame; switching the display mode back; unsupported parameters are rejected.

## Effects on existing code

| Where | Steps |
|---|---|
| `video_conf.c` | 1 |
| `copper_prog.c` | 1, 5 |
| `gdc_blit_asm.s`, `gdc_cmdbuf.c` (pre-flight) | 2, 3 |
| `gdc_vbl.c` | 4, 5 |
| `gdc_blit.c` (waiting for the drawing) | 5 |
| `consoled`, `libgd_tests` (`gdCreateFrontBufferImage()`) | 5 |
| `gdc_image.c`, `gdc_display.c` | 5 |
| `libgd` | 2 to 5 |

The debug kernel has 17 KB left in the ROM. My rough estimate for the steps 1 to 5 is 3 KB.

## Deferred: 15 color sprites

The design is agreed.

Two sprites can be attached: an even one and the next one. Together they have 4 planes, which are 15 colors and transparent. The colors are 17 to 31. This works on all chipsets.

**The image decides.** There is a new pixel format `GD_RGB_SPRITE_4`.

* An application acquires two sprites, e.g. 2 and 3, and binds an image with the new format to the even one. The driver uses the odd one for the other two planes. All other commands are only sent to the even one, and the driver always moves both.
* Binding a normal image, or none, separates them again. Commands for the odd sprite have no effect while it is attached.
* Binding fails silently, like other invalid commands, if the sprite is odd or if the process doesn't own both.
* `gdAcquireSprites()` with a `basePriority` of 2, 4 or 6 returns a pair today. For "any pair", `GDC_ACQUIRE_SPRITES` gets an additional parameter for the alignment.
* An image holds the data of both sprites in one memory block. `gdMapImage()` and `gdWritePixels()` see an image with 4 planes.

An application never has to think about control words or an attach bit. The alternative is an explicit command that attaches two sprites with normal images. This exposes how the hardware works, and the application has to split its picture and keep two images in sync.

Sprite 0 is the mouse pointer and `consoled` uses one for its text cursor. So up to three 15 color sprites (2/3, 4/5, 6/7) are available, and two if the display scrolls horizontally.

## Deferred: overlay

The design is agreed. See *Double buffering* for how the two work together.

The hardware calls this dual playfield: two pictures on top of each other. Color 0 of the upper one is transparent.

| | Planes per layer | Colors |
|---|---|---|
| OCS, ECS, 320 pixels | up to 3 | 8 + 7 |
| OCS, ECS, 640 pixels | up to 2 | 4 + 3 |
| AGA | up to 4 | 16 + 15 |

`gd_display_params_t` already has `overlayPixelFormat`. Design:

* `overlayPixelFormat` other than 0 selects a display mode with an overlay. New: `overlayWidth` and `overlayHeight`, like `panWidth` and `panHeight`.
* The overlay is an image with the predefined id `GD_OVERLAY_BUFFER`. It is used in the same way as the framebuffer: blits, lines, `gdMapImage()`. New: `gdCreateOverlayImage()`.
* `gdCmdScroll()` with layer 1 moves the overlay. Both layers scroll independently.
* **The framebuffer is playfield 1 and the overlay playfield 2, with the priority bit set.** So the framebuffer keeps its colors 0 to 15, as on a display without overlay.
* **Colors of the overlay:** 8 to 15 on OCS/ECS. This can't be changed. On AGA the offset can be selected, and 32 is a good choice, because sprites use 16 to 31. `gdGetDisplayInfo()` returns the offset, so that an application doesn't have to know it.
* **Numbers of planes:** the hardware assigns the planes alternately. So both layers need the same number of planes, or the framebuffer has one more. Other combinations return `ENOTSUP`. HAM and EHB are not possible.
* Sprites stay in front of both layers.

An overlay costs the memory and the bus cycles of its planes. 320 x 256 with 3 planes are 30 KB.

Uses: status displays and parallax scrolling in games. For a GUI I see less use, because both layers only have 16 colors.

## Deferred: hardware scrolling

Deferred until there is a side scrolling game that shows what the API has to look like, especially together with double buffering. This section is the original proposal and collects the facts about the hardware.

`gd_display_params_t` already has `panWidth` and `panHeight`. They become the size of the framebuffer, which may now be bigger than the display. 0 means the size of the display.

```c
// VBL queue: the pixel of the framebuffer that appears in the top left corner
extern void gdCmdScroll(cmdbuf, int layer, int x, int y);       // GD_OP_SCROLL
```

`layer` is 0 for the framebuffer and 1 for the overlay. The position is limited to the framebuffer. Sprites don't move.

### How it works

* **Vertical:** only the bitplane pointers change.
* **Horizontal:** the pointers select the fetch unit, and `BPLCON1` delays the picture by the remaining pixels. On AGA the delay has 8 bits in units of a 1280 pixel. Without AGA it has 4 bits in units of a 320 pixel, so a 640 pixel display moves in steps of 2 pixels.
* The VBL handler edits the running Copper program and writes the same values to the registers, as it does for sprites today. The display window opens in line 44, so there is enough time.
* Interlaced: both field programs are changed. The second field starts one row further.

### Sprites versus speed

A display that scrolls horizontally has to fetch one more unit at the start of a line. This takes away the time in which the last sprites are fetched. The length of a unit depends on the fetch width:

| Fetch unit | First fetch | Sprites left | Used for |
|---|---|---|---|
| none (no horizontal scrolling) | `$38` | 8 | |
| 8 color clocks | `$30` | 7 | 320 pixels with 16 bits, 640 with 32 bits, 1280 with 64 bits |
| 16 color clocks | `$28` | 5 | 320 pixels with 32 bits, 640 with 64 bits |
| 32 color clocks | `$18` | 1 | 320 pixels with 64 bits |

A narrow fetch needs more bus cycles. Share of the bus that the bitplanes use while a line is displayed:

| | 7 sprites | 5 sprites | 1 sprite |
|---|---|---|---|
| 320 pixels, 4 planes | 50% | 25% | 12.5% |
| 320 pixels, 8 planes | **100%** | 50% | 25% |
| 640 pixels, 4 planes | 50% | 25% | not available |
| 640 pixels, 8 planes | **100%** | 50% | not available |

Proposal: the driver uses the unit of 16 color clocks, which leaves 5 sprites. If an application sets `GD_CAP_SPRITES` in `capabilities`, which already exists, it uses 8 color clocks and leaves 7 sprites. `gd_sprite_constraints_t` gets the number of usable sprites. A framebuffer that isn't wider than the display keeps all 8 sprites and today's fetch.

Without AGA, the unit is always 8 color clocks.

### Memory

| Framebuffer | Display | 4 planes |
|---|---|---|
| 640 x 256 | 320 x 256, two screens wide | 80 KB |
| 1280 x 256 | 640 x 256, two screens wide | 160 KB |

An endless scrolling world doesn't need a big framebuffer: a game scrolls by up to one tile, draws the next column of tiles outside of the visible part, and then jumps back.

## Deferred: 31 kHz mode

Only 640 x 480 with 60 Hz, not interlaced, for VGA monitors. It is valuable because the interlaced modes flicker, especially on a PAL machine with its 25 full pictures per second. It comes last because it has the biggest potential to cause problems.

The line frequency is twice as high, so a line only has 114 color clocks instead of 227.

**How:** `BEAMCON0` turns the fixed PAL/NTSC timing off, and about ten registers define the sync, blanking and total size. The Linux driver has working values for 640 x 480. The 640 pixels of a line are output with the pixel clock of the 1280 pixel modes, so step 1 is needed first.

Decided:

* **One sprite is enough.** The shorter line leaves less time before the first bitplane fetch. With the timing of the Linux driver, it starts at color clock 24, which is enough for only one sprite. It belongs to the mouse pointer, which reduces the CPU time that a GUI needs. Games are not expected to use this mode.
* `consoled` has to draw its text cursor itself in this mode.
* **No light pen.** It is turned off in this mode.
* **Confirmation:** the `display` tool switches back after 15 seconds unless the user confirms the new mode. Later, this is the job of the window server.
* The system always starts with a 15 kHz mode. `gd_display_mode_t` gets the line frequency, so that a program is able to tell the modes apart.
* Only AGA. ECS can only show 2 planes in this mode. The A3000 has a built-in display enhancer that produces 31 kHz for every normal mode.

Still to be solved:

* **Less time in the vertical blank:** about 45 lines of 32 us, or 1.4 ms, instead of 2.8 ms. The budget of the VBL handler has to be smaller, and it has to be measured again on an A1200.
* Paddles count in scanlines and give other values. `chipset_wait_bof()` only knows PAL and NTSC.
* The Hardware Reference Manual warns that wrong `BEAMCON0` values could damage a monitor. So the first step is a small experiment with a test picture and the values of the Linux driver.

## Later

* Wider general lines: several lines next to each other, shifted along the shorter axis. This leaves no holes, but the line gets thinner the closer it is to a diagonal.
* Dashed lines, see *Patterns*.
* Filled polygons with the fill mode of the blitter.
* 1280 pixel modes on ECS.
* Scrolling with the Copper in the middle of the screen: split screens, and endless vertical scrolling in a ring buffer. The latter would also make full screen scrolling in `consoled` almost free.
* Access control. Until the window server exists, any process can scroll the display or change the collision mode, just like the colors today.

## Open hardware questions

Only needed for the deferred parts. To be looked up in the Alice and Lisa specifications, or tested on the A1200:

1. Overlay: how many planes does a playfield have on AGA, and is the table for `PF2OF` (`BPLCON3` bits 12 to 10) 0, 2, 4, 8, 16, 32, 64, 128?
2. Scrolling: do the bits of `BPLCON1` mean `PF2H7, 6, 1, 0, PF1H7, 6, 1, 0, PF2H5-2, PF1H5-2` from bit 15 down to bit 0?

## Sources

* Amiga Hardware Reference Manual: line mode, collisions, dual playfield, attached sprites, scrolling, ECS registers.
* Linux `amifb.c`: 31 kHz timing, `BPLCON1`, sprite DMA times.
* amiga-dev.wikidot.com: `CLXCON2`, `FMODE`, `BPLCON1`, `BPLCON3`.

The sprite counts under *hardware scrolling* are calculated from the DMA times. The manual confirms the first row (sprite 7 is lost), and a forum thread confirms that most sprites are lost at `$18`.

## Decisions

Decided:

1. 1280 pixel modes and the 31 kHz mode only on AGA.
2. An API to get the blit constraints of the machine.
3. Lines take a minterm, and the attributes are in structures. No patterns for now.
4. The collision mode is a VBL queue command, and the driver collects the collisions of every frame.
5. No sprite sizes.
6. Double buffering is requested with the display mode, and `gdCmdSwapBuffers()` swaps all layers in lockstep.
7. 15 color sprites: the format of the image decides. Deferred.
8. Overlay: a second image on top of the framebuffer, selected with the display parameters. Deferred.
9. Hardware scrolling is deferred until there is a side scrolling game.
10. 31 kHz: only 640 x 480 with 60 Hz, one sprite, no light pen. Deferred, comes last.
11. Double buffering is step 5. The image objects of the front and back buffer are part of the device, and there is a getter for each of them.
