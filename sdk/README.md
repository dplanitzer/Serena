## SDK Overview

The SDK comes complete with all C headers, libraries and compiler configuration files that are needed to develop apps for Serena OS. The SDK is set up for cross-platform development. This means that you can write your Serena OS app on a host system like Windows or macOS and that you then use the VBCC compiler tool chain and the Serena SDK to build an app that will run on Serena OS.

Apps must be stored on an ADF disk image to be usable in Serena OS. You should use the `diskimage` tool that comes with the Serena SDK to copy your app executable file(s) and supporting files to a newly created ADF disk image. You can also use the `diskimage` tool to list the contents of directories on an ADF disk image and to create and delete directories and files.

## SDK Documentation

The following list points to the websites that document the relevant tools that are needed to compile and prepare an executable for use in Serena OS:

* [VBCC C compiler](http://phoenix.owl.de/vbcc/docs/vbcc.pdf)
* [VBCC 68k assembler](http://phoenix.owl.de/vbcc/docs/vasm.pdf)
* [vlink linker](http://phoenix.owl.de/vbcc/docs/vlink.pdf)
* [libtool and diskimage](https://github.com/dplanitzer/Serena/blob/main/tools/README.md)
* [libc](https://github.com/dplanitzer/Serena/wiki/Libc-Standards-Conformance)
* [libm](https://github.com/dplanitzer/Serena/wiki/Libm-Standards-Conformance)

## Preparing the Development Environment

Please make sure that you have properly set up your development environment before using the SDK for the first time. To do this first download and install the VBCC tool chain on your Windows or macOS machine. The tool chain comes with a C compiler, 68k assembler and linker. You also need CMake and Ninja. You can find a description of how to install all of them [here](https://github.com/dplanitzer/Serena/wiki/Building-Serena-OS-and-SDK). Then make sure that the following environment variables are defined and that they are accessible to the shell or Visual Studio Code instance in which you plan to use the SDK:

* `VBCC`: this environment variable should point to the root folder of your VBCC installation
* `PATH`: this environment variable should include the `bin` folder of your VBCC installation
* `SERENA_SDK`: this environment variable should point to the root folder of your Serena SDK installation. You only need it if your project is not stored inside the SDK `example` folder

On Windows you can use the `set` command in a command prompt window to set those variables like this:

```
set VBCC=C:\path_to_where_you_downloaded_vbcc\vbcc
set PATH=%VBCC%\bin;%PATH%
set SERENA_SDK=C:\path_to_where_you_downloaded_the_sdk\serena-sdk
```

Use `$env:VBCC = "..."` instead of `set` in a PowerShell window and `export VBCC=...` on macOS and Linux. You do not need a Visual Studio developer command prompt to build Serena apps.


## The 'hellodispatch' Sample Project

The SDK comes with sample projects that you can find in the `example` folder. One of those is `snake`, a small game, and another one is `hellodispatch`. The latter is a small sample app that shows how to set up a main dispatch queue and how to use a repeating timer to call a function that prints a message to the console.

Here is the code of this sample app:

```
#include <dispatch.h>
#include <stdio.h>
#include <stdlib.h>


static const char* gText = "Hello Dispatch!\n";
static int gIndex;

static void print_loop(void* _Nullable ignore)
{
    putc(gText[gIndex++], stdout);
    fflush(stdout);

    if (gText[gIndex] == '\0') {
        dispatch_cancel_item(dispatch_main_queue(), dispatch_current_item());
        exit(EXIT_SUCCESS);
    }
}


int main(int argc, char *argv[])
{
    nanotime_t per_char_delay;

    nanotime_from_ms(&per_char_delay, 200);
    gIndex = 0;

    if (dispatch_repeating(dispatch_main_queue(), 0, &NANOTIME_ZERO, &per_char_delay, print_loop, NULL) != 0) {
        perror("hellodispatch");
        exit(EXIT_FAILURE);
    }

    dispatch_run_main_queue();
    
    /* NOT REACHED */
    return 0;
}
```

First, it sets up a main dispatch queue and it then installs a repeating timer that calls the `print_loop` function once every 200ms to print the text `Hello Dispatch!` letter by letter to the console.

A main dispatch queue is a serial dispatch queue which means that all work that you schedule on the queue is executed in a serialized fashion. This means that each scheduled piece of work is executed independently one after the other and work will never execute in parallel. The main dispatch queue is a convenience dispatch queue which takes control and ownership of the main virtual processor in a process. This is why the code after the `/* NOT REACHED */` comment will never execute.

The sample app exits by invoking the `exit()` function once the last character of the text has been printed to the console.

## Building 'hellodispatch'

The sample app is built with CMake and Ninja. Open a terminal window and cd into the `example/hellodispatch` folder inside the SDK. Then configure the project. You only need to do this once:

```
cmake --preset release
```

Now build the app:

```
cmake --build --preset release
```

This step will create the `hellodispatch` executable in the `build/release` folder inside the project folder. You can clean the project and remove all intermediate build files by executing `cmake --build --preset release --target clean`. Use the `debug` preset instead of `release` to build the app without optimizations and with debug information.

## Creating an ADF Disk Image

The next step is to create an ADF disk image with the executable file on it. Do this by executing the following command from inside the project folder:

```
cmake --build --preset release --target adf
```

This creates the file `hello_disk.adf` in the `build/release` folder. The build system uses the `diskimage` tool to create a new ADF disk image file, to format it with Serena FS and to copy the executable file from your host system to the ADF disk image. These are the commands that it executes:

```
diskimage -d hello_disk.adf create --force adf-dd
diskimage -d hello_disk.adf format sefs --label "Hello FD"
diskimage -d hello_disk.adf push -m=rwxr-xr-x -o=1000:1000 hellodispatch /
```

You can find the `diskimage` tool in the `bin` folder of the SDK, inside a folder that is named after your host system (e.g. `bin/x86_64-windows`). Use the `list` command to list the contents of the disk image and to verify that the app is indeed now properly stored on the disk image:

```
diskimage -d hello_disk.adf list /
```

## Creating Your Own App

The easiest way to start a new app is to copy the `hellodispatch` folder and to replace the source code with your own. All `.c` files in the project folder are compiled automatically. Then update the name of the project and the following part of the `CMakeLists.txt` file:

```
project(hellodispatch LANGUAGES C)

include(SerenaSdk)


serena_add_program(hellodispatch LINK libdispatch)

serena_add_disk_image(adf
    OUTPUT hello_disk.adf
    LABEL "Hello FD"
    PROGRAMS hellodispatch
)
```

* `serena_add_program` declares an app. List the SDK libraries that your app needs after `LINK`, e.g. `LINK libdispatch libflowterm`. There is no need to list `libc` since it is always linked
* `serena_add_library` declares a static library that you can then list after `LINK`
* `serena_add_disk_image` declares a target that creates an ADF disk image with one or more apps on it

Change the `project` line to `project(myapp LANGUAGES C VASM)` if your app includes 68k assembly language files (`.s`).

You can find a description of all options at the beginning of each function in the file `cmake/SerenaSdk.cmake` inside the SDK.

## Running the App in Serena OS

Finally it's time to fire up the Amiga emulator. Open your Serena OS Amiga Emulator profile and activate the FD1 floppy disk. Configure FD1 such that it points to the `hello_disk.adf` disk image file that we created in the previous step. Then start the emulator and let Serena OS finish booting.

Once Serena OS has finished booting and the shell prompt has appeared, type in the following command and hit enter:

```
disk mount --at /Volumes/FD1 /dev/fd1
```

This step mounts the disk in floppy drive FD1 at the directory `/Volumes/FD1`. You should now be able to list the contents of the disk by typing this command at the shell prompt and by hitting enter:

```
list /Volumes/FD1
```

Finally the moment of truth! Enter the following command and hit enter to run the app:

```
/Volumes/FD1/hellodispatch
```
