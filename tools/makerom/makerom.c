//
//  makerom.c
//  makerom
//
//  Created by Dietmar Planitzer on 2/15/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include <assert.h>
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <clap.h>


// makerom is built together with the other host tools by tools/CMakeLists.txt.
// See tools/README.md.


////////////////////////////////////////////////////////////////////////////////
// Utilities
////////////////////////////////////////////////////////////////////////////////

#define SIZE_KB(x) (((size_t)x) * 1024l)

static const char* gArgv_Zero = "";

// Path of the ROM file while it is being written. fatal() deletes it so that a
// failed run does not leave a partial ROM image behind that make would consider
// up to date.
static const char* gRomPath = NULL;
static FILE* gRomFile = NULL;

static void vfatal(const char* fmt, va_list ap)
{
    clap_verror(gArgv_Zero, fmt, ap);

    if (gRomPath) {
        if (gRomFile) {
            fclose(gRomFile);
        }
        remove(gRomPath);
    }

    exit(EXIT_FAILURE);
    // NOT REACHED
}

static void fatal(const char* fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vfatal(fmt, ap);
    va_end(ap);
}


static FILE* open_require(const char* filename, const char* mode)
{
    FILE* s = fopen(filename, mode);

    if (s == NULL) {
        fatal("Unable to open '%s': %s", filename, strerror(errno));
        // NOT REACHED
    }
    return s;
}

static void fwrite_require(const void* data, size_t size, FILE* s)
{
    if (fwrite(data, size, 1, s) < 1) {
        fatal("%s: write error: %s", gRomPath, strerror(errno));
        // NOT REACHED
    }
}

static size_t getFileSize(FILE* s, const char* path)
{
    const long origpos = ftell(s);
    const int r0 = (origpos != -1) ? fseek(s, 0, SEEK_END) : -1;
    const long r = (r0 == 0) ? ftell(s) : -1;

    if (r == -1 || fseek(s, origpos, SEEK_SET) != 0) {
        fatal("%s: I/O error: %s", path, strerror(errno));
        // NOT REACHED
    }

    return (size_t)r;
}

#define BLOCK_SIZE  8192
static char gBlock[BLOCK_SIZE];

static void appendByFilling(int ch, size_t size, FILE* s)
{
    memset(gBlock, ch, (size < BLOCK_SIZE) ? size : BLOCK_SIZE);

    while (size >= BLOCK_SIZE) {
        fwrite_require(gBlock, BLOCK_SIZE, s);
        size -= BLOCK_SIZE;
    }
    if (size > 0) {
        fwrite_require(gBlock, size, s);
    }
}

static void appendBytes(const char* bytes, size_t size, FILE* s)
{
    fwrite_require(bytes, size, s);
}

static void appendContentsOfFile(FILE* src_s, const char* src_path, FILE* s)
{
    while (!feof(src_s)) {
        const size_t nBytesRead = fread(gBlock, 1, BLOCK_SIZE, src_s);

        if (nBytesRead < BLOCK_SIZE && ferror(src_s)) {
            fatal("%s: read error: %s", src_path, strerror(errno));
            // NOT REACHED
        }

        if (nBytesRead > 0) {
            fwrite_require(gBlock, nBytesRead, s);
        }
    }
}


////////////////////////////////////////////////////////////////////////////////
// main
////////////////////////////////////////////////////////////////////////////////

static clap_string_array_t paths = {NULL, 0};

CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("makerom <romFile> <binaryImagePath ...>"),
    CLAP_PROLOG(
        "Creates a ROM image file for use in Amiga computers. Takes a path to a kernel image file <binaryImagePath> as input"
        " plus optional additional image files and packages all those files up into a ROM image file which will be stored at <romFile>."
    ),

    CLAP_VARARG(&paths)
);


int main(int argc, char* argv[])
{
    gArgv_Zero = argv[0];
    clap_parse(0, params, argc, (const char**)argv);

    if (paths.count < 2) {
        fatal("missing image file paths");
        // NOT REACHED
    }


    // Write one file after the other
    // Align each file at a 4 byte boundary
    // Write 16 bytes of IRQ autovec generation data at the very end of the ROM
    const char autovec[] = {0x00, 0x18, 0x00, 0x19, 0x00, 0x1a, 0x00, 0x1b, 0x00, 0x1c, 0x00, 0x1d, 0x00, 0x1e, 0x00, 0x1f};
    const size_t romCapacity = SIZE_KB(256) - sizeof(autovec);
    size_t romSize = 0;

    FILE* romFile = open_require(paths.strings[0], "wb");
    gRomPath = paths.strings[0];
    gRomFile = romFile;
    setvbuf(romFile, NULL, _IOFBF, 8192);


    // Add the input files to the ROM
    for (size_t i = 1; i < paths.count; i++) {
        FILE* fp = open_require(paths.strings[i], "rb");
        setvbuf(fp, NULL, _IONBF, 0);

        const size_t fileSize = getFileSize(fp, paths.strings[i]);
        const size_t nb = (4 - (fileSize & 0x03)) & 0x03;

        if (romSize + fileSize + nb > romCapacity) {
            fatal("ROM image too big");
            // NOT REACHED
        }

        appendContentsOfFile(fp, paths.strings[i], romFile);
        if (nb > 0) {
            appendByFilling(0, nb, romFile);
        }
        fclose(fp);

        romSize += fileSize;
        romSize += nb;
    }


    // 68k IRQ auto-vector generation support
    appendByFilling(0, romCapacity - romSize, romFile);
    appendBytes(autovec, sizeof(autovec), romFile);

    gRomFile = NULL;
    if (fclose(romFile) != 0) {
        fatal("%s: write error: %s", gRomPath, strerror(errno));
        // NOT REACHED
    }

    return EXIT_SUCCESS;
}
