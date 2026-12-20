# Serena OS

Serena is an operating system for vintage hardware like the Commodore Amiga. It requires at least a Motorola 68020 CPU. A 68881/68882 FPU is optional. It does not implement virtual memory yet (planned for the future); kernel/user separation is privilege-only, not address-space separation. The kernel is built around dispatch queues and virtual processors rather than classic threads, and is strongly object-oriented.

## Rules

- Always ask for permission before deleting any files or running any program, tool or compiled code (this includes `make`).
- Preserve the existing formatting and commenting style: indent with 4 spaces, keep the `//` file header block (file name, component, "Created by ..." / copyright lines) at the top of new source files, and match the surrounding naming conventions.
- All OS components (kernel, user space libraries, commands, demos) must be built with the VBCC tool chain (`vc`, `vasmm68k_mot`, `vlink`), found in the directory the `VBCC` environment variable points to. Never use MSVC, clang or gcc for OS code; those are only used to build the host tools in `tools/`.
- OS code is C99 (`-c99 -cpp-comments`) plus m68k assembly in Motorola syntax (`.s` files, vasm).

## Repository layout

- `kern/` – the kernel
  - `kern/h/kpi/` – kernel programming interface headers shared with user space (syscalls, file, process, hid, etc.). Exported in the SDK. These header files declare data types, structure, enums and defines that are shared between kernel and userspace. However they may not declare function prototypes. Neither for the kernel nor userspace. Function prototypes for userspace-callable functions have to be declared in the libc `h/serena` header files.
  - `kern/h/machine/` – machine/CPU specific headers (`m68k`, `amiga`). Exported in the SDK.
  - `kern/h/kern/` – kernel-internal headers.
  - `kern/src/<package>/` – one directory per kernel subsystem: `boot`, `console`, `diskcache`, `driver` (incl. `disk`, `hid`, `hw/m68k-amiga/{floppy,graphics,hid,zorro}`), `filemanager`, `filesystem` (incl. `kernfs`, `serenafs`), `hal` (`hw/m68k`, `hw/m68k-amiga`), `handler`, `ipc`, `kdispatch`, `kei`, `kernlib`, `kobj`, `process`, `sched`, `security`, `syscall`, `vm`.
  - `kern/src/kobj/` – the in-kernel object runtime (`open_class`, `final_class`, `class_func_defs`, ... macros in `Class.h`). Every kernel class needs a `class_ref()` entry in `kobj/AnyRefs.h`. Drivers and file systems are built on it.
  - `kern/src/syscall/` – syscall entry points (`sys_*.c`, `syscalls.c`).
- `user/lib/` – user space static libraries, each with `h/` (public headers), `src/` and `project.mk`: `libc` (C99 libc + Serena extensions under `h/serena`, `h/ext`), `libm`, `libclap` (command line parsing), `libdispatch`, `libflowterm`, `libgd`, `libreadline`. Some have a `test/` folder that builds a test program (e.g. `ctest`, `dqtest`, `flowterm_test`).
  - libc's `project.mk` also builds `libsc.a`, a kernel-safe subset of libc (string, stdlib, malloc, ext, arch) that is linked into the kernel. libc headers are on the kernel include path.
  - Header files named `__*.h` are OS-private and are stripped from the SDK.
- `user/cmd/` – command line programs: `shell` (the shell, see `user/cmd/shell/README.md`), `systemd`, `disk`, `status`, and `bin/` (small single-file commands: copy, cpu, delete, login, makedir, rename, touch, type).
- `user/demo/` – demo programs (`hellodispatch`, `snake`) and shell scripts copied onto the boot disk.
- `user/keymap/` – keymap source files.
- `tools/` – host build tools (see `tools/README.md`):
  - `makerom` – creates the 256KB Amiga ROM image from the kernel binary (and optionally a ROM disk image).
  - `diskimage` – creates/formats disk images (ADF DD/HD, `smg`) with SerenaFS and copies files into them. It compiles parts of the kernel sources (file manager, filesystem, serenafs, kobj, ...) natively for the host, so kernel changes in those areas can affect the host tool build too.
  - `libtool` – creates static libraries from object files.
  - `keymap` – compiles key map files (not used in the regular build).
  - `tools/etc/` – linker scripts (`m68k-amiga-kern.ld`, `app.ld`) and VBCC config files (`m68k-{app,kern}-{windows,posix}.vcfg`).
- `build/` – build output: `build/tools` (host tools), `build/objs` (object files), `build/product` (kernel.bin, Serena.rom, boot disk, libs, cmds, demos, SDK).

## Building

1. Build the host tools first: in `tools/` run `cmake --preset release` and `cmake --build --preset release` (CMake + Ninja, `tools/CMakeLists.txt` and `tools/CMakePresets.json`; on Windows MSVC from a Developer Command Prompt, on macOS/Linux the system C compiler). Intermediate files go to `build/tools/release` (or `build/tools/debug`), executables go to `build/tools`. This build step is usually only needed once since the tool binaries are persistently stored in the `build/tools` folder. Rebuilding the build tools is only needed if the whole `build` folder is deleted.
2. Build the OS: run GNU make with the `all` target in the project root. This builds libsc/libc and the other libraries, the kernel (`build/product/kernel.bin`), the ROM (`build/product/Serena.rom`), all commands and demos, and the boot disk image (`build/product/boot_disk.adf`).

All intermediate compilation files for the OS (e.g. object files produced by the C compiler or assembler) go into the `build/objs` directory. The final binaries, SDK and disk image files go into the `build/product` directory.

Useful variables/targets of the root `Makefile`:
- `BUILD_CONFIGURATION=release|debug` (default `release`: `-O3 -size`; `debug`: `-O0 -g`).
- `BOOT_FROM_ROM` (commented out by default) – embed a 256K `smg` boot disk in the ROM instead of booting from floppy.
- Targets: `all`, `build-rom`, `build-boot-dmg`, `build-all-libs`, `build-all-cmds`, `build-all-demos`, `build-sdk`, `clean`, `clean-sdk`, `clean-boot-disk`.

Build structure: the root `Makefile` defines directories, tool paths and compiler flags and includes `common.mk` (cross-platform `mkdir_if_needed`, `rm_if_exists`, `copy`, ... helpers) and each component's `project.mk`. The kernel's `kern/project.mk` in turn includes one `package.mk` per source directory; source files are picked up with `$(wildcard ...)`, so adding a `.c`/`.s` file to an existing directory needs no makefile change, but a new kernel package directory needs `*_SOURCES_DIR`/`*_OBJS_DIR` variables, a `package.mk`, an `-include` and an entry in the `$(KERNEL_FILE)` dependency list in `kern/project.mk`. A new command or library needs its own `project.mk` plus variables, an `include` and a `build-all-*` entry in the root `Makefile`, and (for commands/demos) a `push` onto the boot disk.

Kernel code is compiled with `-D__KERNEL__=1`; all code is compiled with `-DMACHINE_AMIGA` and `-DTARGET_CPU_68020`. User programs link against `_cstart.o` and libc and use the `app.ld` linker script (Atari TOS/GemDOS executable format).

The linker script for kernel builds is `m68k-amiga-kern.ld`. The VBCC C compiler configuration file for the kernel is `m68k-kern-posix.vcfg` if the kernel is built on a POSIX system and `m68k-kern-windows.vcfg` if it is built on Windows. The VBCC configuration file `m68k-app-posix.vcfg` is used if the apps and userspace libs are built on a POSIX system and `m68k-app-windows.vcfg` is used if those are built on Windows.

There is no automated test runner; tests are Serena programs (e.g. `user/lib/libc/test`) that are placed on the boot disk and run inside an Amiga emulator or on real hardware.
