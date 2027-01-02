# Booting from Disk: Design and Implementation Plan

**Status:** 2027-01-01. The steps 1 to 4 are done and tested. Step 5 works with a DD disk on all tested machines, and with an HD disk on an A3000 with Kickstart 2.04. Other versions of Kickstart do not boot the HD disk, see the open questions.

Today the kernel is a 256 KB ROM that replaces Kickstart. This plan moves the kernel to the boot disk: Kickstart loads a boot block from the disk, the boot block loads the kernel and the kernel takes over the machine.

## Goals

* One disk with the kernel, `systemd`, `consoled`, `login`, the shell, the commands, `snake` and the demo scripts.
* The disk has a standard Amiga boot block. Put it in a drive, turn the machine on, and Serena boots.
* The first goal is a **DD disk** (880 KB) with a release build. HD disks use the same code.
* Nothing in the design is specific to floppy disks, so that booting from a hard disk partition is possible later.
* The ROM kernel can still be built. Code that only it needs is guarded by `BOOT_FROM_ROM`.

Not part of this plan: a hard disk driver, placing the kernel in Zorro RAM.

## Principles

* **Kickstart is our firmware.** It plays the role of a PC BIOS or EFI: it has tested the RAM and configured the Zorro boards. We take this information from Kickstart and don't detect it again.
* **The kernel starts in a defined raw state.** Everything that Kickstart may have turned on is turned off in one place, before the first line of C code runs.
* **The boot block is small and dumb.** It loads the kernel and jumps to it. Everything else belongs to the kernel, where there is enough room and where it always matches the version of the kernel.

## Overview

| Step | What | State |
|---|---|---|
| 1 | SerenaFS v0.3: boot area at the start of every volume | done and tested |
| 2 | Relocatable kernel image, `BOOT_FROM_ROM` | done and tested |
| 3 | Boot block that Kickstart accepts, `diskimage format --boot-block` | done and tested |
| 4 | Contiguous files, `diskimage push --boot-file` | done and tested |
| 5 | Boot info, kernel entry code, first boot from disk | works, HD disk with Kickstart 3.1 open |
| 6 | Boot disk contents, separate disk for the tests | open |

The boot disk works with both kernels: Kickstart loads the kernel from the disk, and the ROM kernel ignores it.

## The boot sequence

1. Kickstart reads the first 1024 bytes of the disk, checks the signature and the checksum and calls the code at offset 12.
2. The **boot block** checks that the CPU is at least a 68020, allocates memory, loads the kernel file with a single read and jumps to the start of the kernel.
3. The **kernel entry code** collects the boot info while Exec still works.
4. It takes over the machine: supervisor mode, interrupts off, caches off, MMU off.
5. It relocates the kernel for its final address, moves it there, points `VBR` to the vector table in the kernel and jumps to `_Reset`.
6. `_Reset` and `OnBoot()` continue as before, but use the boot info.

## 1. SerenaFS volume layout

Kickstart expects the boot block in the blocks 0 and 1. SerenaFS stores its volume header in block 0 today.

| Block | Content |
|---|---|
| 0 - 1 | boot area |
| 2 | volume header |
| 3 ... | allocation bitmap |
| | root directory inode, root directory, files |

* **Every** volume has a boot area, bootable or not. It costs 1 KB. There is only one layout, and every volume can be made bootable later without formatting it again.
* All block addresses stay relative to the start of the volume. So a partition works like a disk: it starts with its own boot area.
* A non-bootable volume has a boot area that is all zeros. Formatting always writes the boot area, also a quick format. Otherwise an old boot block would survive.
* The version becomes v0.3. Older disks are rejected with `ENOFS` and have to be formatted again.

Changes:

* `kpi/sefs_format.h`: `kSFSVolume_HeaderBno` = 2, `kSFSVolume_MinBlockCount` = 6, version and comments.
* `SfsAllocator.c`: `SfsAllocator_IsDataLba()` rejects everything up to and including the header block and not just the header block itself.
* `SerenaFS.c`: accepts v0.3 only.
* Both copies of `sefs_init.c`: write the boot area, the addresses of the bitmap and the root directory, mark the boot area as allocated. The blocks still have to be written in ascending order because `disk format` depends on it.

An LBA of 0 in a block map still means "no block", because block 0 is never a data block.

## 2. Relocatable kernel

* The disk kernel is linked like an application: GemDOS format, `-bataritos`, based at address 0, with relocation information. Text, data and bss are one contiguous block.
* The new linker script `m68k-amiga-kern-disk.ld` keeps the order of the ROM script and its symbols. The entry code comes first and the vector table follows. `__class` and `__eclass` stay around the class section.
* The ROM kernel keeps `-brawbin1`, its linker script and `makerom`.
* Both kernels are built from the same sources: target `kernel` (file `kernel`) is the disk kernel and target `kernel_rom` (file `kernel.bin`) the ROM kernel. Only the latter is compiled with `BOOT_FROM_ROM`.
* The relocation information is small, about 2.6 KB. Release build: text 199,720, data 1,492, bss 11,772 bytes, file 203,877 bytes.
* `OnBoot()` only copies the data segment from ROM to RAM with `BOOT_FROM_ROM`. Both kernels clear the bss.
* **Memory:** the kernel needs about 200 KB more RAM because the text segment is no longer in ROM. In return the 256 KB limit is gone, which the debug kernel has almost reached.

Nothing in the data or bss segment may be used for DMA, because these segments can be in fast RAM now. They are always in chip RAM in the ROM kernel. Checked: the disk buffer, the Copper programs, the bitplanes and the sprites are all allocated as unified memory.

### BOOT_FROM_ROM

Guarded, since the disk kernel gets the information from Kickstart. None of this is used after boot:

| Code | File |
|---|---|
| RAM sizing, alias check | `sys_desc.c` |
| `cpu_verify_ram_4b()` | `cpu_asm.s` |
| Ramsey setup | `sys_desc.c`, `ramsey390541.c` |
| Zorro autoconfig: probing, address assignment, shut up, auto sizing | `ZorroBus.c` |
| Boot image search, `auto_discover_boot_rd()` | `AmiExpert.c`, `boot_rd.c` |
| Floppy icon, waiting for a boot disk | `boot_fs.c` |

Kept in both kernels: CPU and FPU detection, Agnus and Ramsey version, chip RAM DMA limit, 68060 setup, Gary setup. These only read registers or belong to the raw state.

## 3. Boot block

Lives in `kern/bootblock/bootblock.s` and is assembled with `vasm` as a raw binary of at most 1024 bytes. It is not embedded in `diskimage`, because the host tools are built before the OS and without the VBCC tool chain.

| Offset | Content |
|---|---|
| 0 | `DOS\0` |
| 4 | checksum |
| 8 | root block (unused) |
| 12 | branch to the code |
| 16 | boot record: signature, version, kernel offset in bytes, kernel size in bytes |
| 32 | code |

* The code is position-independent. `A6` is ExecBase and `A1` is the I/O request that Kickstart has used to read the boot block.
* It uses **this I/O request** to load the kernel and never opens `trackdisk.device`. That way the same code is expected to work with a hard disk driver.
* The kernel offset is relative to the start of the device and not to the volume. They are the same for a floppy disk. For a partition, the tool that installs the boot block adds the start of the partition.
* The load buffer is chip RAM because old versions of `trackdisk.device` can only read into chip RAM.
* Only Exec functions that exist since Kickstart 1.2 are used. So no `MEMF_REVERSE` and no `CacheControl()`. The only exception is `CacheClearU()`, which is called if Exec is V37 or newer. It makes sure that a CPU with a copyback cache sees the loaded code.
* The CPU check uses `AttnFlags`, before anything that a 68000 can't execute.
* **Errors** stop the machine and set the screen to a color: yellow = CPU too old, green = not enough chip RAM, red = read error, blue = no kernel on the disk.
* The boot record is declared in `machine/amiga/bootblock.h`. Its kernel size is 0 as long as there is no kernel on the disk.
* **Kernel entry:** the boot block jumps to the first byte of the text segment, 28 bytes into the kernel file. `A0` is the start of the file in memory, `A1` the I/O request and `A6` ExecBase. The drive motor is still on.

### diskimage

* `format --boot-block <file>`: writes the file to the boot area and calculates the checksum. Without this option the boot area is all zeros.
* `push --boot-file <kernel> <path>`: stores the file contiguously, writes its location and size to the boot record and recalculates the checksum. Fails if the disk has no boot block with a valid boot record. An existing file is replaced. Takes a single file.
* The boot disk has the kernel at `/System/kernel`. It is copied first, as long as there is a big enough run of free blocks.

## 4. Contiguous files

A new file system operation that allocates blocks for a file before it is written:

    fd_preallocate(int fd, off_t size, int flags)       // FD_ALLOC_CONTIGUOUS

* With `FD_ALLOC_CONTIGUOUS` all data blocks form one run, or the call fails and nothing is allocated. The file must not have any data blocks yet.
* The indirect blocks are allocated outside of the run. The kernel has more than 400 blocks and needs the single and the double indirect level.
* **The file size doesn't change.** The allocated blocks are cleared. Growing a file relies on the fact that missing blocks read as zeros, and old data from the disk would show up otherwise.
* `SfsAllocator_AllocateRun()` finds and allocates a run of free blocks. `SfsFile_AllocateContiguous()` assigns it to a file. The interface for the rest of the kernel is the new `Inode` method `preallocate()`.
* Writing needs no change. It already uses blocks that exist.

This plan only adds the file system part and uses it in `diskimage`. The system call and the libc function follow later.

## 5. Kernel entry

The entry code is in `kickstart_asm.s`. It is position-independent and isn't part of the ROM kernel.

### Boot info

The entry code stores the boot info (`g_ks_info`, declared in `kickstart.h`) in the data segment of the kernel image, so that it moves together with the kernel. The assembly code only copies raw values. C code interprets them.

* **Memory:** attributes, lower and upper address of every entry in Exec's memory list (up to 16).
* **Zorro boards:** flags, address, size and the autoconfig data of every `ConfigDev` (up to 16, as today). `FindConfigDev()` of `expansion.library` returns them.

### Memory map

`sys_desc_init()` builds the memory descriptors from the boot info:

* The addresses in the memory list are not the real limits of the RAM. Exec excludes its own data at the start of a region, and may exclude its stack at the end. Serena owns all of it. So the limits of chip RAM and motherboard RAM are rounded outwards to 256 KB.
* RAM that belongs to a Zorro board is left out. `ZorroBus` and `ZRamDriver` add it later, as today.
* RAM that is neither on the motherboard nor on a Zorro board, for example on a CPU board, is used as Kickstart reports it.
* The descriptors are sorted by address. Chip RAM comes first.
* The boot services memory at the bottom of chip RAM and the kernel image are removed from the map.

`AmiExpert_getPhysicalMemorySize()` adds the size of the kernel image, because the descriptors don't include it.

### Zorro boards

`ZorroBus` creates its `ZorroDevice` objects from the boot info. Boards that Kickstart has shut up are ignored. The size of a RAM board that wants to be sized by the system comes from Exec's memory list.

### Where the kernel goes

To the end of the motherboard RAM region with the highest address: 32 bit RAM of the A3000/A4000 (`$07000000` - `$08000000`), then `$C00000` RAM, then chip RAM. The image is aligned to a page. The boot allocator continues below it. A region is only used if 64 KB are left for the boot allocator. The screen turns green if there is no suitable region.

### Raw state

In this order:

1. Supervisor mode
2. Interrupts off (CPU and `INTENA`), wait for the blitter, DMA off
3. Write the data cache back to memory, then turn all caches off. Today `cpu_enable_instruction_cache()` leaves the data cache of a 68020/68030 on if it was on, and the 68040/68060 path discards modified data. So this has to happen before.
4. MMU and transparent translation off. This is needed from the start, although Serena doesn't use the MMU yet: Kickstart or an accelerator card may have turned it on.

The entry code doesn't rely on `AttnFlags` here because old versions of Kickstart don't know the newer CPUs. It looks at the `CACR` bits to tell a 68040/68060 from a 68020/68030. A CPU without an MMU skips the MMU instructions with the help of a temporary exception handler.

`_Reset` then does the same as in ROM, except for the vector table. In ROM the CPU loads the stack pointer from the vector table. The entry code has to do this itself.

We assume that Kickstart has no I/O requests in progress and that all devices are quiet when it calls the boot block. It can't know what the boot code will do, and boot code that turns interrupts off right away has to work.

### Vector table

The disk kernel doesn't copy the vector table to address 0. `VBR` points to `_cpu_vector_table` in the kernel image instead. Every CPU that Serena supports has this register.

* The table is in fast RAM if the kernel is. An interrupt, exception or system call then reads its vector from there and doesn't have to wait for chip RAM. This saves one slow memory access each time.
* A stray write through a NULL pointer no longer destroys a vector.
* `CPU_VECTORS_BASE` refers to `_cpu_vector_table` in the disk kernel and is 0 in the ROM kernel. The relocation takes care of the actual address. The code never has to read `VBR`, which a 68000 can't do.
* These places use the address of the table: the 68060 vector in `reset_asm.s`, the CPU detection in `cpu_asm.s`, the FPU detection in `fpu_asm.s` and the division by zero in `cpu_unimpl_int_060.s`. Some of them have the addresses 16 and 44 hard coded and have to use `CPU_VECTORS_BASE`. The bus error handlers in `cpu_asm.s` already use `VBR`.
* `VBR` is set after the kernel was moved. Interrupts are off until then.
* The first 1 KB of chip RAM is cleared, so that a read through a NULL pointer returns 0. It isn't used otherwise.
* The ROM kernel still copies the table, because the CPU detection and the 68060 setup change vectors.

### Moving the kernel

* The image is relocated in place for its final address first. So the relocation information isn't moved.
* Then text and data are copied to the final address, starting at the end. Exec has `CopyMem()`, but it doesn't support overlapping memory, and the copy may overwrite Exec.
* The loop runs inside the loaded image and uses registers only. This is safe as long as the final address is above the entry code. The entry code checks this and stops with an error color if it isn't the case.

### Boot drive

The search in `boot_fs.c` stays: floppy drives in order of their boot priority, the first disk with a `systemd` wins. If there is none, the kernel stops with an error message. Kickstart's boot drive is not handed over for now.

## 6. Boot disk

Release build, in blocks of 512 bytes. Every file includes its inode and its indirect blocks. The kernel is the one of step 2, so without the entry code.

| | Blocks |
|---|---|
| Kernel (204 KB) | 404 |
| Commands, all 14 | 1295 |
| `snake` | 101 |
| Scripts, directories, file system | 32 |
| **Total** | **1832** |
| DD disk | 1760 |

This is 72 blocks (36 KB) too much. So `disk` (95 blocks) and `display` (80 blocks) move to the second disk. The boot disk then needs 1657 blocks and has 51 KB free.

* **Boot disk:** DD, release build. Kernel, `systemd`, `consoled`, `login`, shell, the remaining commands, `snake` and the demo scripts.
* **Second disk:** all tests, `hellodispatch`, `shell_tests.sh`, `disk` and `display`. HD, not bootable.
* A debug build doesn't fit on a DD disk: the kernel and the commands alone are about 1 MB. It gets an HD boot disk.
* The type of the boot disk is a CMake cache option. An HD boot disk has room for everything above, including `ctest`.

Until there are shared libraries, every new command adds at least 30 KB.

## Tests

| Configuration | What it tests |
|---|---|
| A1200, Kickstart 3.1, 2 MB chip RAM | kernel in chip RAM, load buffer and final address in the same region |
| A3000, Kickstart 2.04 and 3.1 | kernel in 32 bit RAM, SCSI hardware initialized by Kickstart |
| A4000 68040 and 68060, Kickstart 3.1 | caches, MMU |
| A3000 or A4000 with Zorro II and III RAM | boot info, memory map |
| A500/A2000 with 68020, Kickstart 1.2 and 1.3 | old Exec, `$C00000` RAM |
| A500 with 68000 | error color |

The DD disk works with all tested versions. The HD disk only works with Kickstart 2.04 (A3000) so far.

## Risks and open questions

* **HD disk.** Boots on an A3000 with Kickstart 2.04 (WinUAE). Kickstart 1.2, 1.3 and 3.1 (A1200, A4000, A4000T) stay on track 0 and stop with the alert `30010000` (not enough memory) before they run the boot block. This also happens with a disk that only has a boot block, so it doesn't depend on the contents of the disk. The cause is not known.
* **A3000 with enabled MMU and Kickstart 3.1** (WinUAE) hangs with a black screen before it reads the boot block. Kickstart 2.04 works. So this is not caused by Serena.
* **Softkicked A3000.** Kickstart is in 32 bit RAM and mapped with the MMU. It is expected to be missing in the memory list, which would only cost us this RAM.
* **Hard disk drivers.** Whether their I/O request addresses the whole device or the partition has to be verified before the boot block is used on a hard disk.

## Later

* System call and libc function for `fd_preallocate()`.
* Replacing or deleting the kernel file from within Serena. The boot record isn't updated, so the disk may no longer boot.
* Making a disk bootable with the `disk` command.
* Kernel in Zorro RAM.
* Hand over the boot drive.
* Hard disks: partitions, boot block installation.
