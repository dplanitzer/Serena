// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include <clap.h>
#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <ext/limits.h>
#include <ext/stdlib.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/types.h>

#if SIZE_WIDTH == 32
#define ADDR_WIDTH  8
#elif SIZE_WIDTH == 64
#define ADDR_WIDTH  16
#else
#error "unknown SIZE_WIDTH"
#endif


#define HEX_COLUMNS 16
#define HEX_LINE_BUF_SIZE (ADDR_WIDTH + 3 + 3*HEX_COLUMNS + 2 + HEX_COLUMNS + 1 + 1)
static char hex_col_buf[HEX_COLUMNS];
static char hex_line_buf[HEX_LINE_BUF_SIZE];
static char text_buf[BUFSIZ];


#if 0
//XXX disabled for now because the Console I/O channel doesn't have a way yet
//XXX to switch from blocking to non-blocking mode 
static bool should_quit(void)
{
    bool isPausing = false;

    do {
        const int ch = fgetc(stdin);

        switch (ch) {
            case EOF:   return true;
            case 0x03:  return true;    // Ctrl-C
            case ' ':   isPausing = !isPausing; break;  // XXX switch stdin to blocking while in pause mode
            default:    break;
        }
    } while (isPausing);

    return false;
}
#endif

// Formats a line of hex output and returns its length in characters (not
// counting the terminating NUL)
static size_t format_hex_line(size_t addr, const uint8_t* buf, size_t nbytes, size_t ncolumns, char* line)
{
    static const char* digits = "0123456789abcdef";
    char* const line0 = line;

#if ADDR_WIDTH == 8
    char* p = ultoa(addr, &line[8], 16);
#else
    char* p = ulltoa(addr, &line[16], 16);
#endif
    const size_t addrLen = strlen(p);

    for (size_t i = 0; i < ADDR_WIDTH - addrLen; i++) {
        *line++ = '0';
    }
    for (size_t i = 0; i < addrLen; i++) {
        *line++ = *p++;
    }

    *line++ = ' ';
    *line++ = ' ';
    *line++ = ' ';

    for (size_t i = 0; i < nbytes; i++) {
        *line++ = digits[buf[i] >> 4];
        *line++ = digits[buf[i] & 0x0f];
        *line++ = ' ';
    }
    for (size_t i = nbytes; i < ncolumns; i++) {
        *line++ = ' ';
        *line++ = ' ';
        *line++ = ' ';
    }
    
    *line++ = ' ';
    *line++ = ' ';
    for (size_t i = 0; i < nbytes; i++) {
        *line++ = isprint(buf[i]) ? buf[i] : '.';
    }
    for (size_t i = nbytes; i < ncolumns; i++) {
        *line++ = ' ';
    }

    *line++ = '\n';
    *line   = '\0';

    return (size_t)(line - line0);
}

// Closes the input stream 's' and returns 0 if no error occurred while reading
// from 's' or writing to stdout. Returns -1 with errno set otherwise and sets
// '*pIsWriteError' to true if the error was a write error.
static int close_input(FILE* _Nonnull s, bool* _Nonnull pIsWriteError)
{
    const bool hasReadError = (ferror(s) != 0);
    const bool hasWriteError = (ferror(stdout) != 0);
    const int saved_err = errno;

    fclose(s);

    if (hasReadError || hasWriteError) {
        *pIsWriteError = hasWriteError && !hasReadError;
        errno = saved_err;
        return -1;
    }
    return 0;
}

static int type_hex(const char* _Nonnull path, bool* _Nonnull pIsWriteError)
{
    // Unlocked stream because no other vcpu uses it
    FILE* s = (*path != '\0') ? fopen(path, "rbu") : stdin;
    size_t addr = 0;
    
    if (s == NULL) {
        return -1;
    }

    for (;;) {
        const size_t nread = fread(hex_col_buf, 1, sizeof(hex_col_buf), s);
        if (nread == 0) {
            break;
        }

        const size_t len = format_hex_line(addr, hex_col_buf, nread, sizeof(hex_col_buf), hex_line_buf);
        if (fwrite(hex_line_buf, len, 1, stdout) != 1) {
            break;
        }

        addr += sizeof(hex_col_buf);
#if 0
        //XXX disabled for now because the Console I/O channel doesn't have a way yet
        //XXX to switch from blocking to non-blocking mode 
        if (should_quit()) {
            fputc('\n', stdout);
            break;
        }
#endif
    }

    return close_input(s, pIsWriteError);
}

// Reads with fd_read() instead of fread() because fread() doesn't return until it
// has read as many bytes as we've asked for. fd_read() returns what is available
// and thus we print input from e.g. a terminal as soon as it arrives.
static int type_text(const char* _Nonnull path, bool isRaw, bool* _Nonnull pIsWriteError)
{
    const int fd = (*path != '\0') ? fs_open(NULL, path, O_RDONLY) : FD_STDIN;
    char lastCh = '\n';
    int err = 0;

    if (fd < 0) {
        return -1;
    }

    for (;;) {
        const ssize_t nread = fd_read(fd, text_buf, sizeof(text_buf));
        if (nread < 0) {
            err = errno;
            break;
        }
        if (nread == 0) {
            break;
        }

        if (fwrite(text_buf, nread, 1, stdout) != 1) {
            err = errno;
            *pIsWriteError = true;
            break;
        }
        lastCh = text_buf[nread - 1];

#if 0
        //XXX disabled for now because the Console I/O channel doesn't have a way yet
        //XXX to switch from blocking to non-blocking mode 
        if (should_quit()) {
            fputc('\n', stdout);
            break;
        }
#endif
    }

    // Make sure that the output ends with a newline unless the user wants the
    // unmodified file contents
    if (!isRaw && lastCh != '\n' && err == 0) {
        if (fputc('\n', stdout) == EOF) {
            err = errno;
            *pIsWriteError = true;
        }
    }

    (void)fd_close(fd);

    if (err != 0) {
        errno = err;
        return -1;
    }
    return 0;
}


////////////////////////////////////////////////////////////////////////////////

static const char* path = "";
static bool is_hex = false;
static bool is_raw = false;

CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("type [-x | --hex] [-r | --raw] [path]"),

    CLAP_BOOL('x', "hex", &is_hex, "Type the file contents as columns of hexadecimal numbers"),
    CLAP_BOOL('r', "raw", &is_raw, "Type the unmodified file contents. Do not add a newline at the end if it is missing"),
    CLAP_POSITIONAL_STRING(&path)
);


static int do_type(const char* _Nonnull filePath, bool isHex, bool isRaw, bool* _Nonnull pIsWriteError)
{
    // Turn off buffering on stdout because we're doing our own buffering anyway
    (void)setvbuf(stdout, NULL, _IONBF, 0);

    if (isHex) {
        return type_hex(filePath, pIsWriteError);
    }
    else {
        return type_text(filePath, isRaw, pIsWriteError);
    }
}

int main(int argc, char* argv[])
{
    bool isWriteError = false;

    clap_parse(0, params, argc, argv);

    if (is_hex && is_raw) {
        clap_error(argv[0], "only one of --hex and --raw may be specified");
        return EXIT_FAILURE;
    }
    if (*path == '\0' && fd_type(FD_STDIN) == FD_TYPE_TERMINAL) {
        clap_error(argv[0], "expected a file to type");
        return EXIT_FAILURE;
    }
    
    if (do_type(path, is_hex, is_raw, &isWriteError) == 0) {
        return EXIT_SUCCESS;
    }
    else {
        if (isWriteError && errno == EPIPE) {
            // Whoever reads our output has seen enough
        }
        else if (isWriteError) {
            clap_error(argv[0], "write error: %s", strerror(errno));
        }
        else {
            clap_error(argv[0], "%s: %s", (*path != '\0') ? path : "stdin", strerror(errno));
        }
        return EXIT_FAILURE;
    }
}
