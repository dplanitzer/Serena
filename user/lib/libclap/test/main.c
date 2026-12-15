//
//  main.c
//  libclap tests
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <stdlib.h>
#include <stdio.h>
#include <string.h>


extern void clap_cmd_test(int argc, char *argv[]);
extern void clap_enum_test(int argc, char *argv[]);
extern void clap_int_test(int argc, char *argv[]);
extern void clap_long_label_test(int argc, char *argv[]);
extern void clap_required_test(int argc, char *argv[]);
extern void clap_string_array_test(int argc, char *argv[]);
extern void clap_value_test(int argc, char *argv[]);


typedef void (*test_func_t)(int argc, char *argv[]);

typedef struct test {
    const char* name;
    test_func_t func;
} test_t;


static const test_t gTests[] = {
    {"cmd", clap_cmd_test},
    {"enum", clap_enum_test},
    {"int", clap_int_test},
    {"long_label", clap_long_label_test},
    {"required", clap_required_test},
    {"string_array", clap_string_array_test},
    {"value", clap_value_test},

    {"", NULL}
};


int main(int argc, char *argv[])
{
    if (argc < 2) {
        puts("Need a test name, 'all' or 'list'");
        exit(1);
    }

    const char* name = argv[1];
    const test_t* test = gTests;


    if (!strcmp(name, "list")) {
        while(test->func) {
            puts(test->name);
            test++;
        }

        exit(0);
    }

    if (!strcmp(name, "all")) {
        while(test->func) {
            printf("Running Test: %s\n", test->name);
            test->func(argc, argv);
            test++;
        }

        puts("ok");
        exit(0);
    }


    while (test->func) {
        if (!strcmp(test->name, name)) {
            printf("Running Test: %s\n", name);
            test->func(argc, argv);
            puts("ok");
            exit(0);
        }
        test++;
    }

    printf("Unknown test '%s'\n", name);
    exit(1);
}
