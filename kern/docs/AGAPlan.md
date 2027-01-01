# AGA Support: Design and Implementation Plan

**Status:** 2027-01-01. Done. All four steps are implemented and tested on an A1200, an A4000T and an A3000.

This plan adds support for the AGA chipset (Alice and Lisa: A1200, A4000) to the graphics driver (`gdc`, `AGADriver`) and `libgd`: faster bitplane DMA, 256 colors with 24 bits each, 8 bitplanes, HAM8 and 64 pixel wide sprites. It builds on [GraphicsPlan.md](GraphicsPlan.md).

## Principles

* One driver and one kernel API for OCS, ECS and AGA. An application asks what the hardware can do (`gdEnumDisplayModes()`, `gdGetClutInfo()`, `gdGetSpriteConstraints()`) and never has to ask for the chipset.
* The chipset is looked at when something is set up: a Copper program, an image, a list of modes. The code that runs for every command has as few chipset checks as possible.
* No mode switch for features that cost nothing. AGA machines always use the widest fetch.
* Nothing changes for OCS and ECS, except where the new way is simpler for everybody.

## What AGA changes

| | OCS/ECS | AGA |
|---|---|---|
| Bitplane fetch | 16 bits | 16, 32 or 64 bits (`FMODE`) |
| Bitplanes, 320 pixels | 6 | 8 |
| Bitplanes, 640 pixels | 4 | 8 |
| Colors | 32 with 12 bits | 256 with 24 bits |
| HAM | 6 planes | 6 and 8 planes |
| Sprite width | 16 | 16, 32 or 64, the same for all sprites |
| Blitter | | the same as in ECS |

**Most important for existing software:** the 64 bit fetch. It needs a quarter of the bus cycles for the same picture. Bus cycles per scanline (a line has 227):

| | 16 bit | 32 bit | 64 bit |
|---|---|---|---|
| 640 pixels, 3 planes (boot screen) | 120 | 60 | **30** |
| 640 pixels, 4 planes | 160 | 80 | **40** |
| 640 pixels, 8 planes | not possible | 160 | **80** |

The CPU and the blitter get these cycles back. Clearing a screen of 640 x 256 pixels with 3 planes took 19 to 22 ms before, and the blitter can't do it in less than 17.3 ms. `consoled` profits too, without any change.

## Detecting AGA

`sys_desc_t.chipset_version` already holds the version of Agnus/Alice. `AGNUS_8374_rev2` and `AGNUS_8374_rev3` are AGA. New function in `chipset.h`: `chipset_is_aga()`. `gdc` calls it once in its init function and keeps the result in `g_is_aga`.

All AGA machines have both Alice and Lisa, so there is no separate check for Lisa.

`chipset_reset()` also sets `FMODE` to 0, `BPLCON3` to `0x0c00` and `BPLCON4` to `0x0011`. These are the values after a hardware reset. OCS ignores the writes.

## Bitplane fetch

* `FMODE` = `0x000f` on AGA: 64 bits for bitplanes and for sprites. It is part of the Copper program. OCS/ECS programs don't contain the instruction.
* The fetch window depends on the fetch width. Values for our display windows (start at `0x81`):

| | 16 bit | 64 bit |
|---|---|---|
| 320 pixels | `$38` to `$d0` | `$38` to `$b8` |
| 640 pixels | `$3c` to `$d4` | `$38` to `$c8` |

* The DMA cycles of all 8 sprites are before `$34`. So no sprite is lost.
* The 16 bit values are the ones that the driver uses today. Both columns are calculated with the rules in the comments of the Linux frame buffer driver (`amifb.c`), which has a 64 bit mode too.

**Alignment.** The start of every plane, the bytes per row of a displayed image and the modulos must be multiples of 8:

* *Bytes per row:* 320 and 640 pixels are 40 and 80 bytes. Nothing to do. Offscreen images keep rows with a multiple of 2 bytes. Otherwise small images would need up to four times the memory. `libgd` doesn't change.
* *Start of a plane:* `kalloc()` only aligns to 4 bytes. `_alloc_mem()` allocates 8 bytes more (`PLANE_ALIGNMENT`) and rounds the start up. `IMAGE_GUARD_SIZE` stays. The distance between the planes is rounded up to 8 instead of 4 bytes.
* This is done on all machines and for all images. It costs a few bytes and saves a special case.

## Colors

### Who writes the colors

Today every Copper program contains all colors, and the VBL handler writes a new color twice: to the Copper program and to the hardware register. With 256 colors of 24 bits that would be 528 Copper instructions per field: 9 scanlines and 2 KB of chip memory, just to write the same values again in every frame.

**Proposal: remove the colors from the Copper program.** The color registers keep their values. So it is enough that the VBL handler writes a color once, when it changes. This is simpler on OCS and ECS too: `copper_prog_set_color()` and `loc.clut` go away, and `copper_prog_sync()` only has to take care of the sprites and the light pen.

* `BPLCON3` selects the color bank and the half of the color (`LOCT`) for the next write. So it must have a single owner: the VBL handler. **A Copper program must not write to `BPLCON3`.** Otherwise the Copper could change the bank while the handler is in the middle of writing colors.
* `gdcInit()` writes all colors once.
* The handler leaves `BPLCON3` with bank 0 and `LOCT` off.
* Price: a future Copper program that changes colors in the middle of the screen has to restore them on its own.

### Kernel command

`GD_OP_CLUT_RGB8` replaces `GD_OP_CLUT_RGB4`:

```c
// A color in the format of the color registers
typedef struct gd_clut_rgb8 {
    uint16_t    hi;     // 0x0RGB: upper 4 bits of every component
    uint16_t    lo;     // 0x0RGB: lower 4 bits of every component
} gd_clut_rgb8_t;
```

* `libgd` does the conversion, the kernel copies the words to the registers. Same split as today.
* OCS/ECS: the kernel ignores `lo`. `libgd` doesn't have to know the chipset.
* `gdCmdClut()` keeps its interface. It already takes 24 bit colors.
* The handler writes the `hi` words of a bank, then the `lo` words. That's 2 writes to `BPLCON3` per bank and not per color.
* `g_clut` has 256 entries. `g_clut_size` is 32 or 256 and becomes a `uint16_t`.
* `gdcGetClut()` copies the colors directly to the buffer of the caller and converts them there. A copy on the stack would be 1 KB.

### Time

256 colors are 528 register writes. Measured in step 2 with `libgd_tests clut_speed` (error: about +/- 0.17 ms): 1.56 ms on the A1200 and less than 0.35 ms on the A4000T. Colors have to be done before the display window opens in line 44 (2.8 ms). Sprites have to be done earlier, in line 20 (1.3 ms). Such a command uses up the whole budget of a frame (`VBL_BUDGET`), so the commands after it run in the next frame. The loop was simplified in step 3: 1.27 ms on the A1200.

## Display modes

New modes on AGA, for NTSC and PAL:

| | New formats |
|---|---|
| 320 x 200/256 | `INDEX6`, `INDEX7`, `INDEX8`, `HAM_8` |
| 640 x 200/256 and 640 x 400/512 | `INDEX5` to `INDEX8`, `EHB_6`, `HAM_6`, `HAM_8` |

* The table `g_video_conf` has an entry per combination of size and format, and the geometry is repeated in all of them. It would have grown from 18 to 54 entries. **Instead:** 6 entries, one per geometry, each with two masks of pixel formats: one for OCS/ECS and one for AGA. This is smaller than today's table. `gdcEnumDisplayModes()` walks over the bits. The modes of a geometry are sorted by the number of the format.
* `_gdGetMatchingVideoConfig()` then no longer implies the format. The Copper compiler takes it from the front buffer, as it already does for HAM.
* New pixel format `GD_RGB_HAM_8`. The modify bits are in planes 0 and 1, the value is in planes 2 to 7. This differs from HAM6, where they are in the two highest planes.
* `BPLCON0`: 8 planes are `BPU3` with the other three plane bits set to 0.
* `BPLCON2`: 6 planes mean EHB unless `KILLEHB` is set. Needed for `INDEX6`.
* `BPLCON4` = `0x0011`: sprites use the colors 16 to 31 as before. Part of the AGA Copper program.
* An 8 plane screen needs a lot of chip memory: 125 KB for 640 x 200 and 320 KB for 640 x 512. The boot screen stays at 3 planes.

Sprites share the colors 16 to 31 with the picture, as in the 32 color modes today. `consoled` isn't affected, because it uses 3 planes.

## Switching the display mode

`consoled` has the framebuffer mapped all the time, and `gdDisplayMode()` fails with `EBUSY` in this case. So `consoled` has to do the switch. The VT100 emulator supports a Serena specific control sequence:

| Sequence | |
|---|---|
| `CSI = Pw ; Ph ; Pf z` | Switches to the display mode with `Pw` x `Ph` pixels and the pixel format `Pf` (the number of a `GD_COLOR_xxx` or `GD_RGB_xxx` format, e.g. 3 for 8 colors) |
| `CSI = z` | Switches back to the mode that `consoled` has started with |

* ECMA-48 reserves `=` as the first parameter byte and `z` as the final byte for private use.
* The screen is cleared, the margins and tab stops are reset, and the cursor moves to the home position. The size of the terminal changes, so `tty_bounds()` returns the new one.
* The sequence is ignored if the mode doesn't exist, if there isn't enough memory, or if another process has the framebuffer mapped.
* There is no answer. A program that needs to know calls `gdGetDisplayInfo()`.
* Text is not readable with HAM8, because the modify bits are in the planes 0 and 1.
* `consoled` tells the terminal about the new size once the new screen is ready. The terminal then sends `PROC_EVT_TTY_SIZE` to the foreground process group. A program in the background has to check the size when it returns to the foreground.

The command `display` lists the modes and selects one with this sequence. It asks the terminal for its status after that. The answer comes when the switch is done.

### Later: games and the window server

The framebuffer, the CLUT and the sprites belong to the window server. `consoled` plays this role for now. Offscreen images and blits between them are always available to every application.

An application that wants the whole screen, like a game, asks the window server for it. The model is similar to the Interceptor framework of NeXTSTEP:

1. The application asks the window server for permission.
2. The window server makes sure that the framebuffer is cleared. So an application is not able to read what was on the screen without the user noticing.
3. The window server tells the driver that this process is now allowed to use the framebuffer, the CLUT and the sprites in its commands.

Until then there is no access control, and tests and applications take shortcuts.

## Sprites

The fetch width applies to all sprites at the same time, and it also determines the layout of the sprite data:

| | 16 bit | 64 bit |
|---|---|---|
| Control words | word 0 and 1 | word 0 and 4 |
| First row | word 2 | word 8 |
| A row | 2 x 1 word | 2 x 4 words |

An image that was made for one width can't be shown with another one. So we'd have a problem if an application wanted wide sprites while the mouse pointer is 16 pixels wide.

**Always 64 on AGA.** A sprite uses the same number of bus cycles per scanline at all widths, so this costs nothing but memory. An image may have any width from 1 to 64. The pixels to the right of it are transparent. The mouse pointer and the text cursor work without a change.

* `_gdcCreateImage()` lays out a `GD_RGB_SPRITE_2` image for the chipset and clears it, because `gdWritePixels()` only writes the visible part of a row. It fails with `EINVAL` if the image is wider than the hardware allows.
* `_gdcGetImageData()` already returns an address per plane and the distance between two rows. `gdMapImage()` and `gdWritePixels()` therefore need no change.
* The control words and the end marker have the size of a row. So the code only needs the bytes per row (2 or 8) and no check for the chipset.
* `_update_sprite_ctl()` writes the two control words separately, because they are no longer next to each other.
* The empty sprite (`g_null_sprite_data`) is an ordinary sprite image.
* `gdGetSpriteConstraints()`: `minWidth` is 1 and `maxWidth` is 16 or 64. The pre-flight doesn't have to check the width, because there are no images that are too wide.
* A 16 x 16 pointer needs 288 bytes instead of 72.

### Sprite resolution

Added after the project. On AGA all sprites have the same horizontal resolution as the display (`SPRES` in `BPLCON3`). On OCS/ECS they always have 320 pixels per line.

* `SPRES` applies to all sprites at the same time. So the mouse pointer, the text cursor and the sprites of applications always change together. The VBL handler sets it when it switches to the Copper program of a new display mode, because only the handler writes to `BPLCON3`.
* `SPRxCTL` has two more bits for the horizontal position: bit 4 (half of a 320 pixel) and bit 3 (a quarter). `_calc_sprite_ctl()` calculates the position in quarters.
* `gdGetSpriteConstraints()` and `HID_CMD_GET_CURSOR_CONSTRAINTS` return the size of a sprite pixel in the current display mode: `xShift` is 0 on AGA. An existing image isn't changed by a mode switch. It becomes narrower or wider.
* The vertical resolution doesn't change: a sprite line is two lines high on an interlaced display.

## Effects on existing code

| Where | What |
|---|---|
| `chipset.h`, `chipset.i`, `chipset.c`, `reset_asm.s` | bits of `FMODE`, `BPLCON3`, `BPLCON4`; `chipset_is_aga()`; reset values |
| `video_conf.c` | new mode table |
| `copper_prog.c` | fetch window, `FMODE`, `BPLCON0/2/4`; no colors anymore |
| `gdc_vbl.c` | writes colors with banks, sprite control words |
| `gdc_display.c` | `g_clut`, `gdcGetClut()`, `gdcGetClutInfo()`, modes |
| `gdc_image.c`, `gdc_sprite.c` | alignment, sprite layout, constraints |
| `gd_types.h`, `libgd` | `GD_OP_CLUT_RGB8`, `GD_RGB_HAM_8` |
| `gdc_blit.c`, `gdc_blit_asm.s` | nothing. Up to 8 planes are already supported |
| `consoled` | control sequence that switches the display mode |
| Kernel console | nothing |

The debug kernel has 18 KB left in the ROM. I expect this project to need 1 to 2 KB.

## Steps

Every step can be tested on its own. OCS/ECS must still work after every step (A3000).

1. **Fetch.** Detection, reset values, alignment, `FMODE`, fetch window. The sprite bits of `FMODE` stay 0 until step 4. *Test:* the screen looks the same in all existing modes including interlace; mouse pointer and text cursor; `blit_screen` and `ctest speed` before and after.
2. **Colors.** No colors in the Copper program, 256 colors, `GD_OP_CLUT_RGB8`. *Test:* `gdGetClut()` returns what was set, on AGA with all 24 bits; a gradient that is visibly smoother on AGA; no color glitches during a mode switch; time of a 256 color change.
3. **Display modes.** Mode table, 5 to 8 planes, `GD_RGB_HAM_8`. *Test:* a test program that shows every mode of the machine with a picture that uses all colors; blits with 8 planes; `INDEX6` versus `EHB_6`.
4. **Sprites.** 64 pixel fetch and layout. *Test:* sprites with the widths 1, 16, 33 and 64; all 8 sprites at the same time in 640 x 200 with 8 planes; pointer and cursor; a width of 65 (or 17 on OCS/ECS) is rejected.

Results of step 1 (PAL, 640 x 256, 3 planes). The A3000 hasn't changed:

| | A1200 before | A1200 | A4000T before | A4000T |
|---|---|---|---|---|
| Clear screen | 19.2 ms | 17.5 ms | 21.7 ms | 17.5 ms |
| Scroll screen | 40.0 ms | 35.7 ms | 44.0 ms | 35.3 ms |
| 100 x 50 fill | 900 us | 816 us | 916 us | 750 us |
| 16 x 16 copy | 410 us | 400 us | 150 us | 116 us |
| 8 x 8 fill | 171 us | 168 us | 43 us | 35 us |

The clear now runs at the full speed of the blitter.

The steps 1 and 2 are the most valuable ones for the system as it is today.

## Later

Most of this is planned in [GraphicsFeaturesPlan.md](GraphicsFeaturesPlan.md).

* Sprite colors outside of 16 to 31 (`ESPRM`, `OSPRM`), e.g. 240 to 255 on a 256 color screen.
* Attached sprites with 15 colors. Not specific to AGA.
* 1280 pixel modes, and 31 kHz modes for VGA monitors. The latter need other sync timings (`BEAMCON0`) and a way to select the monitor type.
* `BPLAM` in `BPLCON4`: exchanges the colors of the whole screen with a single write.
* Interleaved planes. Nothing here stands in the way: the rows of an interleaved 640 pixel image are still a multiple of 8 bytes. See [ConsoleDrawingPlan.md](ConsoleDrawingPlan.md).

## Facts from the Commodore specifications

Looked up in the Alice and Lisa specifications:

* `BPLCON4`: bits 7 to 4 are `ESPRM7` to `ESPRM4`, bits 3 to 0 are `OSPRM7` to `OSPRM4`. The value after a reset is `0x0011`.
* Colors: a write with `LOCT` = 0 also sets the lower 4 bits of every component. So the upper bits have to be written first. Old software gets the full range this way (`0xf` becomes `0xff`).
* `SPRxPOS` bits 7 to 0 are `SH10` to `SH3`. `SPRxCTL`: bit 0 is `SH2` (140 ns), bit 4 is `SH1` (70 ns) and bit 3 is `SH0` (35 ns).
* The Alice specification lists `$38` and `$d0` as the normal values of `DDFSTRT` and `DDFSTOP`. It says nothing about the wider fetches.

The specifications only describe the data of 16 pixel wide sprites. The position of the control words in a 64 bit sprite comes from the Linux driver, and *HowToCode* describes it the same way (two control words of 64 bits each).

WinUAE is fine for testing the picture. Speed has to be measured on real machines.

## Decisions

Decided:

1. Colors are removed from the Copper program, and only the VBL handler writes to `BPLCON3`.
2. Sprites always use the 64 pixel layout on AGA.
3. `GD_OP_CLUT_RGB8` replaces `GD_OP_CLUT_RGB4` instead of being added to it.
4. One mode table entry per geometry, with masks of pixel formats.
5. The boot screen stays at 3 planes.
6. Not part of this project: 640 pixel sprites (added later, see *Sprite resolution*), 1280 pixel and 31 kHz modes.
