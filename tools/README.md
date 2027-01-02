# Serena Build Tools

This folder contains the sources for tools that are needed to build Serena OS from scratch on a host system like Windows, macOS or Linux. All tools can be built on Windows, macOS and Linux.

Build the tools with CMake and Ninja from inside this directory. You will then be able to find the compiled executables in the `build/tools` folder.

The following sections explain the purpose of each tool.

## Building the Tools

The tools are built with CMake (3.21 or newer) and Ninja. Run these two commands in the `tools` folder to configure and build all of the tools in a single step:

```
cmake --preset release
cmake --build --preset release
```

Use the `debug` preset instead of `release` to build the tools without optimizations and with debug information. The intermediate build files go into `build/tools/release` (or `build/tools/debug`) and the executables go into `build/tools` in both cases.

On Windows CMake uses the Microsoft Visual Studio C/C++ compiler and the commands must be invoked from a MSVC Developer Command Prompt. On macOS and Linux the tools are built with the system C compiler (clang on macOS, usually gcc on Linux).

You can build an individual tool by passing its name (as it appears in the sections below) as the target:

```
cmake --build --preset release --target diskimage
```

Use the `clean` target to remove all build products.

## Libtool

Libtool is used to create static libraries. It is similar to the "ar" POSIX tool, but strictly focused on creating and managing static libraries.

To create a static library from a set of a.out files, invoke libtool like this:

```
libtool create path/to/libc.a a.o b.o c.o ... 
```

Where the first argument after the "create" keyword is the path and name of the static library that should be created and where the rest of the argument line is a list of object code files that go into the static library.

The `create` and `add` commands also accept the option `-F <file>` (or `--files=<file>`). The option may appear before the library path or anywhere in the list of object files. Libtool then reads additional object file paths from the given file. The paths in the file are separated by whitespace and a path that contains spaces may be enclosed in double quotes. This is useful if the list of object files is too long for the command line and it is used by the CMake build on Windows.

Use the `add` command to add object files to an existing static library:

```
libtool add path/to/libc.a d.o e.o ...
```

An object file replaces the library member with the same name. It is appended to the library if there is no such member. The library is created if it does not exist yet.

The `update` command works like `add`, but it only replaces a member if the object file is newer than the member:

```
libtool update path/to/libc.a a.o b.o ...
```

Use the `remove` command to remove object files from a static library:

```
libtool remove path/to/libc.a a.o b.o ...
```

Only the filename of each object file path is used to find the member that should be removed. The library is left unchanged if one of the object files is not a member of the library.

Use the following command to list the contents of an existing static library:

```
libtool list path/to/lib
```

This will show the name and size of each object code file inside the static library.

Use the `extract` command to copy members of a static library to the current directory:

```
libtool extract path/to/libc.a a.o b.o ...
```

All members are extracted if no member names are given. Existing files with the same names are replaced. Add the `-o` (or `--original`) switch before the library path to give the extracted files the modification times that are stored in the library instead of the current time.

The `print` command writes the raw contents of members to stdout:

```
libtool print path/to/libc.a a.o b.o ...
```

The contents of all members is written if no member names are given.

## Makerom

The makerom tool is used to assemble a series of files into an Amiga ROM image. This image can then be used in the next step to burn an EPROM or it can be loaded into an Amiga emulator like WinUAE.

Makerom accepts a list of files as input. At least one input file must be specified and this first file will be placed at the very beginning of the ROM. The first file should be a raw binary of the operating system kernel. All other files are placed on 4 byte boundaries after the kernel binary, in the order in which they appear on the command line.

Invoke makerom like this to create a ROM image:

```
makerom path/to/rom_image path/to/kernel [path/to/file2 ...]
```

Where the first argument is the path and name of the ROM file that should be created and the remaining arguments are paths to the files that should be packaged into the ROM file.

The generated ROM image is 256KB in size and it includes the necessary IRQ auto-vector generation data that the Amiga interrupt hardware logic expects.

## Diskimage

The diskimage tool supports the creation of disk images from a directory stored in the host filesystem and it implements a collection of commands that allow you to work with disk images. The current version of diskimage supports the creation of Amiga DD (`adf-dd`), HD ADF (`adf-hd`) and Serena (`smg`) disk images. It creates Amiga DD disk images by default. Use the `--size` option to specify the target size of an Serena disk image.

You can use one of two different ways to specify the disk image file on which a diskimage sub-command should operate: either use the `--disk` or `-d` switch to specify the path or define an environment variable named `DISKIMAGE_DISK` with the desired disk image file path. The diskimage tool falls back to the environment variable if no `--disk` or `-d` is provided on the command line.

Use the `create` command to create a new and empty disk image:

```
diskimage -d <dmg_path> create [-f/--force] <disk_type>
```
The required `-d` (or `--disk`) option tells diskimage where in the host file system the new disk image should be placed. The `create` sub-command instructs diskimage to create a new disk image and the <disk_type> argument specifies the type of the disk image. Currently supported disk image formats are `adf-dd` (Amiga DD), `adf-hd` (Amiga HD) and `smg` (Serena Disk Image). Note that the created disk image is empty and not formatted. You must format the disk with the `format` command before it is possible to store files on it. By default the `create` command fails if a file already exists at <dmg_path>. Use the `-f` (or `--force`) flag to force the creation of the disk image file by overriding an existing file if necessary.

Use the `geometry` command to print the geometry information of a disk image:
```
diskimage -d <dmg_path> geometry
```
This prints the type and geometry information of a disk image to the console.

The `diff` command can be used to compare two disk images to see which sectors differ:
```
diskimage -d <dmg_path> diff path/to/dmg1
```
This command lists the LBA and CHS address of every sector that is different between the two disk image files. Note that both disk image files must be of the same type. Like `diff(1)`, the command exits with status 0 if the disk images are identical, 1 if they differ and 2 if an error occurred.

Use the `get` command to read a single sector or track from a disk image:
```
diskimage -d <dmg_path> get --sector=c:h:s --hex
```
Where 'c' is the cylinder number, 'h' is the head number and 's' is the sector number of the sector you want to read from the disk image. Note that the cylinder and head numbers are 0-based while the sector number is 1-based. The contents of the sector is written to the console as a hex dump. Invoke the command without the `--hex` switch to output the raw binary data.

Another way to address a sector is to use a logical block address like this: `--sector=lba` where 'lba' is a 0-based integer.

The contents of a whole track can be read by issuing this kind of command:
```
diskimage -d <dmg_path> get --track=c:h
```
Where 'c' is the cylinder and 'h' is the head number of the first sector in the track. The `--sector` and `--track` options can not be combined, and the whole sector or track must lie inside the disk image.

Use the `put` command to replace the contents of a sector or track with new data:
```
diskimage -d <dmg_path> put --sector=c:h:s
```
The new sector/track data is read from stdin. The data must be in raw binary form and must provide the full sector or track. The disk image is left unchanged if stdin provides less data.

Format a disk image by issuing a `format` command like this:
```
diskimage -d <dmg_path> format fs_type
```
Where the <fs_type> parameter specifies the desired filesystem type. The only filesystem type supported at this time is 'sefs' (Serena FS). The path argument specifies the path to the disk image. Use the `-q` switch to select quick formatting. Quick formatting does not wipe the disk image clean. Instead it only writes a new and empty root directory to the disk image. Use the `-o` option to specify the root directory user and group id and the `-m` option to specify the root directory permissions. The root directory is owned by the root user and everyone may read and write it (`rwxrwxrwx`) by default. Use the `-l` option to assign a label to the diskimage.

Use the `-b` (or `--boot-block`) option to make the disk bootable:
```
diskimage -d <dmg_path> format --boot-block=<path> fs_type
```
The <path> parameter is the path of a file with an Amiga boot block. The OS build creates one for Serena: `bootblock.bin`. It may be at most 1024 bytes and has to start with the signature `DOS\0`. The `format` command calculates the checksum. The disk is not bootable without this option and an existing boot block is removed.

Use the `info` command to print information about the filesystem on a disk image:
```
diskimage -d <dmg_path> info
```
This prints the disk capacity, the used and free space, whether the disk is write protected and the type and label of the filesystem. The disk image must be formatted.

Use the `list` command to list the contents of a disk image directory:
```
diskimage -d <dmg_path> list <path>...
```
Lists the contents of one or more directories stored on a disk image. Note that all paths have to be absolute paths. Entries with names beginning with a dot (.) are only listed if the `-a` (or `--all`) switch is also given.

Create an empty directory with the `makedir` command:
```
diskimage -d <dmg_path> makedir <path>...
```
The list of paths point to the locations inside the disk image where the new directories should be created. Add the `-p` switch if the diskimage tool should automatically create all missing parent directories. With `-p` it is not an error if a directory already exists. Use the `-o` option to specify the directory user and group id and the `-m` option to specify the directory permissions.

The `pull` command allows you to copy a collection of files and directories from a disk image to the local filesystem:
```
diskimage -d <dmg_path> pull <src_path>... <dst_path>
```
The first path argument specifies the list of files and directories that should be copied from the disk image to the local filesystem. The <dst_path> path argument is the path to the location in the local filesystem where the copies should be placed. Use the `-r` or `--recursive` switch to recursively copy a directory tree.

Use the `push` command to copy a collection of files and directories from the local filesystem to a disk image:
```
diskimage -d <dmg_path> push <src_path>... <dst_path>
```
The <src_path> argument specifies the locations of the files and directories that should be copied from the local filesystem to the disk image. The <dst_path> path argument specifies the location inside the disk image where the copied files and directories should be placed. Use the `-r` or `--recursive` switch to recursively copy a directory tree. Use the `-o` option to specify the file user and group id and the `-m` option to specify the file permissions.

Use the `-b` (or `--boot-file`) option to install the kernel that the boot block should load:
```
diskimage -d <dmg_path> push --boot-file <src_path> <dst_path>
```
The disk has to be formatted with the `--boot-block` option and only a single file can be pushed this way. The file is stored in consecutive blocks, and its location and size are written to the boot block. The command fails if the disk does not have enough free consecutive blocks, so push the kernel before all other files. Use the same command to replace the kernel. Pushing it without `--boot-file` may leave the disk unbootable.

Use the `type` command to print the contents of a file in a disk image:
```
diskimage -d <dmg_path> type [-x/--hex] [-r/--raw] <path>
```
The file contents is printed as plain text by default. Use the `-x` or `--hex` switch to print it as a hex dump instead.

A newline is added at the end of the text output if the file does not end with one. Use the `-r` or `--raw` switch to print the unmodified file contents. This is useful if you want to redirect the output to a file or another tool. The `--hex` and `--raw` switches can not be combined.

Note that Windows PowerShell 5.1 treats the output of a tool as text and converts it when you redirect it with `>`. This damages binary data even if `--raw` is used. Use `cmd.exe`, PowerShell 7.4 or newer, or the `pull` command instead.

Use the `delete` command to deletes a file or directory in a disk image:
```
diskimage -d <dmg_path> delete <path>...
```
The <path> specifies the list of paths to files and directories inside the disk image that should be deleted. Use the `-r` or `--recursive` switch to recursively delete a directory and its contents.

## Keymap

You use the keymap tool to create key maps for the Serena HID (human interface devices) system. A key map maps a USB standard key code to the character that should be delivered on a key press. Key maps allow you to specify separate mappings for key presses without a key modifier active and key presses with one or more modifier keys pressed at the same time.

Key maps are text files that describe a key mapping with the help of a domain specific language. Here is an example of a command that maps the USB key code 0x0004 (hexadecimal) to the lower- and upper-case 'A' character:

```
key(0x0004, 'a', 'A', 0, 0)
```
The first argument of the "key" command represents a standard USB key code. The second argument is the character that should be generated if the key is pressed without any modifier keys being pressed at the same time. The third argument is the character that should be generated if the key is pressed while just the Shift key is down. The fourth and fifth argument is the character that should be generated if the key is pressed together with the Alt key and the Alt plus Shift keys, respectively.

A 0 in one of the last three positions means that the key generates the same character as without a modifier key. A key whose second argument is 0 generates nothing.

The character that is generated if the user presses the key together with the Control key is the character with the top 3 bits cleared. The Control key has no effect on characters outside of the ASCII range.

You can specify a character literally by enclosing it in single quotes or you can specify it as a decimal number, hexadecimal number (with a leading 0x) or an octal number (with a leading 0). A character number is a Unicode code point and must be in the range 0 to 0x10ffff. A character that is enclosed in single quotes must be an ASCII character. A USB key code must be in the range 0 to 0xffff. Each USB key code may only be mapped once per key map file.

Character literals support escape sequences to allow you to specify certain characters that would otherwise be awkward to express in a literal. An escape sequence starts with a backlash and is followed by a specific character or a number sequence. The following escape sequences are supported at this time:

* \\n generate a newline character
* \\r generate a carriage return character
* \\b generate a backspace character
* \\t generate a tab character
* \\e generate an escape character
* \\' generate a single quote character
* \\" generate a double-quote character
* \\\\ generate a backslash character
* \\xNN generate the character with the hexadecimal code NN. Exactly two hexadecimal digits are required (e.g. \\x7f)

Here is an example of how to define a mapping of the single quote character:

```
key(0x0034, '\'', '"', 0, 0)
```

And here is an example of how to use a hexadecimal number to define a key mapping:

```
key(0x0028, 0x0a, 0x0a, 0, 0)
```

Function keys, cursor keys and similar keys are mapped to characters in the Unicode private use area. The characters 0xf700 to 0xf747 have the same meaning as in OpenStep and macOS. Here is an example that maps the left cursor key:

```
key(0x0050, 0xf702, 0, 0, 0)
```

It is up to the receiver of the character to decide what it does with it. A terminal emulator for example sends the escape sequence that a VT100 terminal is expected to send for a left cursor key.

A key that is mapped to a Unicode combining character is a dead key. It adds an accent to the character that is typed next. The console supports the combining characters 0x0300 (grave), 0x0301 (acute), 0x0302 (circumflex), 0x0303 (tilde), 0x0308 (diaeresis), 0x030a (ring) and 0x0327 (cedilla). Here is an example that turns Alt plus the single quote key into a dead acute accent and Alt plus Shift plus the single quote key into a dead diaeresis:

```
key(0x0034, '\'', '"', 0x0301, 0x0308)
```

The compiled key map stores the characters of a key with 8, 16 or 32 bits per character. The tool picks the smallest size that is sufficient for all characters of a key.

Compile a key map text file to a binary keymap file by invoking the keymap tool like this:

```
keymap compile path/to/key.keys
```

Where the first argument is a path to a key map text file with the extension "keys". This file is compiled to a keymap file at the same location but with the extension "keymap". Alternatively, a key map file may be compiled to a C source code file by explicitly specifying the output format:

```
keymap compile --format=C path/to/key.keys
```

An existing binary key map file can be decompiled and its contents listed with the following command:

```
keymap decompile path/to/keymaps_file
```

The decompiled listing uses the same syntax as a key map text file and can be compiled again. A 0 character is listed as a plain 0, non-printable characters without a named escape sequence and non-ASCII characters are listed as hexadecimal numbers.
