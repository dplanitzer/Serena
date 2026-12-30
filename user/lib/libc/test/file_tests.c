// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include <ctype.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <serena/filesystem.h>
#include "asserts.h"


void overwrite_file_test(int argc, char *argv[])
{
    FILE* fp = NULL;

    printf("overwrite: /Users/admin/while.sh\n");

    fp = fopen("/Users/admin/while.sh", "rb+");
    assert_not_null(fp);
    
    setvbuf(fp, NULL, _IONBF, 0);

    const char* str = "HELLO";
    const size_t r = fwrite(str, strlen(str), 1, fp);
    assert_size_eq(1, r);

    fclose(fp);

    // The new data has to make it to the disk
    assert_ok(fs_sync());
}
