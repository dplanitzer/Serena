# Interleaved Planes and Faster Text Output: Design and Implementation Plan

**Status:** 2027-01-01. Deferred. Nothing is implemented. The proposal was reviewed, and two parts of it have to be redesigned before the work starts: the image layout has to be optional, and the grid needs too much memory. See *Review*.

This plan changes the memory layout of images to interleaved planes, and makes the text output of `consoled` faster. It builds on [GraphicsPlan.md](GraphicsPlan.md) and [AGAPlan.md](AGAPlan.md), which left both topics open.

## Goals

* Text output that is limited by what the user can see: the screen is updated at most once per frame, and work that would be overwritten before the next frame isn't done at all.
* Copying or clearing an image with the blitter takes one blit and one interrupt instead of one per plane.
* The planes of the picture no longer get out of sync by more than one pixel row while it is copied.

## Review

### Why this is deferred

* **Memory.** `consoled` uses about 96 KB, and all user space programs of a freshly booted system use 504 KB. Every program is statically linked and has its own copy of e.g. `malloc` and `stdio`, which is at least 30 KB per program. The kernel still runs from ROM, but in the future it will be loaded from disk and then needs RAM too. 20 to 40 KB more for `consoled` is too much in this situation.
* **Other features change the design:**
  * a window server. `consoled` becomes one of its clients and no longer owns the screen
  * a scrollback buffer for `consoled`. This is more important than faster drawing, because older text can't be read at all today
  * smooth hardware scrolling for fullscreen displays, framebuffer overlays (playfields) and line drawing with the blitter

### Decided

1. **The existing pixel formats stay, with the layout that they have today.** An application may draw with the CPU and not have any code for interleaved planes. So interleaved planes are something that an application asks for, and never the only choice.
2. **The CPU draws the text** and scrolls. The blitter has little advantage on a 68020 and loses clearly on a 68060, especially with small blits. What remains is that it can move memory while the CPU does something else.
3. **Status reports don't wait** until the text is on the screen. An application has to expect some time between writing text and seeing it.

### To be redesigned

**Layout.** *Part 1* says that all images are interleaved. This is rejected. Open questions:

* How an application asks for it: with a flag when it creates an image or sets the display mode, or with pixel formats of their own. A flag avoids a second version of every format.
* `libgd` uses a single blit if both images are interleaved and have the same number of planes, and one blit per plane in all other cases. It has to know the layout of an image, so the driver has to report it.
* Whether `consoled` should ask for it at all. It gets nothing out of it except for less color fringing.

**Memory.** *Part 2* proposes two grids with 32 bits per cell. Ideas for something smaller:

* **One buffer for the scrollback and the screen.** The scrollback has to store the text anyway. The screen is simply the last lines of it. So the grid doesn't come on top of the scrollback.
* **No second grid.** The dirty columns of every line and the pending scroll are enough to know what has to be drawn. The price: text that is overwritten with the same text is drawn again, and a mistake in the bookkeeping stays visible on the screen.
* **Smaller cells.** There are fewer than 512 glyphs, so glyph and colors fit in 16 bits (9 + 3 + 3). Bold and underlined don't fit. They need a list of runs per line, or an additional byte per cell only in lines that use them.
* **Lines in the scrollback only store the characters that they have**, with one byte per ASCII character and a list of runs for the styles.

Estimates for 640 x 256:

| | Memory |
|---|---|
| Two grids, 32 bits per cell (as proposed) | 20 KB |
| One grid, 16 bits per cell | 5 KB |
| 500 lines of scrollback, 30 characters on average | about 17 KB |

### When to continue

Shared libraries (see the ELF topic) would free more memory than any of this costs. The scrollback buffer should be designed first or together with the grid, and the window server decides who draws on the screen.

The assembler drawing loops (step 5) don't depend on any of this. They need almost no memory and could be done at any time.

---

The rest of this document is the original proposal.

## Where the time goes today

Times of `consoled` from `flowterm_test speed`, 2026-12-24. They are older than the AGA fetch, so step 1 measures them again:

| | A1200 | A4000T |
|---|---|---|
| One page of text (80 columns, default colors) | 95 ms | 10 ms |
| Scroll the screen by one line, default colors | 7 ms | 0.7 ms |

The default text color is green (color 2) on black, so only one of the three planes is ever used. `consoled` keeps track of blank planes per text line (`line_planes`) and skips them. This is why scrolling takes 7 ms.

The blitter isn't a faster way to do this. `blit_screen` measures about 35 ms for 3 planes, but that test moves the picture by one pixel to the right, and this needs twice as many bus cycles as a vertical scroll. A vertical scroll should take about 17.5 ms for 3 planes, the same as clearing the screen. In comparison, and calculated from the numbers above:

| Scroll by one line, 640 x 256 | A1200 | A4000T |
|---|---|---|
| CPU, 1 plane used | 7 ms | 0.7 ms |
| CPU, 3 planes used | about 21 ms | about 2 ms |
| Blitter, 3 planes | about 17.5 ms | about 17.5 ms |

This leads to three conclusions:

1. **The CPU keeps drawing the text and scrolling.** The blitter is only slightly faster in the worst case on the slowest machine, and much slower everywhere else. Mixing both would also mean waiting for the blitter before every character.
2. **Interleaved planes don't make `consoled` faster on their own.** A text line of a single plane is contiguous today (640 bytes), and becomes 8 separate rows. A line that uses all planes becomes contiguous. Without any countermeasure, the default colors would get slower.
3. **The biggest win is to draw less.** When a program prints 200 lines, the user sees only a few of the pages in between, but `consoled` draws and scrolls all of them.

## Part 1: Interleaved planes

### Layout

The rows of all planes alternate. Example for 640 pixels and 3 planes:

| Offset | |
|---|---|
| 0 | row 0 of plane 0 |
| 80 | row 0 of plane 1 |
| 160 | row 0 of plane 2 |
| 240 | row 1 of plane 0 |

* `bytesPerRow` of `image_t` stays the size of a row of a single plane (80). A new field `stride` is the distance to the next row of the same plane (240). `plane[i]` = `plane[0]` + `i` * `bytesPerRow`.
* `gdMapImage()` already returns one address per plane and the distance between two rows. It returns the stride there. `gdWritePixels()` needs no change.
* There is no API to ask for the layout, and no flag to select it. Code that uses the mapping correctly works with both layouts.

**Proposal: all images with more than one plane are interleaved, not only the framebuffer.** The single blit for all planes only works if source and destination are both interleaved and have the same number of planes. A game copies from an offscreen image to the screen, so it would get nothing out of a special framebuffer. One layout also means one code path and no flag. It costs nothing: the planes already share one block of memory today. Sprite images keep their own layout.

### Display

Only the Copper program changes:

* `BPL1MOD` and `BPL2MOD`: `stride` minus the visible bytes of a row; twice the stride minus the visible bytes on an interlaced display.
* The bitplane pointers for the second field of an interlaced display start one `stride` further.

AGA with 64 bit fetches needs pointers and modulos that are a multiple of 8 bytes. A row has 40 or 80 bytes, so this is always true. The fetch and its timing don't change.

### Blitter

An interleaved image looks like an image with a single plane and `height` x `planes` rows. So one blit can process all planes, and the existing command is enough: `planeMask` is 1 and the height in `bltsize` is multiplied with the number of planes.

`libgd` decides:

| Command | One blit for all planes if | Otherwise |
|---|---|---|
| `gdCmdCopyRect()` | both images have the same number of planes | one blit per plane, as today |
| `gdCmdFillRect()` | all color bits are the same: color 0 or the last color | one blit per plane |
| `gdCmdClearPixels()` | always | |

* The blitter of the original chipset can do 1024 rows. 640 x 256 with 3 planes needs 768. Bigger blits are split into tiles, which `libgd` can do already: 640 x 256 with 8 planes needs two.
* `copy_tile()` and its rules for the order of rows and words stay valid. They treat the image as one with more rows.
* A blit takes as long as before, because it moves the same number of words. The savings are recording, pre-flight, and two out of three interrupts.

Kernel:

* `_is_valid_channel()` checks that a blit stays inside of a plane. Now it has to stay inside of the image: the end of the blit, for the last selected plane that exists, must not be beyond the end of the image. So a single blit may cover all planes, and a command can still never reach foreign memory.
* `gdc_blit_asm.s` doesn't change. It adds the offset to the address of every selected plane.

### Other code that assumes contiguous planes

| Code | Change |
|---|---|
| `_gdcClearPixels()` | a single `memset()` |
| `Console.c` (fatal error screen): `_clear_row()`, `_new_line()` | work on whole lines of all planes at once. They would write past the end of the framebuffer otherwise |
| `con_fill_cells()`, `con_copy_cells()` in `consoled` | the fast path for contiguous lines no longer applies to a single plane. Replaced in part 2 |
| `gd_blit_tests.c` | compares whole planes with `memcmp()`. Has to go row by row |
| Boot screen, mouse pointer, `gdWritePixels()` | none |

## Part 2: Text output in consoled

### A grid of character cells

`consoled` gets two grids with one cell per character:

* **wanted**: what should be on the screen. All output changes only this grid.
* **shown**: what is on the screen right now.

Once per frame, `con_update_display()` compares the two and draws the cells that are different. It already runs at most once per frame, for the cursor and the colors.

A cell has 32 bits: the offset of the glyph (16 bits), the two colors (3 bits each, with room for 8), bold and underlined. Reverse and hidden are resolved when the character is written. All fonts share the same glyphs, so the offset doesn't depend on the font. Two cells look the same if the 32 bits are the same.

| Screen | Characters | Both grids |
|---|---|---|
| 640 x 256 | 80 x 32 | 20 KB |
| 640 x 512 | 80 x 64 | 40 KB |

**Dirty lines.** Every line of the *wanted* grid remembers the first and last column that was written since the last update. Only these cells are compared.

### Scrolling

Both grids are accessed through a table of line pointers. Scrolling the *wanted* grid only moves pointers and erases the new lines.

The screen has to be scrolled too, because drawing a page takes much longer than scrolling it (95 ms versus 7 ms on the A1200):

* `consoled` remembers one pending scroll: the region and the number of lines. More scrolls of the same region are added to it.
* The update first scrolls the pixels and the *shown* grid, and then draws the differences. If all lines of the region have been scrolled out, nothing is copied.
* If a scroll of a different region comes in, the pending one is done right away and the new one is remembered.

Correctness never depends on the scrolling. The *shown* grid always describes what is on the screen, and the comparison finds everything that is different.

This replaces `con_count_upcoming_scrolls()` and the `is_plain_text` operation of the emulators, which look ahead in the output to combine scrolls. The grid does the same for all kinds of output and across several writes.

Inserting and deleting characters no longer copies pixels. It changes the cells, and the update draws the rest of the line.

### When to draw

* **Right away** if the last update was at least one frame ago, as today. So the echo of a key press isn't delayed.
* **Otherwise** at the end of the frame. Until then, `consoled` continues to read output.
* **On a slow machine an update may take longer than a frame.** The next update then waits at least as long as the last one took. So at least half of the time goes to the output of the program, and the update rate drops instead of the throughput.

The read buffer grows from 512 to 2048 bytes, the size of the output buffer of the terminal. This saves system calls.

**Status reports** (`CSI 5 n`, `CSI 6 n`) are answered when they are processed, which may be before the text is on the screen. Programs only need the state of the terminal. `flowterm_test speed` uses them to measure, so its numbers don't include the last update. Every test has to run long enough for this not to matter.

### Drawing loops

Three small functions that do the real work, in assembler:

| Function | |
|---|---|
| Draw a run of glyphs | 4 characters at a time with 32 bit writes instead of 8 bit writes. Single characters at both ends until the address is a multiple of 4. Normal and inverted |
| Copy rows | copies `n` rows with a given stride without a function call per row |
| Fill rows | the same for a constant value |

If all planes of a line are used, a line is contiguous and is copied as a whole.

`line_planes` stays as it is and describes the screen. So blank planes are still skipped.

### What doesn't change

* The emulators, except for the operation that is removed.
* Reverse screen and the visual bell only change colors. The text cursor is a sprite.
* A mode switch starts with a blank screen and two blank grids of the new size.

## Risks

* **Part 1 is slower for the console until part 2 is done.** Scrolling with the default colors gets one function call per pixel row. I estimate 2 ms more per scroll on the A1200.
* **Bugs in the grid leave wrong characters on the screen.** A debug build checks after every update that both grids are the same. The tests of the emulators (`flowterm_test`) show whether the grid itself is right.
* **Programs that draw on the front buffer** while `consoled` is running (tests) were never supported. The grid doesn't notice what they draw, so it isn't repaired until the screen is cleared. To keep this working for the tests, clearing the whole screen always erases all pixels, no matter what the *shown* grid says.
* **ROM:** the debug kernel has 17 KB left. Part 1 should need less than 1 KB. Part 2 doesn't change the kernel.

## Steps

Every step leaves a working system, and is built, tested and committed separately.

1. **Measure.** `flowterm_test speed` gets a test that prints many long lines, and `blit_screen` gets a vertical scroll. Run both on all machines.
2. **Interleaved images.** Kernel, `libgd` geometry, pre-flight, fatal error screen, tests. Still one blit per plane. *Test:* all display modes including interlaced and 8 planes; `libgd_tests all`; pre-flight tests for blits that end right at and right behind the end of the image; fatal error screen with scrolling; `consoled`.
3. **One blit for all planes.** `libgd` only. *Test:* the random blit tests with equal and different numbers of planes; images that need several tiles; `blit_screen` before and after.
4. **Grid.** Cells, dirty lines, pending scroll, update rule. Removes the look-ahead. *Test:* `flowterm_test`, shell line editing, `status`, `snake`, `type` of a long file, Ctrl-C during fast output, scroll regions, mode switch, all colors and styles.
5. **Drawing loops in assembler.** *Test:* the same as step 4, with runs that start and end at every column; `flowterm_test speed` on all machines.

The results of the measurements are added to this document after every step.

The grid comes before the assembler code because it determines which loops are needed.

## Later

* A scrollback buffer: lines that leave the *wanted* grid are kept instead of being reused.
* Keeping the text when the display mode changes, and repainting the screen after a program has used it (window server).
* Double buffering. Not needed for text, but for games.
* Data cache for programs and glyphs, see the separate topic.
