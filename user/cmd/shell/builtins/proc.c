// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Args.h"
#include "Utilities.h"
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/proc_event.h>
#include <serena/process.h>

#define STR_BUF_SIZE    256

// How often we check whether a process has ended
#define POLL_INTERVAL_MS    50


enum {
    kProc_Name,
    kProc_Cwd,
    kProc_Uid,
    kProc_Gid,
    kProc_Umask,
    kProc_CmdLine,
    kProc_Environ,
    kProc_Resume,
    kProc_Send,
    kProc_Stop,
    kProc_Suspend
};

typedef struct args {
    int         cmd;
    int         pid;    // This process by default (PROC_SELF)
    const char* event;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("proc <command> ..."),

    ARG_COMMAND("name", cmd, kProc_Name, "[pid]", "Returns the name of the process 'pid'."),
        ARG_POSITIONAL_INT(pid),

    ARG_COMMAND("cwd", cmd, kProc_Cwd, "[pid]", "Returns the current working directory of the process 'pid'."),
        ARG_POSITIONAL_INT(pid),

    ARG_COMMAND("uid", cmd, kProc_Uid, "[pid]", "Returns the user id of the process 'pid'."),
        ARG_POSITIONAL_INT(pid),

    ARG_COMMAND("gid", cmd, kProc_Gid, "[pid]", "Returns the group id of the process 'pid'."),
        ARG_POSITIONAL_INT(pid),

    ARG_COMMAND("umask", cmd, kProc_Umask, "[pid]", "Returns the umask of the process 'pid'."),
        ARG_POSITIONAL_INT(pid),

    ARG_COMMAND("cmdline", cmd, kProc_CmdLine, "[pid]", "Returns the command line arguments of the process 'pid'."),
        ARG_POSITIONAL_INT(pid),

    ARG_COMMAND("environ", cmd, kProc_Environ, "[pid]", "Returns the environment of the process 'pid'."),
        ARG_POSITIONAL_INT(pid),

    ARG_COMMAND("resume", cmd, kProc_Resume, "<pid>", "Resumes the suspended process 'pid'."),
        ARG_REQUIRED_POSITIONAL_INT(pid, "expected a process id"),

    ARG_COMMAND("send", cmd, kProc_Send, "<event> <pid>", "Sends an event to the process 'pid': interrupt, quit, suspend, resume, win-change, cpu-limit, bkg-read or bkg-write."),
        ARG_REQUIRED_POSITIONAL_STRING(event, "expected a process event"),
        ARG_REQUIRED_POSITIONAL_INT(pid, "expected a process id"),

    ARG_COMMAND("stop", cmd, kProc_Stop, "<pid>", "Asks the process 'pid' to quit. Terminates it if it is still running after 2 seconds."),
        ARG_REQUIRED_POSITIONAL_INT(pid, "expected a process id"),

    ARG_COMMAND("suspend", cmd, kProc_Suspend, "<pid>", "Suspends the process 'pid'."),
        ARG_REQUIRED_POSITIONAL_INT(pid, "expected a process id")
);


typedef struct event_name {
    const char* name;
    int         event;
} event_name_t;

static const event_name_t gEventNames[] = {
    {"interrupt",   PROC_EVT_INTERRUPT},
    {"quit",        PROC_EVT_QUIT},
    {"suspend",     PROC_EVT_SUSPEND},
    {"resume",      PROC_EVT_RESUME},
    {"win-change",  PROC_EVT_WIN_CHANGE},
    {"cpu-limit",   PROC_EVT_CPU_LIMIT},
    {"bkg-read",    PROC_EVT_BKG_READ},
    {"bkg-write",   PROC_EVT_BKG_WRITE},
    {NULL,          0}
};


static int print_com_strings(FILE* _Nonnull out, pid_t pid, const proc_basic_info_t* _Nonnull info, int property)
{
    size_t blksiz;

    switch (property) {
        case PROC_PROP_CMDLINE:     blksiz = info->cmdline_size; break;
        case PROC_PROP_ENVIRON:     blksiz = info->env_size; break;
        default:                    return -1;
    }

    char* buf = malloc(blksiz);
    if (buf == NULL) {
        return -1;
    }

    if (proc_property(pid, property, buf, blksiz) != 0) {
        free(buf);
        return -1;
    }


    // The strings are stored back-to-back and the list is terminated by an
    // empty string. Never look past the end of the buffer
    const char* p = buf;
    const char* ep = buf + blksiz;
    while (p < ep) {
        const size_t len = strnlen(p, ep - p);

        // Stop at the terminating empty string or at a string that is not
        // terminated inside the buffer
        if (len == 0 || len == (size_t)(ep - p)) {
            break;
        }

        fputs(p, out);
        fputc('\n', out);
        p += (len + 1);
    }

    free(buf);
    return 0;
}

// Returns the requested process property as the result of the command. Returns false if
// the property can not be retrieved.
static bool proc_op(VM* _Nonnull vm, Frame* _Nonnull f, int cmd, pid_t pid)
{
    proc_basic_info_t basic;
    char buf[STR_BUF_SIZE];

    if (proc_info(pid, PROC_INFO_BASIC, &basic) != 0) {
        return false;
    }

    switch (cmd) {
        case kProc_Name:
        case kProc_Cwd:
            if (proc_property(pid, (cmd == kProc_Name) ? PROC_PROP_NAME : PROC_PROP_CWD, buf, STR_BUF_SIZE) != 0) {
                return false;
            }
            Frame_SetCStringResult(f, buf);
            break;

        case kProc_Uid:
            Frame_SetIntegerResult(f, basic.uid);
            break;

        case kProc_Gid:
            Frame_SetIntegerResult(f, basic.gid);
            break;

        case kProc_Umask:
            Frame_SetIntegerResult(f, basic.umask);
            break;

        case kProc_CmdLine:
            //XXX this should return an array once this is supported by the shell
            return (print_com_strings(vm->out, pid, &basic, PROC_PROP_CMDLINE) == 0) ? true : false;

        case kProc_Environ:
            //XXX this should return an array once this is supported by the shell
            return (print_com_strings(vm->out, pid, &basic, PROC_PROP_ENVIRON) == 0) ? true : false;

        default:
            abort();
            break;
    }

    return true;
}

// Returns 0 if there is no event with this name.
static int get_event(const char* _Nonnull name)
{
    for (const event_name_t* p = gEventNames; p->name; p++) {
        if (!strcmp(p->name, name)) {
            return p->event;
        }
    }
    return 0;
}

// Asks the process to quit and waits until it has ended. Terminates it if it takes too long.
// Ctrl-C ends the waiting. Returns false if the process can not be stopped.
static bool stop_process(VM* _Nonnull vm, pid_t pid)
{
    nanotime_t now, timeout, deadline, interval;
    proc_basic_info_t info;
    bool isForced = false;

    if (proc_sendevent(PROC_TARGET_PROCESS, pid, PROC_EVT_QUIT) != 0) {
        return false;
    }
    if (proc_info(pid, PROC_INFO_BASIC, &info) == 0 && info.run_state == PROC_STATE_SUSPENDED) {
        // It would not be able to react to the event otherwise
        (void)proc_resume(pid);
    }

    (void)clock_time(CLOCK_MONOTONIC, &now);
    nanotime_from_ms(&timeout, QUIT_TIMEOUT_MS);
    nanotime_add(&deadline, &now, &timeout);
    nanotime_from_ms(&interval, POLL_INTERVAL_MS);

    // The process isn't necessarily our child. So we can't wait for it with proc_waitchild(). It
    // stays around as a zombie until its parent has picked up the exit status
    while (proc_info(pid, PROC_INFO_BASIC, &info) == 0 && info.run_state != PROC_STATE_TERMINATED) {
        if (Interrupt_IsRaised(&vm->interrupt)) {
            break;
        }

        (void)clock_time(CLOCK_MONOTONIC, &now);
        if (!isForced && nanotime_ge(&now, &deadline)) {
            if (proc_terminate(pid) != 0) {
                // It is fine if it has ended in the meantime
                return (errno == ESRCH) ? true : false;
            }
            isForced = true;
        }
        Interrupt_Sleep(&vm->interrupt, &interval);
    }

    return true;
}

int cmd_proc(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};
    int event = 0;
    bool isOk;

    if (!Frame_ParseArgs(vm, f, params, &args)) {
        return 0;
    }

    switch (args.cmd) {
        case kProc_Send:
            event = get_event(args.event);
            if (event == 0) {
                Frame_SetError(f, "unknown process event '%s'", args.event);
                return 0;
            }
            isOk = (proc_sendevent(PROC_TARGET_PROCESS, args.pid, event) == 0) ? true : false;
            break;

        case kProc_Stop:
        case kProc_Suspend:
            // Nobody would resume an interactive shell. Use 'exit' to end the shell
            if (args.pid == PROC_SELF || args.pid == proc_self()) {
                Frame_SetError(f, "can not %s the shell", (args.cmd == kProc_Stop) ? "stop" : "suspend");
                return 0;
            }
            isOk = (args.cmd == kProc_Stop) ? stop_process(vm, args.pid) : (proc_suspend(args.pid) == 0);
            break;

        case kProc_Resume:
            isOk = (proc_resume(args.pid) == 0) ? true : false;
            break;

        default:
            isOk = proc_op(vm, f, args.cmd, args.pid);
            break;
    }

    if (!isOk) {
        Frame_SetError(f, "%d: %s", args.pid, shell_strerror(errno));
    }

    return 0;
}
