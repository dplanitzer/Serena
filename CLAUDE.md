# Serena OS

Serena is an operating system for vintage hardware like the Commodore Amiga. It requires at least a Motorola 68020 CPU. A 68881/68882 FPU is optional. It does not implement virtual memory yet (planned for the future); kernel/user separation is privilege-only, not address-space separation. The kernel is built around dispatch queues and virtual processors rather than classic threads, and is strongly object-oriented.

## Rules

- Always ask for permission before deleting any files or running any program, tool or compiled code (this includes `cmake` and `ninja`).
- Preserve the existing formatting and commenting style: indent with 4 spaces, start every new source file with the copyright notice shown below, and match the surrounding naming conventions.
- The copyright notice of a new `.c` or `.h` file looks like this. It starts in the first line of the file, uses the current year and is followed by exactly one empty line. Assembly files (`.s`, `.i`) use `;` instead of `//`. CMake files (`CMakeLists.txt`, `.cmake`, `.cmake.in`) use `#`. Never add it to third-party code (e.g. openlibm in `user/lib/libm`, `strtod`/`dtoa` in `user/lib/libc/src/ieeefp`) and never change or remove a third-party notice.

  ```
  // SPDX-License-Identifier: MIT
  //
  // Copyright (c) 2026 Dietmar Planitzer
  //
  ```

- All OS components (kernel, user space libraries, commands, demos) must be built with the VBCC tool chain (`vc`, `vasmm68k_mot`, `vlink`), found in the directory the `VBCC` environment variable points to. Never use MSVC, clang or gcc for OS code; those are only used to build the host tools in `tools/`.
- OS code is C99 (`-c99 -cpp-comments`) plus m68k assembly in Motorola syntax (`.s` files, vasm).

## Repository layout

- `kern/` – the kernel
  - `kern/h/kpi/` – kernel programming interface headers shared with user space (syscalls, file, process, hid, etc.). Exported in the SDK. These header files declare data types, structure, enums and defines that are shared between kernel and userspace. However they may not declare function prototypes. Neither for the kernel nor userspace. Function prototypes for userspace-callable functions have to be declared in the libc `h/serena` header files.
  - `kern/h/machine/` – machine/CPU specific headers (`m68k`, `amiga`). Exported in the SDK.
  - `kern/h/kern/` – kernel-internal headers.
  - `kern/bootblock/` – the boot block that loads the disk kernel (raw binary, 68000 code, installed with `diskimage format --boot-block`).
  - `kern/src/<package>/` – one directory per kernel subsystem: `boot`, `console`, `diskcache`, `driver` (incl. `disk`, `hid`, `hw/m68k-amiga/{floppy,graphics,hid,zorro}`), `evm` (event monitors), `filemanager`, `filesystem` (incl. `kernfs`, `serenafs`), `hal` (`hw/m68k`, `hw/m68k-amiga`), `handler`, `ipc`, `kei`, `kernlib`, `kobj`, `process`, `sched`, `security`, `syscall`, `terminal` (the `/tty` terminal multiplexer), `vm`.
  - `kern/src/console/` – the kernel console: output only, VT05 level, only used by the fatal error path and not published in `/dev`. Kernel `printf()` goes to a ring buffer (`/dev/klog`). The error messages of the system `systemd`, `consoled` and `login` go there too. The kernel halts with a fatal error if the system `systemd` terminates and shows the end of the log.
  - Drivers and pseudo devices are only published in `/dev` if they are useful for and should be accessible to user space. Kernel-only ones are not published.
  - `kern/src/kobj/` – the in-kernel object runtime (`open_class`, `final_class`, `class_func_defs`, ... macros in `Class.h`). Every kernel class needs a `class_ref()` entry in `kobj/AnyRefs.h`. Drivers and file systems are built on it.
  - `kern/src/syscall/` – syscall entry points (`sys_*.c`, `syscalls.c`).
- `user/lib/` – user space static libraries, each with `h/` (public headers), `src/` and `CMakeLists.txt`: `libc` (C99 libc + Serena extensions under `h/serena`, `h/ext`), `libm`, `libclap` (command line parsing), `libdispatch`, `libflowterm`, `libgd`, `libreadline`. Some have a `test/` folder that builds a test program (e.g. `ctest`, `dqtest`, `flowterm_test`).
  - libc's `CMakeLists.txt` also builds `libsc.a`, a kernel-safe subset of libc (string, stdlib, malloc, ext, arch) that is linked into the kernel. libc headers are on the kernel include path.
  - Header files named `__*.h` are OS-private and are stripped from the SDK.
- `user/cmd/` – command line programs: `shell` (the shell, see `user/cmd/shell/README.md`), `consoled` (user space console: draws a `/tty` terminal on the display and feeds it with key presses; started by `systemd` with the controller end of the terminal as stdin; `systemd` halts the machine if it keeps failing), `systemd` (two roles: the system `systemd` is started by the kernel, runs as root and starts and monitors `consoled` and `login`; `systemd --user=<uid>` manages a user session and starts the shell. `login` hands the terminal to the user, changes its own identity with `proc_setowner()` and then execs the user `systemd`. The session ends when that process exits: the system `systemd` takes the terminal back and then looks at the exit code: 0 = logout and 1 = the session has failed start `login` again, 2 = shutdown syncs the disks, tells the user that it is safe to turn off power and calls `host_shutdown()`, which only the system `systemd` is allowed to do. The shell requests a logout/shutdown by sending the process event `PROC_EVT_LOGOUT_REQUEST`/`PROC_EVT_SHUTDOWN_REQUEST` to the session leader), `disk`, `status`, and `bin/` (small single-file commands: copy, cpu, delete, display, login, makedir, rename, touch, type).
- `user/demo/` – demo programs (`hellodispatch`, `snake`; on the extras disk) and shell scripts (on the boot disk). Both demo programs are also SDK examples.
- `user/keymap/` – keymap source files.
- `tools/` – host build tools (see `tools/README.md`):
  - `makerom` – creates the 256KB Amiga ROM image from the kernel binary (and optionally a ROM disk image).
  - `diskimage` – creates/formats disk images (ADF DD/HD, `smg`) with SerenaFS and copies files into them. It compiles parts of the kernel sources (file manager, filesystem, serenafs, kobj, ...) natively for the host, so kernel changes in those areas can affect the host tool build too.
  - `libtool` – creates static libraries from object files.
  - `keymap` – compiles key map files (not used in the regular build).
  - `tools/etc/` – linker scripts (`m68k-amiga-kern.ld`, `m68k-amiga-kern-disk.ld`, `app.ld`) and VBCC config files (`m68k-{app,kern}-{windows,posix}.vcfg`).
- `cmake/` – CMake support for the OS build: the vbcc toolchain file (`toolchain-vbcc-m68k.cmake`; `VbccToolchain.cmake` is the part shared with the SDK), compile/link rules (`VbccRules.cmake`), the `VASM` assembler language, `vc-wrapper.cmake`, the helper functions (`SerenaFunctions.cmake`) and the SDK script (`MakeSdk.cmake`).
- `sdk/` – files that only exist in the SDK: `sdk/cmake/` (toolchain file and `serena_add_program/library/disk_image` functions for SDK users) and `sdk/example/` (CMake project files of the SDK examples; `build-sdk` combines them with the sources from `user/demo`). `sdk/README.md` is the README of the SDK; `build-sdk` copies it and the project's `LICENSE` file to the top level of the SDK. The SDK also ships copies of the vbcc/VASM files from `cmake/`, so those must not depend on the OS source tree.
- `build/` – build output: `build/tools` (host tools), `build/<config>/objs` (CMake/Ninja build tree, object files) and `build/<config>/product` (kernel, kernel.bin, Serena.rom, disk images, libs, cmds, demos, SDK) where `<config>` is `release` or `debug`.

## Building

1. Build the host tools first: in `tools/` run `cmake --preset release` and `cmake --build --preset release` (CMake + Ninja, `tools/CMakeLists.txt` and `tools/CMakePresets.json`; on Windows MSVC from a Developer Command Prompt, on macOS/Linux the system C compiler). Intermediate files go to `build/tools/release` (or `build/tools/debug`), executables go to `build/tools`. This build step is usually only needed once since the tool binaries are persistently stored in the `build/tools` folder. Rebuilding the build tools is only needed if the whole `build` folder is deleted.
2. Build the OS with CMake + Ninja in the project root: `cmake --preset release` (configure; needed once and to change a cache option, edited `CMakeLists.txt` files are picked up automatically) and `cmake --build --preset release`. Use the `debug` preset for a debug build. The `VBCC` environment variable must be set and `$VBCC/bin` must be on the `PATH`. This builds libsc/libc and the other libraries, the disk kernel (`kernel`), the ROM kernel (`kernel.bin`), the ROM (`Serena.rom`), all commands, demos and tests, and three disk images: `boot_disk.adf`, `extras_disk.adf` (`display` and the demo programs) and `tests_disk.adf` (the test programs; has to be mounted on `/Volumes/FD1`). They are 3.5" DD disks in a release build and 3.5" HD disks in a debug build.

All intermediate files for the OS go into `build/<config>/objs`. The final binaries, SDK and disk image files go into `build/<config>/product`. Header dependencies are tracked (vbcc `-deps` through `cmake/vc-wrapper.cmake`, vasm `-dependall`), so changed headers rebuild the objects that include them.

Build targets (`cmake --build --preset release --target <name>`):
- `all` (default), `build-rom`, `build-boot-dmg`, `build-extras-dmg`, `build-tests-dmg`, `build-all-libs`, `build-all-cmds`, `build-all-demos`, `build-sdk` (not part of `all`).
- One target per component, named like the component: `kernel` (disk kernel), `kernel_rom` (ROM kernel), `bootblock`, `libsc`, `libc`, `libm`, `libclap`, ..., `shell`, `systemd`, `copy`, ..., `snake`, `ctest`, ...
- `clean` (global, also removes the SDK), `clean-<component>` (e.g. `clean-kernel`, `clean-libc`, `clean-shell`), `clean-rom`, `clean-boot-disk`, `clean-extras-disk`, `clean-tests-disk`, `clean-sdk`.

Cache options (`cmake --preset release -D<option>=<value>`):
- `SERENA_TOOLS_DIR` – where the host tools are found (default `build/tools`).

Build structure: the root `CMakeLists.txt` adds every component with `add_subdirectory()` and defines the disk contents, the disk images, the ROM and the SDK. Components are declared with the functions in `cmake/SerenaFunctions.cmake`:
- `serena_add_library(<name> ...)` – a static library (made with `libtool`), part of `build-all-libs` and the SDK.
- `serena_add_kernel(<name> ...)` – a kernel binary. There are two: `kernel` is loaded from the boot disk (relocatable GemDOS executable) and `kernel_rom` runs from ROM. Both are built from the same sources; code that only the ROM kernel needs is guarded by `BOOT_FROM_ROM`. The disk kernel starts in `kern/src/hal/hw/m68k-amiga/kickstart_asm.s`, gets the memory regions and Zorro boards from Kickstart, and is stored as `/System/kernel` on the boot disk. See `kern/docs/BootPlan.md`.
- `serena_add_command(<name> ...)`, `serena_add_demo(<name> ...)`, `serena_add_test(<name> ...)` – user programs linked with `_cstart.o` and libc. They are put on a disk automatically: tests on the tests disk, everything else on the boot disk. The option `DISK BOOT|EXTRAS|TESTS|NONE` changes that. The DD boot disk is nearly full, so new programs usually belong on the extras disk.
- `serena_add_package(<owner> DIR <dir> ...)` – compiles all `.c` and `.s` files of a source directory (or an explicit `FILES` list) with the owner's flavor (kernel/libsc/user flags), include dirs, defines and options, and adds the objects to the owner. Object file order in the owner follows the order of the `serena_add_package()` calls.
- `serena_disk_makedir(<disk> ...)`, `serena_disk_push(<disk> ...)` – additional disk contents. `serena_add_disk_image(<disk> ...)` makes the disk image.

Source files are picked up with a `CONFIGURE_DEPENDS` glob, so adding a `.c`/`.s` file to an existing directory needs no CMake change. A new kernel package directory needs a `serena_add_package()` line in the loop in `kern/CMakeLists.txt`. A new library, command or demo needs its own `CMakeLists.txt` with one `serena_add_*()` call and an `add_subdirectory()` line in the root `CMakeLists.txt`.

Kernel code is compiled with `-D__KERNEL__=1`; all code is compiled with `-DMACHINE_AMIGA` and `-DTARGET_CPU_68020`. User programs link against `_cstart.o` and libc and use the `app.ld` linker script (Atari TOS/GemDOS executable format).

The linker script of the ROM kernel is `m68k-amiga-kern.ld` and the one of the disk kernel is `m68k-amiga-kern-disk.ld`. The VBCC C compiler configuration file for the kernel is `m68k-kern-posix.vcfg` if the kernel is built on a POSIX system and `m68k-kern-windows.vcfg` if it is built on Windows. The VBCC configuration file `m68k-app-posix.vcfg` is used if the apps and userspace libs are built on a POSIX system and `m68k-app-windows.vcfg` is used if those are built on Windows.

There is no automated test runner; tests are Serena programs (e.g. `user/lib/libc/test`) that are placed on the tests disk and run inside an Amiga emulator or on real hardware.
