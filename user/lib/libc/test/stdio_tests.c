// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <ext/stdio.h>
#include "asserts.h"


void fopen_memory_fixed_size_test(int argc, char *argv[])
{
    static char data[16];
    static char buf[16];
    FILE_Memory mem;
    FILE_MemoryQuery q;

    mem.base = data;
    mem.initialEof = 0;
    mem.initialCapacity = sizeof(data);
    mem.maximumCapacity = mem.initialCapacity;
    mem.options = 0;

    FILE* fp = fopen_memory(&mem, "r+");
    assert_not_null(fp);
    assert_not_eof(fputs("Hello", fp));
    assert_eof(fgetc(fp));
    assert_not_eof(fseek(fp, 0, SEEK_SET));
    assert_not_null(fgets(buf, sizeof(buf), fp));
    puts(buf);

    assert_not_eof(fputs(" World 1234", fp));
    assert_not_eof(filemem(fp, &q));
    printf("base: %#p, eof: %zu, capacity: %zu\n", q.base, q.eof, q.capacity);
}

void fopen_memory_variable_size_test(int argc, char *argv[])
{
    static char buf[16];
    FILE_Memory mem;
    FILE_MemoryQuery q;

    mem.base = NULL;
    mem.initialEof = 0;
    mem.initialCapacity = 0;
    mem.maximumCapacity = 16;
    mem.options = 0;

    FILE* fp = fopen_memory(&mem, "r+");
    assert_not_null(fp);
    assert_not_eof(fputs("Hello", fp));
    assert_eof(fgetc(fp));
    assert_not_eof(fseek(fp, 0, SEEK_SET));
    assert_not_null(fgets(buf, sizeof(buf), fp));
    puts(buf);

    assert_not_eof(fputs(" World 1234", fp));
    assert_not_eof(filemem(fp, &q));
    printf("base: %#p, eof: %zu, capacity: %zu\n", q.base, q.eof, q.capacity);
}

void fgets_test(int argc, char *argv[])
{
    static char data[] = "ab\ncd";
    char buf[8];
    FILE_Memory mem;

    mem.base = data;
    mem.initialEof = 5;
    mem.initialCapacity = 5;
    mem.maximumCapacity = 5;
    mem.options = 0;

    FILE* fp = fopen_memory(&mem, "r");
    assert_not_null(fp);

    // Returns the start of the buffer and keeps the '\n'
    assert_ptr_eq(buf, fgets(buf, sizeof(buf), fp));
    assert_int_eq(0, strcmp(buf, "ab\n"));
    assert_false(feof(fp));

    // Last line without '\n' sets the EOF indicator right away
    assert_ptr_eq(buf, fgets(buf, sizeof(buf), fp));
    assert_int_eq(0, strcmp(buf, "cd"));
    assert_true(feof(fp));
    assert_null(fgets(buf, sizeof(buf), fp));

    // Reads at most count - 1 characters
    rewind(fp);
    assert_ptr_eq(buf, fgets(buf, 2, fp));
    assert_int_eq(0, strcmp(buf, "a"));
    assert_ptr_eq(buf, fgets(buf, 1, fp));
    assert_char_eq('\0', buf[0]);

    fclose(fp);
}


static const char* gCbData;

// Read callback of a stream without seek, write and close callbacks
static ssize_t cb_read(void* self, void* buf, ssize_t n)
{
    ssize_t i = 0;

    while (i < n && *gCbData != '\0') {
        ((char*)buf)[i++] = *gCbData++;
    }
    return i;
}

void fopen_memory_edge_cases_test(int argc, char *argv[])
{
    static char area[32];
    char buf[32];
    FILE_Memory mem;
    FILE_MemoryQuery q;
    FILE* fp;


    // Zero-fill gap with a fixed size store. The store is the first half of
    // 'area'. The second half detects writes past the end of the store.
    memset(area, 'g', sizeof(area));
    mem.base = area;
    mem.initialEof = 0;
    mem.initialCapacity = 16;
    mem.maximumCapacity = 16;
    mem.options = 0;

    fp = fopen_memory(&mem, "w+");
    assert_not_null(fp);
    assert_int_eq(4, fwrite("abcd", 1, 4, fp));
    assert_int_eq(0, fseek(fp, 24, SEEK_SET));     // EOF moves beyond the store
    assert_eof(fputc('x', fp));                     // no room beyond the store
    rewind(fp);
    memset(buf, 'z', sizeof(buf));
    assert_int_eq(24, fread(buf, 1, sizeof(buf), fp));
    assert_int_eq(0, memcmp(buf, "abcd", 4));
    for (int i = 4; i < 24; i++) {
        assert_int_eq(0, buf[i]);
    }
    assert_int_eq('z', buf[24]);
    for (int i = 16; i < 32; i++) {
        assert_int_eq('g', area[i]);
    }
    fclose(fp);


    // Single-byte reads stop at EOF and not at the end of the store
    memcpy(area, "hello", 5);
    mem.initialEof = 5;
    fp = fopen_memory(&mem, "r");
    assert_not_null(fp);
    for (int i = 0; i < 5; i++) {
        assert_int_eq("hello"[i], fgetc(fp));
    }
    assert_eof(fgetc(fp));
    fclose(fp);


    // ungetc() on an unbuffered stream doesn't seek. ftell() and fread()
    // take the pushed back character into account
    fp = fopen_memory(&mem, "r");
    assert_not_null(fp);
    assert_int_eq('h', fgetc(fp));
    assert_int_eq('X', ungetc('X', fp));
    assert_long_eq(0, ftell(fp));
    assert_int_eq('X', fgetc(fp));
    assert_int_eq('Y', ungetc('Y', fp));
    assert_int_eq(3, fread(buf, 1, 3, fp));
    assert_int_eq(0, memcmp(buf, "Yel", 3));
    fclose(fp);


    // Append mode writes to the end of the file even after a seek
    fp = fopen_memory(&mem, "a+");
    assert_not_null(fp);
    assert_int_eq(0, fseek(fp, 0, SEEK_SET));
    assert_int_eq('!', fputc('!', fp));
    assert_int_eq(0, filemem(fp, &q));
    assert_size_eq(6, q.eof);
    assert_int_eq(0, memcmp(area, "hello!", 6));
    fclose(fp);


    // fseek(SEEK_CUR) on a buffered input stream is relative to the logical
    // position and not to the end of the read-ahead buffer
    fp = fopen_memory(&mem, "r");
    assert_not_null(fp);
    assert_int_eq(0, setvbuf(fp, NULL, _IOFBF, 8));
    assert_int_eq('h', fgetc(fp));                 // reads all 5 bytes into the buffer
    assert_int_eq(0, fseek(fp, 1, SEEK_CUR));
    assert_long_eq(2, ftell(fp));
    assert_int_eq('l', fgetc(fp));
    fclose(fp);


    // ungetc() works with a stream that has no seek callback
    static const FILE_Callbacks cb = {cb_read, NULL, NULL, NULL};
    gCbData = "ab";
    fp = fopen_callbacks(NULL, &cb, "r");
    assert_not_null(fp);
    assert_int_eq('a', fgetc(fp));
    assert_int_eq('a', ungetc('a', fp));
    assert_int_eq('a', fgetc(fp));
    assert_int_eq('b', fgetc(fp));
    assert_eof(fgetc(fp));
    fclose(fp);


    // getline() returns each line including the '\n'. The last line has no '\n'
    static char text[] = "ab\ncd";
    static char text2[] = "x\xE9y";
    FILE_Memory tm;
    char* line = NULL;
    size_t n = 0;

    tm.base = text;
    tm.initialEof = 5;
    tm.initialCapacity = 5;
    tm.maximumCapacity = 5;
    tm.options = 0;
    fp = fopen_memory(&tm, "r");
    assert_not_null(fp);
    assert_ssize_eq(3, getline(&line, &n, fp));
    assert_int_eq(0, strcmp(line, "ab\n"));
    assert_ssize_eq(2, getline(&line, &n, fp));
    assert_int_eq(0, strcmp(line, "cd"));
    assert_true(feof(fp));
    assert_ssize_eq(-1, getline(&line, &n, fp));
    fclose(fp);
    free(line);

    // A NULL line on an empty stream: no buffer is allocated and *n is ignored
    line = NULL;
    n = 12345;
    tm.initialEof = 0;
    fp = fopen_memory(&tm, "r");
    assert_not_null(fp);
    assert_ssize_eq(-1, getline(&line, &n, fp));
    assert_null(line);
    assert_true(feof(fp));
    fclose(fp);

    // A buffer with *n == 0 is grown. A delimiter >= 128 is found
    line = malloc(0);
    n = 0;
    tm.base = text2;
    tm.initialEof = 3;
    tm.initialCapacity = 3;
    tm.maximumCapacity = 3;
    fp = fopen_memory(&tm, "r");
    assert_not_null(fp);
    assert_ssize_eq(2, getdelim(&line, &n, 0xE9, fp));
    assert_int_eq(0, memcmp(line, "x\xE9", 3));
    fclose(fp);
    free(line);


    // asprintf() allocates the string
    char* str = NULL;
    assert_int_eq(2, asprintf(&str, "%d", 42));
    assert_not_null(str);
    assert_int_eq(0, strcmp(str, "42"));
    free(str);
}


// An unlocked stream (mode 'u') works like a regular stream
void unlocked_stream_test(int argc, char *argv[])
{
    static char data[64];
    char buf[16];
    FILE_Memory mem;
    int ival;

    mem.base = data;
    mem.initialEof = 0;
    mem.initialCapacity = sizeof(data);
    mem.maximumCapacity = sizeof(data);
    mem.options = 0;

    FILE* fp = fopen_memory(&mem, "w+u");
    assert_not_null(fp);
    assert_int_eq(0, setvbuf(fp, NULL, _IOFBF, 8));
    assert_not_eof(fputs("Hello\n", fp));
    assert_int_eq('x', putc('x', fp));
    assert_int_eq(5, fprintf(fp, " %d\n", 123));
    assert_size_eq(3, fwrite("abc", 1, 3, fp));
    assert_int_eq(0, fflush(fp));
    assert_int_eq(0, memcmp(data, "Hello\nx 123\nabc", 15));

    rewind(fp);
    assert_not_null(fgets(buf, sizeof(buf), fp));
    assert_int_eq(0, strcmp(buf, "Hello\n"));
    assert_int_eq('x', getc(fp));
    assert_int_eq('x', ungetc('x', fp));
    assert_int_eq(1, fscanf(fp, "x %d", &ival));
    assert_int_eq(123, ival);
    assert_int_eq('\n', getc(fp));
    assert_size_eq(3, fread(buf, 1, sizeof(buf), fp));
    assert_int_eq(0, memcmp(buf, "abc", 3));
    assert_true(feof(fp));
    assert_false(ferror(fp));

    // fflush(NULL) flushes unlocked streams too
    assert_int_eq(0, fseek(fp, 0, SEEK_SET));
    assert_int_eq('J', putc('J', fp));
    assert_int_eq(0, fflush(NULL));
    assert_int_eq('J', data[0]);
    assert_int_eq(0, fclose(fp));

    // The first mode character must be 'r', 'w' or 'a'. The order of the others
    // doesn't matter
    fp = fopen_memory(&mem, "ur");
    assert_null(fp);
    fp = fopen_memory(&mem, "ru+b");
    assert_not_null(fp);
    assert_int_eq(0, fclose(fp));
}
