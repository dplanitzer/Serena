//
//  stdio_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 1/30/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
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
