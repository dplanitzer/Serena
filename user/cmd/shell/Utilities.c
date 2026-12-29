// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Utilities.h"
#include "Foreground.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <readline.h>
#include <ext/limits.h>
#include <ext/nanotime.h>
#include <ext/stdio.h>
#include <serena/clock.h>
#include <serena/file.h>
#include <serena/proc_event.h>
#include <serena/process.h>
#include <serena/vcpu.h>


void command_error(const char* _Nonnull cmd, const char* _Nonnull format, ...)
{
    const char* sp = strrchr(cmd, '/');
    va_list ap;

    fiprintf(stderr, "%s: ", (sp) ? sp + 1 : cmd);
    va_start(ap, format);
    vfiprintf(stderr, format, ap);
    va_end(ap);
    fputc('\n', stderr);
}

void print_error(const char* _Nonnull proc_name, const char* _Nullable path, int err)
{
    const char* errstr = shell_strerror(err);

    if (path && *path != '\0') {
        command_error(proc_name, "%s: %s", path, errstr);
    }
    else {
        command_error(proc_name, "%s", errstr);
    }
}

const char* char_to_ascii(char ch, char buf[3])
{
    const unsigned char uch = (unsigned char)ch;

    if (isprint(uch)) {
        buf[0] = ch;
        buf[1] = '\0';
    }
    else {
        // Control characters in caret notation; DEL is ^?. Other non-printable
        // characters are shown as '?'
        buf[0] = '^';
        buf[1] = (uch < 0x20) ? (char)(uch + 64) : '?';
        buf[2] = '\0';
        if (uch > 0x7f) {
            buf[0] = '?';
            buf[1] = '\0';
        }
    }

    return buf;
}

FILE* _Nullable open_file(dir_t _Nullable wd, const char* _Nonnull path, const char* _Nonnull mode)
{
    if (wd == NULL) {
        return fopen(path, mode);
    }

    const int fd = (*mode == 'r') ? fs_open(wd, path, O_RDONLY)
        : fs_create_file(wd, path, O_WRONLY | ((*mode == 'a') ? O_APPEND : O_TRUNC), 0666);
    if (fd < 0) {
        return NULL;
    }

    FILE* fp = fdopen(fd, mode);
    if (fp == NULL) {
        const int err = errno;

        (void)fd_close(fd);
        errno = err;
    }
    return fp;
}

int read_contents_of_file(dir_t _Nullable wd, const char* _Nonnull path, char* _Nullable * _Nonnull pOutText, size_t* _Nullable pOutLength)
{
    fs_attr_t attr;
    
    const int fd = fs_open(wd, path, O_RDONLY);
    if (fd < 0) {
        return EOF;
    }

    if (fd_attr(fd, &attr) < 0) {
        fd_close(fd);
        return EOF;
    }

    if (attr.size > (off_t)SSIZE_MAX) {
        errno = E2BIG;
        fd_close(fd);
        return EOF;
    }

    const size_t fileSize = (size_t)attr.size;
    char* text = malloc(fileSize + 1);
    int r;

    if (fd_read(fd, text, fileSize) == fileSize) {
        text[fileSize] = '\0';

        *pOutText = text;
        if (pOutLength) {
            // Length of the text excluding the trailing nul
            *pOutLength = fileSize;
        }
        r = 0;
    }
    else {
        free(text);
        r = EOF;
    }
    fd_close(fd);

    return r;
}

bool confirm_prompt(Interrupt* _Nonnull interrupt, const char* _Nonnull prompt)
{
    static const char suffix[] = " (y/n) ";
    rl_create_info_t info;
    bool isDone = false;
    bool isConfirmed = false;
    const size_t promptLen = strlen(prompt);
    char* text = malloc(promptLen + sizeof(suffix));

    memcpy(text, prompt, promptLen);
    memcpy(&text[promptLen], suffix, sizeof(suffix));

    info.tag = RL_CREATE_STRUCT_TAG;
    info.flags = RL_FLAG_EOF_ALWAYS;
    info.x = 0;
    info.width = RL_SCREEN_WIDTH;
    info.max_history_count = 0;
    info.prompt = text;
    info.term = NULL;

    rl_t lineReader = rl_create(&info);

    // Ctrl-C and Ctrl-D have to reach the line reader. A signal wouldn't wake it up
    Foreground_Suspend();
    while (!isDone) {
        const char* line = rl_readline(lineReader);

        switch (rl_status(lineReader)) {
            case RL_STATUS_OK:
                if (!strcmp(line, "y") || !strcmp(line, "Y")) {
                    isConfirmed = true;
                    isDone = true;
                }
                else if (!strcmp(line, "n") || !strcmp(line, "N")) {
                    isDone = true;
                }
                break;

            case RL_STATUS_CANCELLED:
                Interrupt_Raise(interrupt);
                isDone = true;
                break;

            default:
                isDone = true;
                break;
        }
        putchar('\n');
    }
    Foreground_Resume();

    rl_destroy(lineReader);
    free(text);

    return isConfirmed;
}

int notify_session_leader(int event)
{
    proc_ids_info_t info;

    if (proc_info(PROC_SELF, PROC_INFO_IDS, &info) != 0) {
        return -1;
    }

    // A session is identified by the pid of its leader. Note that PROC_TARGET_SESSION
    // would send the event to every process in the session
    return proc_sendevent(PROC_TARGET_PROCESS, info.sid, event);
}

_Noreturn void wait_forever(void)
{
    for (;;) {
        (void)clock_sleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &NANOTIME_INF);
    }
}

const char* _Nullable stack_limit(void)
{
    vcpu_stack_info_t info;

    if (vcpu_info(vcpu_self(), VCPU_INFO_STACK, &info) != 0) {
        return NULL;
    }

    return (const char*)info.base_ptr + STACK_RESERVE;
}

bool is_stack_low(const char* _Nullable limit)
{
    // The stack grows down
    volatile char here = 0;

    return ((uintptr_t)&here < (uintptr_t)limit) ? true : false;
}
