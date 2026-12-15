//
//  clap_tests.c
//  libclap tests
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <clap.h>
#include "asserts.h"


#define ARGC(__args) ((int)(sizeof(__args) / sizeof(__args[0])))

// clap_parse() returns EXIT_SUCCESS on success and EXIT_FAILURE | 0x100 on a
// syntax or semantic error (with clap_option_no_exit)
#define assert_parse_ok(__params, __args) \
    assert_int_eq(EXIT_SUCCESS, clap_parse(clap_option_no_exit, __params, ARGC(__args), __args))
#define assert_parse_fail(__params, __args) \
    assert_int_eq(0x100 | EXIT_FAILURE, clap_parse(clap_option_no_exit, __params, ARGC(__args), __args))


static bool         gBool;
static int          gInt;
static int          gInt2;
static const char*  gStr;
static const char*  gCmd;
static clap_string_array_t  gArray;

static const char* gColors[] = {"red", "green", NULL};


static int parse_number(const char* _Nonnull proc_name, const struct clap_param_t* _Nonnull param, unsigned int eo, const char* _Nonnull arg)
{
    if (*arg < '0' || *arg > '9') {
        clap_param_error(proc_name, param, eo, "expected a number");
        return EXIT_FAILURE;
    }

    *(int*)param->value = atoi(arg);
    return EXIT_SUCCESS;
}


////////////////////////////////////////////////////////////////////////////////
// clap_cmd_test

static CLAP_DECL(cmd_params,
    CLAP_REQUIRED_COMMAND("size", &gCmd, "<path>", "size of a file"),
        CLAP_POSITIONAL_STRING(&gStr),
    CLAP_REQUIRED_COMMAND("uid", &gCmd, "<path>", "owner of a file"),
        CLAP_POSITIONAL_STRING(&gStr)
);

void clap_cmd_test(int argc, char *argv[])
{
    const char* a1[] = {"t"};
    const char* a2[] = {"t", "uid", "/a"};
    const char* a3[] = {"t", "foo"};

    // A missing required command is an error
    assert_parse_fail(cmd_params, a1);

    gCmd = ""; gStr = "";
    assert_parse_ok(cmd_params, a2);
    assert_true(!strcmp(gCmd, "uid"));
    assert_true(!strcmp(gStr, "/a"));

    assert_parse_fail(cmd_params, a3);
}


////////////////////////////////////////////////////////////////////////////////
// clap_enum_test

static CLAP_DECL(enum_params,
    CLAP_ENUM('c', "color", &gInt, gColors, "a color"),
    CLAP_POSITIONAL_ENUM(&gInt2, gColors)
);

void clap_enum_test(int argc, char *argv[])
{
    const char* a1[] = {"t", "--color", "green", "red"};
    const char* a2[] = {"t", "--color", "blue"};
    const char* a3[] = {"t", "--color"};
    const char* a4[] = {"t", "blue"};

    gInt = -1; gInt2 = -1;
    assert_parse_ok(enum_params, a1);
    assert_int_eq(1, gInt);
    assert_int_eq(0, gInt2);

    // The parameter's value pointer must be restored on errors
    assert_parse_fail(enum_params, a2);
    assert_ptr_eq(&gInt, enum_params[0].value);
    assert_parse_fail(enum_params, a3);
    assert_ptr_eq(&gInt, enum_params[0].value);

    // Errors in positional parameters are reported
    assert_parse_fail(enum_params, a4);
    assert_ptr_eq(&gInt2, enum_params[1].value);
}


////////////////////////////////////////////////////////////////////////////////
// clap_int_test

static CLAP_DECL(int_params,
    CLAP_INT('n', "count", &gInt, "a number")
);

void clap_int_test(int argc, char *argv[])
{
    const char* a1[] = {"t", "--count", "42"};
    const char* a2[] = {"t", "-n", "-7"};
    const char* a3[] = {"t", "--count=13"};
    const char* a4[] = {"t", "--count", "abc"};
    const char* a5[] = {"t", "--count", "12x"};
    const char* a6[] = {"t", "--count="};
    const char* a7[] = {"t", "--count", "99999999999"};

    assert_parse_ok(int_params, a1);
    assert_int_eq(42, gInt);
    assert_parse_ok(int_params, a2);
    assert_int_eq(-7, gInt);
    assert_parse_ok(int_params, a3);
    assert_int_eq(13, gInt);

    // Invalid integers are errors and leave the value alone
    assert_parse_fail(int_params, a4);
    assert_parse_fail(int_params, a5);
    assert_parse_fail(int_params, a6);
    assert_parse_fail(int_params, a7);
    assert_int_eq(13, gInt);
}


////////////////////////////////////////////////////////////////////////////////
// clap_long_label_test

static CLAP_DECL(long_label_params,
    CLAP_BOOL('v', "verbose", &gBool, "verbose output"),
    CLAP_STRING('\0', "no-cache", &gStr, "a string option whose name starts with 'no-'")
);

void clap_long_label_test(int argc, char *argv[])
{
    const char* a1[] = {"t", "--no-cache", "foo"};
    const char* a2[] = {"t", "--verbose", "--no-verbose"};
    const char* a3[] = {"t", "--no-no-cache", "foo"};
    const char* a4[] = {"t", "--no-xyz"};
    const char* a5[] = {"t", "--no-"};

    gStr = "";
    assert_parse_ok(long_label_params, a1);
    assert_true(!strcmp(gStr, "foo"));

    gBool = true;
    assert_parse_ok(long_label_params, a2);
    assert_false(gBool);

    // --no- only applies to booleans
    assert_parse_fail(long_label_params, a3);
    assert_parse_fail(long_label_params, a4);
    assert_parse_fail(long_label_params, a5);
}


////////////////////////////////////////////////////////////////////////////////
// clap_required_test

static CLAP_DECL(req_value_params,
    CLAP_REQUIRED_VALUE('m', "mode", &gInt, parse_number, "a mode")
);

static CLAP_DECL(req_short_params,
    CLAP_REQUIRED_INT('x', "", &gInt, "an x value")
);

static CLAP_DECL(req_pos_params,
    CLAP_REQUIRED_POSITIONAL_STRING(&gStr, "100% sure that a path is required")
);

void clap_required_test(int argc, char *argv[])
{
    const char* a1[] = {"t"};
    const char* a2[] = {"t", "-m", "5"};

    // Required value parameters are enforced
    assert_parse_fail(req_value_params, a1);
    gInt = 0;
    assert_parse_ok(req_value_params, a2);
    assert_int_eq(5, gInt);

    // Expected output: "t: required option '-x' missing"
    assert_parse_fail(req_short_params, a1);

    // Expected output: "t: 100% sure that a path is required"
    assert_parse_fail(req_pos_params, a1);
}


////////////////////////////////////////////////////////////////////////////////
// clap_string_array_test

static CLAP_DECL(array_params,
    CLAP_STRING_ARRAY('f', "files", &gArray, "a list of files"),
    CLAP_BOOL('v', "verbose", &gBool, "verbose output")
);

void clap_string_array_test(int argc, char *argv[])
{
    const char* a1[] = {"t", "--files", "a", "b", "-v"};
    const char* a2[] = {"t", "--files", "a", "--", "-v"};
    const char* a3[] = {"t", "--files", "--"};
    const char* a4[] = {"t", "--files", "-v"};

    gBool = false;
    assert_parse_ok(array_params, a1);
    assert_size_eq(2, gArray.count);
    assert_true(!strcmp(gArray.strings[0], "a"));
    assert_true(!strcmp(gArray.strings[1], "b"));
    assert_true(gBool);

    // Everything after '--' is a value
    gBool = false;
    assert_parse_ok(array_params, a2);
    assert_size_eq(2, gArray.count);
    assert_true(!strcmp(gArray.strings[0], "a"));
    assert_true(!strcmp(gArray.strings[1], "-v"));
    assert_false(gBool);

    // An array needs at least one string
    assert_parse_fail(array_params, a3);
    assert_parse_fail(array_params, a4);
}


////////////////////////////////////////////////////////////////////////////////
// clap_value_test

static CLAP_DECL(value_params,
    CLAP_VALUE('m', "mode", &gInt, parse_number, "a mode"),
    CLAP_POSITIONAL_VALUE(&gInt2, parse_number)
);

void clap_value_test(int argc, char *argv[])
{
    const char* a1[] = {"t", "--mode", "5", "7"};
    const char* a2[] = {"t", "x"};

    gInt = 0; gInt2 = 0;
    assert_parse_ok(value_params, a1);
    assert_int_eq(5, gInt);
    assert_int_eq(7, gInt2);

    // A failing value function of a positional parameter is reported
    assert_parse_fail(value_params, a2);
}
