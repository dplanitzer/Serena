# Graphics Driver: Design and Implementation Plan

**Status:** 2026-12-31. Approved. Done. All steps are implemented and tested.

This plan gives the graphics driver (`IOGraphicsDriver`, `AGADriver`, `gdc`) and `libgd` a real command buffer lifecycle, two asynchronous queues and blitter support.

HRM is the *Amiga Hardware Reference Manual*, 3rd edition.

## Principles

* Explicit API: an application records commands in a command buffer and submits the whole buffer with a single system call.
* The driver has two halves. `libgd` does the thinking: clipping, masks, shifts, direction, color conversion. The kernel does what the hardware can do directly, and nothing else.
* Resources (images, sprites, pools) are created and destroyed synchronously with `fd_cntl()`. Commands only use them.
* Every queue accepts every command buffer. It skips the commands that it doesn't support.
* An application can't endanger the kernel by not playing by the rules, e.g. by destroying an image that a queued command needs, or by crashing at any time.
* Interrupt handlers only execute commands. Everything else (lookup, validation, reference counting, freeing memory, pools) is done by the submit call or by the gdc vcpu.
* `libgd` marks everything that is specific to the Amiga with a comment.

## What is wrong today

| Problem | Where |
|---|---|
| There is no asynchronous execution. `gdcSubmitCommandBuffer()` executes all commands before it returns | `gdc_cmdbuf.c` |
| A queue can't skip an unknown command because a command doesn't know its own size. It fails with `EINVAL` and the remaining commands are lost | `_exec_xxx_cmds()` |
| The only blit command, `GD_OPCODE_CLEAR_PIXELS`, clears the pixels with the CPU | `gdcClearPixels()` |
| Every CLUT change, sprite image change and show/hide copies the whole Copper program, may allocate memory, and wakes up a vcpu to clean up afterwards | `copper_get_editable_prog()` |
| Sprite moves and sprite image changes take two different paths to the hardware | `sprite_ctl_submit()`, `copper_schedule()` |
| Images are looked up in a linked list, which an interrupt handler can't use safely | `_gdcGetImageById()` |

**The transfer queue is still in use**, but only in one place: `consoled` uploads the image of its text cursor with it, once at startup. That is easy to replace (see *Sprite images*), so the transfer queue can go. Nothing but the libgd test uses `GD_BLIT_QUEUE`.

## Command buffer lifecycle

```
           gdCreateCommandBufferPool()
                     |
                     v
   +------------>  FREE
   |                 |  gdAcquireCommandBuffer()     blocks, or EAGAIN
   |                 v
   |             ACQUIRED   application records commands
   |                 |  gdSubmitCommandBuffer()      pre-flight: retains the images
   |                 v
   |              QUEUED    belongs to the kernel
   |                 |  blitter or VBL interrupt
   |                 v
   |             EXECUTED
   |                 |  gdc vcpu                     releases the images
   +-----------------+      retired: back to its pool
```

### Pre-flight

`GDC_SUBMIT_CMDBUF` walks through all commands before it puts the buffer on the queue. It checks the sizes, resolves the image ids, retains the images and checks that every blit stays inside its images. This work has to be done by someone, and here it runs with interrupts enabled.

The result is stored in the kernel's own `cmdbuf` object, not in the commands:

```c
image_t* _Nullable  images[IMAGE_TABLE_SIZE];   // retained images, indexed by table slot
```

An image id contains the slot of the image in the image table (see *Images*). So the interrupt handler gets the image with `cmdbuf->images[id & mask]`, and skips the command if the result is NULL. Nothing has to be searched or verified. The pre-flight turns a command that refers to an image that doesn't exist into a `GD_OP_NOP`. (Image id 0 has a meaning of its own: it unbinds the image of a sprite. Slot 0 is always NULL.)

Why not write the image pointer into the command itself?

* The command buffer stays writable for the application after the submit. An application that accidentally continues to record into a submitted buffer would overwrite a kernel pointer, and the kernel would later read from and release a random address. With the array it can at most select a different image that this buffer has retained.
* An image is retained once per command buffer and not once per command. 500 blits from the same sprite sheet cost one retain and one release.
* The gdc vcpu only has to look at the array to release the images. It doesn't have to parse the commands again.

The cost is 256 bytes per command buffer, and two or three additional instructions per image in the interrupt handler.

**Limit:** with one array entry per table slot, a command buffer can never refer to more images than the array can hold. So no check is needed as long as the image table has 64 slots. If the table has to grow, the array stays at 64 entries, the pre-flight replaces the ids with array indices, and submit fails with `E2BIG` if a command buffer refers to more than 64 different images. `libgd` documents the limit of 64 images per command buffer from the beginning, so that applications don't depend on more.

**Remaining gap:** an application can still change the offsets or the size of a blit after the pre-flight. Without memory protection this is no new risk, because it can write to any address anyway. Once Serena has memory protection, submit takes the write access to the pages of the buffer away and retiring gives it back. Command buffers then have to be aligned to pages. The command format doesn't change.

### Retirement

The interrupt handler puts an executed buffer on a list and wakes up the gdc vcpu, which already exists. It releases the images, puts the buffer back into its pool and wakes up waiting vcpus. So interrupt handlers never touch the pools. The additional latency is hidden by a pool with enough capacity: one more buffer than without it.

### libgd

```c
// Command buffers are allocated on demand, up to 'capacity'. GD_POOL_PREALLOCATE
// allocates all of them right away.
extern gd_cmdpool_t _Nullable gdCreateCommandBufferPool(gd_device_t _Nonnull device, size_t capacity, size_t byteSize, int flags);
extern void gdDestroyCommandBufferPool(gd_cmdpool_t _Nullable pool);

// Waits until a command buffer is available. Fails with EAGAIN instead if 'flags'
// contains GD_NONBLOCK. May fail with ENOMEM if the pool isn't preallocated.
extern gd_cmdbuf_t _Nullable gdAcquireCommandBuffer(gd_cmdpool_t _Nonnull pool, int flags);

// Returns a command buffer to its pool without executing it
extern void gdReleaseCommandBuffer(gd_cmdbuf_t _Nonnull cmdbuf);

// The command buffer belongs to the driver after this call has succeeded. It still
// belongs to the application if the call has failed.
extern int gdSubmitCommandBuffer(gd_cmdbuf_t _Nonnull cmdbuf, int queue_id);

// Waits until everything that was submitted to the queue before this call has been
// executed
extern int gdWaitQueue(gd_device_t _Nonnull device, int queue_id);

// Retires all command buffers that are still waiting in the queue without executing
// them, and then waits until the one that is executing right now is done
extern int gdDrainQueue(gd_device_t _Nonnull device, int queue_id);
```

`gdCreateCommandBuffer()` and `gdDestroyCommandBuffer()` are removed.

Notes:

* `gdWaitQueue()` and `gdDrainQueue()` only affect the command buffers of the calling process.
* **After `gdDrainQueue()`** the application doesn't know which commands were executed. It should set all colors, sprites and pixels that it still cares about again.
* **`gdWaitQueue()` is necessary.** Once blits are asynchronous, an application has to know when a blit is done before it touches the same pixels with the CPU. On the VBL queue it also gives a game its frame clock.
* **`gdReleaseCommandBuffer()`** is the way out if recording has failed, e.g. because the buffer overflowed.

### Pools

* A pool belongs to a process. All its command buffers have the same size.
* By default a command buffer is allocated when an acquire finds no free one and the capacity isn't reached yet. It stays allocated until the pool is destroyed, so this only happens in the first few frames.
* `GD_POOL_PREALLOCATE` allocates all command buffers together with the pool. Acquiring then never allocates memory and never fails with `ENOMEM`.
* `libgd` allocates its own `gd_cmdbuf` objects together with the pool, because they are tiny. An object loses its buffer address when it is submitted or released. So an application that continues to record into it by mistake gets `ENOSPC` and doesn't overwrite anything.
* Free command buffers are on a list that is protected by the gdc lock. Interrupt handlers don't use it.
* A blocked acquire sleeps on a wait queue without holding the gdc lock. It can't use the kernel's `sem_t`, because a semaphore wait ignores aborts and Ctrl-C would not work. All pools share a single wait queue. So a pool can be destroyed while another vcpu waits for one of its buffers: the waiter wakes up and fails with `EINVAL`.
* Destroying a pool drains its command buffers from both queues first. An application that wants them to be executed calls `gdWaitQueue()` before that.

### Kernel API

`GDC_CREATE_CMDBUF` and `GDC_DESTROY_CMDBUF` are replaced:

| Command | Purpose |
|---|---|
| `GDC_CREATE_CMDPOOL` | capacity, byte size, flags -> pool id |
| `GDC_DESTROY_CMDPOOL` | pool id |
| `GDC_ACQUIRE_CMDBUF` | pool id, flags -> index, address |
| `GDC_RELEASE_CMDBUF` | pool id, index |
| `GDC_SUBMIT_CMDBUF` | queue id, pool id, index |
| `GDC_WAIT_QUEUE` | queue id |
| `GDC_DRAIN_QUEUE` | queue id |

`IOGraphicsDriver` gets one method for each of them. Retiring a command buffer is internal to `gdc`.

### Closing the driver

`AGADriver_doClose()` frees everything that a process has left behind, also if it has crashed. Today it destroys the images before the command buffers. With asynchronous queues the order is:

1. Destroy its pools. This drains both queues: the waiting command buffers are removed and the images of all executed ones are released.
2. Release its sprites. They are turned off on the next VBL.
3. Unmap and destroy its images. The memory of an image that the display still shows is freed when the display lets go of it.

The reference counts alone already keep the memory safe. The order makes sure that no command of a dead process is executed afterwards.

Draining the VBL queue never has to wait: nothing is executing while interrupts are disabled, so even a command buffer that is only partially executed can be removed. The graphics queue (step 4) has to wait for the blit that is running. This wait ignores aborts, because the process is usually being terminated at this point, and it must not hold the gdc lock, because the gdc vcpu needs it.

## Command format

Every command starts with the same header:

```c
typedef struct gd_op {
    uint16_t    opcode;
    uint16_t    size;       // size of the whole command in bytes, a multiple of 4
} gd_op_t;
```

A queue skips an unknown command by adding `size`. This also allows new commands in the future without breaking an older driver.

The pre-flight fails with `EINVAL` if a `size` is smaller than the header, not a multiple of 4, or goes past the end of the buffer. The buffer isn't queued then. Commands with an unknown opcode, an image that doesn't exist or a rectangle outside of the image are skipped.

The interrupt handlers check `size` once more. This costs very little, and a 0 that was written after the submit would otherwise stop the whole machine in an endless loop.

## VBL queue (`GD_VBL_QUEUE`)

Replaces `GD_SPRITE_QUEUE`. On every VBL the interrupt handler executes all queued command buffers in the order of their submission.

| Command | libgd |
|---|---|
| `GD_OP_SPRITE_IMAGE` | `gdCmdBindSpriteImage()` |
| `GD_OP_SPRITE_MOVE` | `gdCmdMoveSprite()` |
| `GD_OP_SPRITE_SHOW` | `gdCmdShowSprite()` |
| `GD_OP_CLUT_RGB4` | `gdCmdClut()` |

`gdClut()` and `GDC_CLUT` are removed. `gdCmdClut()` takes 32 bit colors like `gdClut()` does today, and `libgd` packs them into the 12 bit format of the color registers. A 24 bit AGA palette gets its own opcode later.

### In-place edits

The sprite change tables are replaced by a real queue. What makes it fast: **the interrupt handler edits the running Copper program in place.** For a sprite pointer or a color it

1. writes the new value into the running Copper program, for all following frames (into both field programs if the display is interlaced), and
2. writes the same value to the hardware register, for the frame that is just starting.

The order matters. The Copper runs at the same time, and its fetch of the value is also the write to the register. So it has either written the old value before step 1, and step 2 corrects it, or it writes the new value itself. Both lead to the correct result.

There is enough time: the VBL interrupt comes at line 0, sprite DMA starts at line 20 or later, and the picture starts at line 44.

Copper programs are then only created and switched for a new display mode. `copper_get_editable_prog()`, the sprite change table and its assembler functions are removed. The light pen bit in BPLCON0 is edited in place too.

### Details

* **Mode switch:** a new Copper program is compiled before the VBL that activates it, so a command buffer could change a color in between. The handler therefore copies the current colors and sprite pointers into the new program when it activates it, and then executes the queue.
* **Work limit:** very long command buffers must not block all interrupts or delay the light pen driver, which has to read the beam position before line 20. The handler has a budget of 64 units per VBL and continues on the next VBL when it is used up. A command costs one unit, and a CLUT command one more for every 4 colors. All sprites and all colors together are less than 40, so the changes of a normal command buffer appear in a single frame. The beam position can't be used as the limit, because an enabled light pen freezes the beam counters until line 20.
* **Interlaced displays:** the queue is executed for every field, like the sprite moves today.
* **Mouse cursor:** it is driven by the HID manager and not by a command buffer. It gets one small "pending" record of its own that the handler applies before the queue.
* **Releasing a sprite:** it is available to others right away. The handler turns it off on the next VBL, before it executes the queue, and the gdc vcpu releases its image after that.
* **Images of sprites:** a sprite shows its image long after the command buffer was retired, so it needs its own reference. The handler only stores the pointer of the image that the sprite shows now. The gdc vcpu takes the reference when it retires command buffers, in this order:
  1. Take all executed command buffers off the list.
  2. For every sprite: if it shows a different image than the one that is retained for it, then retain the new image and release the old one.
  3. Release the images of the command buffers and put the buffers back into their pools.

  The new image can't disappear before step 2, because the command buffer that has bound it still holds its reference. This is also true if the handler binds yet another image in the meantime: that command buffer is not on the list yet.
* **Copper programs:** there is only one per display mode, so retired programs are freed and no longer cached. A program holds a reference to its front buffer.
* **`gdGetClut()`** returns the colors of the last executed command buffer.
* **Limitation as today:** the position of a sprite is stored in its image. So an image can only be bound to one sprite at a time.

### Sprite images

Today, sprite images can't be mapped and the transfer queue is the only way to fill them. In the future `gdMapImage()` accepts them too: it returns the pixel data as two planes, without the control words. The rows of the two planes alternate, which `bytesPerRow` already describes, so no special case is needed to access them. A new `libgd` function `gdWritePixels(image, planes, bytesPerRow, format)` maps an image, copies the pixels with the CPU and unmaps it. It works for all images and replaces `gdCmdWritePixels()`.

## Graphics queue (`GD_GRAPHICS_QUEUE`)

Replaces `GD_BLIT_QUEUE`. It executes blits as soon as possible and is driven by the blitter interrupt.

### libgd

```c
// Fills the rectangle with the color index 'color'
extern void gdCmdFillRect(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull dst, int x, int y, int width, int height, int color);

// Copies a rectangle. 'minterm' combines the source (B) with the destination (C)
// inside of the rectangle (A = 1). Overlapping rectangles in the same image are fine.
extern void gdCmdCopyRect(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull dst, int dx, int dy, gd_image_t _Nonnull src, int sx, int sy, int width, int height, int minterm);
```

There are constants for the usual minterms, e.g. `GD_MINTERM_COPY` ($CA) and `GD_MINTERM_XOR` ($6A). `gdCmdClearPixels()` (removed in step 1) comes back as a `gdCmdFillRect()` of the whole image with color 0.

`libgd` clips the rectangles to the images, calculates offsets, masks, shifts and modulos, picks the direction, and splits blits that are larger than 1024 x 1024 pixels. That is the limit of the original chipset, and staying below it means that the kernel doesn't have to handle different chip versions. If both edges are aligned to words and nothing has to be combined, `libgd` turns the unnecessary DMA channels off. That makes fills and copies a lot faster.

### Kernel command

One command covers fill and copy, for all planes of an image:

```c
typedef struct gd_op_blit {
    gd_op_t     op;
    int         dstImageId;     // channel D, and C if it is used
    int         srcImageId;     // channel B (or A if aligned); 0 -> none
    int32_t     dstOffset;      // byte offset of the first word, relative to the start of a plane
    int32_t     srcOffset;
    uint16_t    bltcon0;        // shift and channels. The minterm is added by the kernel
    uint16_t    bltcon1;        // shift and direction
    uint16_t    bltafwm;
    uint16_t    bltalwm;
    int16_t     dstModulo;
    int16_t     srcModulo;
    uint16_t    bltsize;
    uint8_t     planeMask;      // planes to process
    uint8_t     color;          // selects the minterm for every plane
    uint8_t     minterm[2];     // for color bit 0 and 1
    uint16_t    reserved;
} gd_op_blit_t;
```

A fill uses two minterms, one that clears and one that sets the bits, and `color` selects one for each plane. A copy uses the same minterm twice.

**Why image ids and offsets and not plain addresses?** Plain addresses would save a few instructions, but:

* a display mode change allocates a new front buffer. A command that was recorded earlier would write into freed memory.
* the blitter ignores the MMU. With plain addresses every process could overwrite the kernel once Serena has memory protection, and the format would have to change then.

The pre-flight resolves the image and checks that the blit stays inside the plane. The interrupt handler adds the plane address. All other values go straight to the registers, except that line mode and area fill are masked out.

### Execution

* **The interrupt handler is the right place.** A vcpu would add a context switch to every single blit. The handler only needs the current command buffer and the registers.
* Each interrupt starts the blit for the next plane, then the next command, then the next command buffer. Executed command buffers are handed to the gdc vcpu.
* If the queue is idle, submitting sets the blitter interrupt request bit in INTREQ. So the first blit is started by the same handler and there is only one code path.
* **The interrupt must be acknowledged before the handler runs.** Today `irq_asm.s` clears the request after the handlers, which is fine for the VBL. But a small blit can finish while the handler is still running, and its interrupt would get lost. The queue would hang.
* The handler checks the blitter busy flag first and returns if it is still set. This makes an extra interrupt harmless. It reads the flag twice, because the first read can be wrong on old chips (HRM p. 186).
* **Small blits:** the interrupt itself costs more than a tiny blit, and every plane needs one. So the handler doesn't leave after it has started a blit of at most 32 words (about 25 us). It prepares the next one in the meantime and waits for the blitter if necessary. This is only done on a 68020 and 68030. Interrupts are so cheap on a 68040 and 68060 that it is better to run other code while the blitter is busy. The number of blits per interrupt is limited, so that other interrupts aren't delayed for too long.
* "Blitter nasty" stays off, so the CPU always gets its share of the bus.

### Overlapping copies

The order of the words in a row (ascending or descending mode) and the order of the rows (top down or bottom up) are independent of each other, because the modulo may be negative. `libgd` picks them separately:

* If the rectangle moves up or down, then the order of the rows is given: top down if it moves up and bottom up if it moves down. The order of the words is free.
* If it only moves to the left or right, then the order of the words is given: ascending if it moves to the left and descending if it moves to the right. The order of the rows is free.

Sometimes the bits have to be shifted against the direction of the copy. Then the blitter has to process one more word, which may lie right before the first or after the last word of a plane. It is written back unchanged. So image memory gets one spare word at both ends, and the bounds check allows for it.

The blitter is a pipeline: it reads the first word of a row before it has written the last word of the previous row. The extra word may be that last word, and then the blitter would write back its old value. So the free order is chosen such that the extra word is always processed before the row that it belongs to.

The mask is not shifted if there is no extra word. With an extra word, it describes the source and is shifted together with it. This needs a source that spans one word more than the destination. If it doesn't, `libgd` splits the rectangle into two blits.

## Images

* **Lookup:** the linked list becomes a table with 64 slots. The id contains the slot and a counter. So a lookup is a single array access without any collisions, and a stale id of a destroyed image isn't mistaken for a new one. `GD_FRONT_BUFFER` keeps its id 1. The size limits how many images can exist at the same time (`EMFILE` after that), not how many sprites or tiles: those should share a few big images. It is a constant and easy to change.
* **References:** an image is freed when nobody refers to it anymore. References are held by

  | Owner | From | Until |
  |---|---|---|
  | the image table, on behalf of the application | `GDC_CREATE_IMAGE` | `GDC_DESTROY_IMAGE` |
  | a command buffer | submit | retirement |
  | a sprite | retirement of the command buffer that has bound it | another image was bound, or the sprite was released |
  | a Copper program | it was compiled | it was replaced |

* **Destroying an image** takes it out of the table and gives up the table's reference. The id is invalid from then on, but commands that have already been submitted still execute correctly. A sprite continues to show the image until another image is bound or the sprite is released. `gdCmdBindSpriteImage()` with a NULL image removes it.
* **One reference count is enough.** A second one for user space isn't needed, because user space never touches the count. All it can do is to give up the one reference of the table, and only once: the second attempt doesn't find the id anymore.
* **Interrupt handlers never touch the count.** Only system calls and the gdc vcpu do, and they hold the gdc lock. So it stays a plain integer.
* **Mode changes:** the running Copper program holds a reference to the front buffer. A blit that was submitted before the change draws into the old front buffer, which still exists.
* **Low memory:** if an allocation fails while images are waiting to be freed, `gdCreateImage()` waits for them and tries once more. Otherwise a game could not free a big image and immediately allocate a new one.
* **Mapped images:** blits into a mapped image are allowed. The application has to synchronize with `gdWaitQueue()`. `consoled` needs this, because it always has the front buffer mapped.

## Effects on existing code

* **`consoled`** works in frames, see below.
* **Fatal error screen:** `gdcGetFrontBuffer()` stops the blitter first, so that a running blit can't draw over the message.
* **`gdcInit()`** sets the initial colors directly.

## Drawing in consoled

`consoled` separates the processing of the output from updating the screen. Characters and escape sequences are processed right away and only change the state: the cursor position, the colors, the bell. At the end of a frame it records what has changed and submits it. So there is at most one submit per queue and frame, no matter how many writes there were.

The update is submitted

* right away, if the last one was submitted at least one frame time ago. So the echo of a key press appears immediately.
* otherwise, one frame time after the last one. Until then `consoled` continues to read output, and uses this time as the timeout.

Since it never submits faster than the display runs, a small pool is enough and a blocking acquire is fine.

**In this project** this is done for the cursor and the colors (step 3). The CPU continues to draw the text.

**Later, in a project of its own: text and scrolling.** Two things have to be solved there:

* **Submitting once per frame doesn't remove the color glitches.** The planes get out of sync while the pixels are being copied, and a frame doesn't make the copy faster. The blitter needs at least 4.5 ms for a single plane of 640 x 200 pixels, so three planes don't fit into the vertical blank. `consoled` already scrolls one text line at a time with all its planes, so today the error is limited to the line that the beam is crossing. One big blit per plane would make it worse. Real solutions are double buffering (no glitches at all, twice the memory) or interleaved planes: the rows of all planes alternate in memory, a copy of all planes is a single blit, and at most one pixel row is out of sync.
* **One blit per glyph is probably slower than the CPU.** A glyph is only 8 bytes per plane, and a blit has the cost of recording, pre-flight and interrupt. A better fit may be a grid of character cells in `consoled`: output only changes the grid, and at the end of the frame only the lines that are different are drawn. If 10 lines scroll by in one frame, the screen is scrolled once and not 10 times. This needs about 8 KB for 80 x 25 characters.

## Steps

Every step leaves a working system, and is built, tested and committed separately.

1. **Commands and cleanup.** New command header, unknown commands are skipped. Mapping of sprite images and `gdWritePixels()`. Remove the transfer queue, `gdCmdWritePixels()` and the CPU version of clear pixels. `consoled` uploads its cursor with `gdWritePixels()`.
   *Test:* console and cursor, `libgd` tests.
2. **Image table, pools and pre-flight.** Image table with reference counts. Create, destroy, acquire, release, submit with pre-flight. Commands are still executed inside of submit and the buffer is retired right away. `consoled` uses a pool.
   *Test:* blocking and non-blocking acquire, on demand and preallocated pools, Ctrl-C while blocked, process exit without cleanup, stale image ids, broken command sizes.
3. **VBL queue.** Execution in the VBL interrupt with in-place edits, retirement by the gdc vcpu, `gdCmdClut()`, `gdWaitQueue()`, `gdDrainQueue()`, new close order. Remove `gdClut()`, the sprite change table and the editable Copper programs. `consoled` updates the cursor and the colors once per frame.
   *Test:* mouse and text cursor, colors, bell, reverse screen, fast console output, sprites and colors changed in the same frame, mode changes, interlaced display, light pen. Destroy an image right after submitting, drain, exit and crash with a full queue.
4. **Graphics queue.** Blitter interrupt, `gdCmdFillRect()`, `gdCmdCopyRect()`.
   *Test:* a program that compares blits with the same operation done by the CPU, for all alignments, directions, overlaps and edges of the image. Destroy images and exit in the middle of a queue.
5. **Tuning.** Measure first, then move the blitter handler and the frequent VBL commands to assembler.
   First numbers from `libgd_tests blit_screen` (C version, 3 planes, one blit per plane):

   | | A1200 | A3000 | A4000T |
   |---|---|---|---|
   | clear screen | 21.7 ms | 21.7 ms | 19.2 ms |
   | 8 x 8 fill | 450 us | 233 us | about 50 us |
   | 100 x 50 fill | 1000 us | 916 us | 833 us |
   | scroll screen | 44.3 ms | 44.3 ms | 39.7 ms |

   Big blits barely depend on the CPU, so the blitter itself is the limit. Small blits depend almost only on the CPU: recording, pre-flight and interrupts.

   So the biggest win is to take fewer interrupts and not only to make the handler faster:
   * The blitter handler is in assembler now (`gdc_blit_asm.s`) and stays in the handler for small blits. An 8 x 8 fill of 3 planes used to take 3 interrupts. Now about 4 of them are done with a single one.
   * `blit_screen` also measures the recording and the pre-flight on their own. This shows where the remaining time goes.
   * First result for the 8 x 8 fill: 320 us on the A1200 and 185 us on the A3000, but 58 us instead of 48 us on the A4000T. So the 68040 and 68060 don't wait for small blits anymore. Most of the rest is recording and submitting. These numbers include the `rand()` calls of the test, which are no longer part of the measured time.

   Numbers after that. Submitting includes the pre-flight, drawing is the rest:

   | | A1200 | A3000 | A4000T |
   |---|---|---|---|
   | 8 x 8 fill | 285 us | 160 us | 40 us |
   | - recording | 136 us | 70 us | 13 us |
   | - submitting | 100 us | 53 us | 10 us |
   | - drawing 3 planes | 49 us | 37 us | 17 us |
   | 16 x 16 copy, not aligned | 483 us | 313 us | 133 us |

   Recording and submitting were optimized after that, both still in C:
   * `gdCmdFillRect()` clips against one image instead of two, writes every field only once and calls no other function in the normal case.
   * The pre-flight looks an image up and retains it only if it isn't the same one as in the previous command.

   Final numbers:

   | | A1200 | A3000 | A4000T |
   |---|---|---|---|
   | 8 x 8 fill | 171 us | 108 us | 43 us |
   | - recording | 56 us | 30 us | 5 us |
   | - submitting | 65 us | 36 us | 8 us |
   | 16 x 16 copy, not aligned | 410 us | 296 us | 150 us |

   The A4000T is limited by the blitter now. Blitter speed varies by about 12 % from run to run on all machines (clear screen: 19.2 or 21.7 ms). The reason is not known.
   * The VBL commands stay in C. There are only a few of them per frame (the text cursor needs one or two), so faster code would not make a measurable difference.

The debug kernel has about 22 KB left in the ROM. I expect this to be enough, and I'll report the size after every step.

## Later

* Lines: horizontal, vertical and slanted, with a command of their own (`GD_OP_LINE`), because line mode uses the registers differently.
* Copies with a mask image (transparent blits for games). Channel A is free for it.
* Double buffering: a VBL command that switches the front buffer. The in-place edit of the Copper program makes this easy.
* A framebuffer that always uses interleaved planes, while offscreen images may stay as they are. To be decided together with the work on `consoled`. Copies between the two layouts need no special support in the application:
  * *CPU:* `gdMapImage()` returns an address for every plane and the distance between two rows. Both describe an interleaved image too. Only code that assumes that the rows of a plane are contiguous has to change, e.g. the fast paths for full lines in `consoled`.
  * *Blitter:* source and destination have their own modulos, so `gdCmdCopyRect()` works with any combination, one blit per plane. If both are interleaved, `libgd` can copy all planes with a single blit.
* Text and scrolling in `consoled`, see *Drawing in consoled*. Both this and the interleaved planes are planned in [ConsoleDrawingPlan.md](ConsoleDrawingPlan.md).
* AGA, as the next big project: 24 bit colors, 256 color entries, 8 planes, wider sprites.

## Decisions

Decided:

1. A real VBL queue that edits the running Copper program in place. The sprite tables are removed.
2. Blit commands contain image ids and offsets. Submit resolves and retains the images, the interrupt handlers don't look up anything.
3. Images are reference counted. A submitted command never refers to a dangling image.
4. Command buffers are allocated on demand, or all at once with `GD_POOL_PREALLOCATE`.
5. `gdWaitQueue()`, `gdReleaseCommandBuffer()` and `gdDrainQueue()`.
6. An image table in the kernel.
7. AGA comes after this project.
8. `consoled` updates the screen once per frame.
9. Interrupt handlers don't do any reference counting.
10. The retained image pointers are stored in the `cmdbuf` object of the kernel, and not in the commands.
11. A single command buffer may have a limit for the number of different images it refers to. Submit enforces it and fails with an error. The `libgd` comments document the limit.
