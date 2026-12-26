// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "systemd.h"
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <ext/stdio.h>
#include <serena/process.h>


#define USER_OPTION     "--user="
#define USER_OPTION_LEN (sizeof(USER_OPTION) - 1)


static int parse_uid(const char* _Nonnull str, uid_t* _Nonnull uid)
{
    char* ep;

    if (*str < '0' || *str > '9') {
        return -1;
    }

    errno = 0;
    const long val = strtol(str, &ep, 10);
    if (errno != 0 || *ep != '\0' || val > INT_MAX) {
        return -1;
    }

    *uid = (uid_t)val;
    return 0;
}

int main(int argc, char *argv[])
{
    uid_t uid;

    if (proc_self() == PID_SYSTEMD) {
        run_system_manager();
        /* NOT REACHED */
    }

    if (argc == 2 && !strncmp(argv[1], USER_OPTION, USER_OPTION_LEN) && parse_uid(&argv[1][USER_OPTION_LEN], &uid) == 0) {
        return run_user_manager(uid);
    }

    fputs("usage: systemd --user=<uid>\n", stderr);
    return EXIT_FAILURE;
}
