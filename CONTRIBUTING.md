# Contributing to Serena OS

Thank you for your interest in Serena OS! Bug reports, documentation fixes, tests and code are all welcome, and you don't need an Amiga to get started: an emulator is enough.

**On this page:** [Reporting bugs](#reporting-bugs) · [Suggesting features](#suggesting-features) · [Setting up](#setting-up-your-development-environment) · [Building](#building) · [Running and testing](#running-and-testing) · [Coding guidelines](#coding-guidelines) · [Pull requests](#submitting-a-pull-request) · [License](#license)

## Reporting Bugs

Please check the [existing issues](https://github.com/dplanitzer/Serena/issues) first. If the bug hasn't been reported yet, [open a bug report](https://github.com/dplanitzer/Serena/issues/new?template=bug_report.md) and include:

- What happened, what you expected to happen, and the steps to reproduce it.
- The Serena OS version or the git commit you are using.
- The machine: the emulator and its configuration, or the real Amiga model. Mention the CPU, FPU and amount of RAM.
- A screenshot or photo if the OS shows an error on the screen.

If the problem is that **the build fails**, include this instead of the machine details:

- Your host operating system and the versions of CMake, vbcc, vasm and vlink.
- The complete command that you ran and its output.

## Suggesting Features

[Open a feature request](https://github.com/dplanitzer/Serena/issues/new?template=feature_request.md) and describe the problem that you'd like to solve.

Please do this **before** you start to write code for a new feature or a larger change. That way we can agree on the design first and you don't spend time on something that can't be merged. Small fixes don't need an issue.

## Setting Up Your Development Environment

Serena OS is cross-compiled: you build it on Windows, macOS or Linux and run it on an Amiga with a 68020 or better CPU, or in an emulator. You need:

| Tool | Used for |
|---|---|
| [CMake](https://cmake.org) 3.21 or newer and [Ninja](https://ninja-build.org) | The build system |
| [vbcc](http://sun.hasenbraten.de/vbcc) with vasm and vlink | Compiling the OS. Known to work: vbcc 0.9h, vasm 1.9 and vlink 0.17. Older versions may not work |
| Visual Studio (Windows), clang (macOS) or gcc (Linux) | Compiling the build tools that run on your computer |
| An Amiga emulator, e.g. [WinUAE](https://www.winuae.net) | Running the OS |

Set the environment variable `VBCC` to the vbcc folder and add the `bin` folder inside of it to your `PATH`.

The wiki explains the setup [step by step](https://github.com/dplanitzer/Serena/wiki/Building-Serena-OS-and-SDK).

## Building

1. **Get the code.** Fork the repository on GitHub, clone your fork and create a branch for your change:

   ```
   git clone https://github.com/<your-username>/Serena.git
   cd Serena
   git checkout -b my-change
   ```

2. **Build the build tools.** You only need to do this once. On Windows, run these commands in a *Developer Command Prompt*:

   ```
   cd tools
   cmake --preset release
   cmake --build --preset release
   cd ..
   ```

3. **Build the OS** from the project folder:

   ```
   cmake --preset release
   cmake --build --preset release
   ```

   After this first build, you only need to repeat the second command when you change something.

You'll find the results in `build/release/product`:

| File | Contents |
|---|---|
| `Serena.rom` | The ROM image with the kernel |
| `boot_disk.adf` | The boot floppy disk with the kernel, the shell and the commands |
| `extras_disk.adf` | More commands and the demo programs |
| `tests_disk.adf` | The test programs |

The disks of a release build are 3.5" DD disks. The ones of a debug build are 3.5" HD disks and need an HD drive.

## Running and Testing

Set up an Amiga 1200, 3000 or 4000 in your emulator, select `Serena.rom` as the main ROM file and insert `boot_disk.adf` into drive DF0. A 3.5" HD drive works with both kinds of disks. Serena also boots from `boot_disk.adf` with the original Kickstart ROM instead of `Serena.rom`. Kickstart 1.2 and 1.3 can only boot from DD disks. The machine needs at least 1MB of RAM. Check the [recommended emulator settings](https://github.com/dplanitzer/Serena/wiki/Supported-Hardware#running-serena-in-an-emulator) too, so that the emulator behaves like the real hardware. See [Running Serena OS](https://github.com/dplanitzer/Serena/wiki/Running-Serena-OS) for details and for how to use real hardware.

### Running the libc tests

The tests are Serena programs, so they run **inside Serena OS** and not on your computer. The libc and kernel tests are in the `ctest` program (not related to CMake's tool of the same name). Insert `tests_disk.adf` into the second floppy drive (DF1) and mount it on `/Volumes/FD1`. Some tests only work if the disk is mounted there. Type this at the Serena shell prompt to mount the disk, to list all tests and to run one of them:

```
disk mount --at /Volumes/FD1 /dev/fd1
cd /Volumes/FD1
./ctest list
./ctest printf
```

A test that passes prints `ok` at the end. There is no command that runs all of `ctest`, so please run the tests that cover the code you've changed. Some tests are special:

- `console` and `hid` are interactive.
- `excpt_crash` crashes on purpose.
- `printf_fp` and `scanf_fp` test the floating point formats. They need an FPU, and `printf_fp` currently crashes on a 68040 and 68060.
- `panic` crashes the kernel on purpose. Restart the emulator when you are done.
- `mtx`, `sem`, `pipe2`, `proc_exit` and most of the `vcpu_` tests keep running and don't print `ok`. Restart the emulator when you are done.

### Running the other library tests

The other libraries have their own test programs, for example `dqtest` for libdispatch and `libm_tests` for libm. You'll find them on the tests disk next to `ctest`.

All test programs support `list`. `libclap_tests`, `libgd_tests` and `libm_tests` also support `all`, which runs their automatic tests in one go.

### Adding a test

Add tests for new functionality and for bugs that you fix, where possible. For libc, add your test function to the matching file in `user/lib/libc/test` and list it in the `gTests` table in `main.c`.

## Coding Guidelines

The most important rule is to **match the code around your change**. In addition:

- Write C99, or 68k assembly in Motorola syntax.
- Indent with 4 spaces.
- Use `//` for comments.
- Mark pointers in function declarations as `_Nonnull` or `_Nullable`.
- Use LF line endings. The `.gitattributes` and `.editorconfig` files take care of this. Visual Studio Code needs the *EditorConfig* extension to pick up the indentation settings.
- Leave the formatting of third-party code alone, e.g. openlibm in `user/lib/libm`.

New source files are picked up by the build automatically if you add them to an existing source folder. [Working with the CMake Build System](https://github.com/dplanitzer/Serena/wiki/Working-with-the-CMake-Build-System) explains how to add a new command or library.

### Copyright notice

Every new source file starts with this notice, followed by one empty line. Use the current year and your own name.

C files (`.c`, `.h`):

```c
// SPDX-License-Identifier: MIT
//
// Copyright (c) <year> <your name>
//
```

Assembly files (`.s`, `.i`):

```asm
; SPDX-License-Identifier: MIT
;
; Copyright (c) <year> <your name>
;
```

CMake files (`CMakeLists.txt`, `.cmake`):

```cmake
# SPDX-License-Identifier: MIT
#
# Copyright (c) <year> <your name>
#
```

Don't change or remove the notice in an existing file. If you'd like to add third-party code, please open an issue first so that we can check its license.

## Submitting a Pull Request

Before you open a pull request, please check that:

- [ ] It contains a single bug fix or feature.
- [ ] The release build succeeds and your change doesn't add new compiler warnings. The third-party math code already prints some.
- [ ] The OS boots and the tests that cover your change pass.
- [ ] New files start with the copyright notice.

Then push your branch to your fork and open a pull request against `main`. Describe **what** you've changed and **why**, how you've tested it (emulator or real hardware, and which CPU), and link the related issue if there is one, e.g. `Fixes #123`.

## License

Serena OS is distributed under the [MIT License](LICENSE). By contributing, you agree that your contributions are licensed under the same terms.
