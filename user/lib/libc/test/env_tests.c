//
//  env_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 12/13/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "asserts.h"


void env_test(int argc, char *argv[])
{
    static char e1[] = "CT_C=x=y";
    static char e2[] = "=x";
    static char e3[] = "CT_D=5";
    static char* myenv[] = {e3, NULL};


    // setenv(), getenv()
    assert_int_eq(0, setenv("CT_A", "1", 1));
    assert_int_eq(0, setenv("CT_B", "2", 1));
    assert_int_eq(0, strcmp(getenv("CT_A"), "1"));

    // overwrite == 0 keeps the existing value
    assert_int_eq(0, setenv("CT_A", "x", 0));
    assert_int_eq(0, strcmp(getenv("CT_A"), "1"));

    // overwrite != 0 replaces it
    assert_int_eq(0, setenv("CT_A", "3", 1));
    assert_int_eq(0, strcmp(getenv("CT_A"), "3"));


    // unsetenv() followed by setenv() of a new variable
    assert_int_eq(0, unsetenv("CT_A"));
    assert_null(getenv("CT_A"));
    assert_int_eq(0, setenv("CT_C", "4", 1));
    assert_int_eq(0, strcmp(getenv("CT_C"), "4"));
    assert_int_eq(0, strcmp(getenv("CT_B"), "2"));


    // An empty value sets the variable to the empty string
    assert_int_eq(0, setenv("CT_B", "", 1));
    assert_not_null(getenv("CT_B"));
    assert_int_eq(0, strcmp(getenv("CT_B"), ""));


    // putenv(): the name ends at the first '='
    assert_int_eq(0, putenv(e1));
    assert_int_eq(0, strcmp(getenv("CT_C"), "x=y"));


    // Invalid names
    assert_nok(EINVAL, setenv("", "1", 1));
    assert_nok(EINVAL, setenv("CT_A=B", "1", 1));
    assert_nok(EINVAL, unsetenv(""));
    assert_nok(EINVAL, putenv(e2));


    // A table that the program assigned to environ is copied and not modified
    // or freed
    char** old_environ = environ;
    environ = myenv;
    assert_int_eq(0, strcmp(getenv("CT_D"), "5"));
    assert_int_eq(0, setenv("CT_E", "6", 1));
    assert_int_eq(0, strcmp(getenv("CT_D"), "5"));
    assert_int_eq(0, strcmp(getenv("CT_E"), "6"));
    assert_null(myenv[1]);
    environ = old_environ;


    unsetenv("CT_B");
    unsetenv("CT_C");
}
