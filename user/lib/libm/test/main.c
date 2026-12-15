//
//  main.c
//  libm tests
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <stdlib.h>
#include <stdio.h>
#include <string.h>


extern void fenv_arith_test(int argc, char *argv[]);
extern void fenv_env_test(int argc, char *argv[]);
extern void fenv_except_test(int argc, char *argv[]);
extern void fenv_flag_test(int argc, char *argv[]);
extern void fenv_round_test(int argc, char *argv[]);
extern void fenv_traps_test(int argc, char *argv[]);
extern void m_bsd_test(int argc, char *argv[]);
extern void m_ldexp_test(int argc, char *argv[]);
extern void m_long_double_test(int argc, char *argv[]);
extern void m_nexttoward_test(int argc, char *argv[]);
extern void m_types_test(int argc, char *argv[]);


typedef void (*test_func_t)(int argc, char *argv[]);

typedef struct test {
    const char* name;
    test_func_t func;
} test_t;


static const test_t gTests[] = {
    {"bsd", m_bsd_test},
    {"fenv_arith", fenv_arith_test},
    {"fenv_env", fenv_env_test},
    {"fenv_except", fenv_except_test},
    {"fenv_flag", fenv_flag_test},
    {"fenv_round", fenv_round_test},
    {"fenv_traps", fenv_traps_test},
    {"ldexp", m_ldexp_test},
    {"long_double", m_long_double_test},
    {"nexttoward", m_nexttoward_test},
    {"types", m_types_test},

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
