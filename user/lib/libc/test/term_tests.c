// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/evm.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/proc_event.h>
#include <serena/proc_spawn.h>
#include <serena/proc_waitchild.h>
#include <serena/process.h>
#include <serena/signal.h>
#include <serena/tty.h>
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include "asserts.h"

#define CTEST_PATH  "/Users/admin/ctest"
#define CTRL_C      "\003"


// These tests play the role of the terminal controller (consoled).

static void expect_input(int app, const char* _Nonnull str)
{
    char buf[32];
    const ssize_t len = strlen(str);

    assert_ssize_eq(len, fd_read(app, buf, sizeof(buf)));
    assert_int_eq(0, memcmp(buf, str, len));
}


////////////////////////////////////////////////////////////////////////////////
// term_test

#define BIG_WRITE_SIZE  5000

static char gBigBuf[BIG_WRITE_SIZE];
static volatile ssize_t gBigResult;
static volatile int gEofResult;

// Writes more than what fits in the output buffer
static void big_writer(void* _Nullable arg)
{
    gBigResult = fd_write((int)arg, gBigBuf, BIG_WRITE_SIZE);
}

static volatile int gDrainResult;
static volatile int gDrainErrno;

// Waits until the pending output has been read
static void drainer(void* _Nullable arg)
{
    const int r = tty_drain((int)arg);

    gDrainErrno = (r == 0) ? 0 : errno;
    gDrainResult = r;
}

// Waits for input until the terminal is hung up
static void eof_reader(void* _Nullable arg)
{
    char b;

    gEofResult = (int)fd_read((int)arg, &b, 1);
}

void term_test(int argc, char *argv[])
{
    char path[16], path2[16], buf[600];
    tty_bounds_t scr;
    nanotime_t now, delay, deadline;
    ssize_t nread;
    vcpu_attr_t attr;


    // tty_create() is the only way to create a terminal
    errno = 0;
    assert_int_eq(-1, fs_open(NULL, "/tty/new", O_RDWR));
    assert_int_eq(ENOENT, errno);


    // Every open creates another terminal
    const int ctl = tty_create(path, sizeof(path), TTY_DFLT_PERMS);
    assert_int_ge(0, ctl);
    const int ctl2 = tty_create(path2, sizeof(path2), TTY_DFLT_PERMS);
    assert_int_ge(0, ctl2);
    assert_true(strcmp(path, path2) != 0);
    assert_ok(fd_close(ctl2));
    errno = 0;
    assert_int_eq(-1, fs_open(NULL, path2, O_RDWR));
    assert_int_eq(ENOENT, errno);

    const int app = fs_open(NULL, path, O_RDWR);
    assert_int_ge(0, app);
    assert_int_eq(FD_TYPE_TERMINAL, fd_type(app));
    assert_int_eq(FD_TYPE_DEVICE, fd_type(ctl));
    assert_int_eq(1, tty_iscntl(ctl));
    assert_int_eq(0, tty_iscntl(app));
    assert_int_eq(0, strncmp(path, "/tty/", 5));


    // The path must fit in the buffer including the trailing '\0'
    errno = 0;
    assert_int_eq(-1, tty_create(path2, 0, TTY_DFLT_PERMS));
    assert_int_eq(ERANGE, errno);
    path2[0] = 'x';
    errno = 0;
    assert_int_eq(-1, tty_create(path2, 6, TTY_DFLT_PERMS));
    assert_int_eq(ERANGE, errno);
    assert_char_eq('\0', path2[0]);


    // Output
    assert_ssize_eq(5, fd_write(app, "hello", 5));
    assert_ssize_eq(5, fd_read(ctl, buf, sizeof(buf)));
    assert_int_eq(0, memcmp(buf, "hello", 5));

    errno = 0;
    assert_ssize_eq(-1, tty_read_output(ctl, &NANOTIME_ZERO, buf, sizeof(buf)));
    assert_int_eq(EAGAIN, errno);

    nanotime_from_ms(&delay, 50);
    assert_ok(clock_time(CLOCK_MONOTONIC, &now));
    nanotime_add(&deadline, &now, &delay);
    errno = 0;
    assert_ssize_eq(-1, tty_read_output(ctl, &deadline, buf, sizeof(buf)));
    assert_int_eq(ETIMEDOUT, errno);
    assert_ok(clock_time(CLOCK_MONOTONIC, &now));
    assert_true(nanotime_ge(&now, &deadline));

    assert_ssize_eq(2, fd_write(app, "ab", 2));
    assert_ssize_eq(2, tty_read_output(ctl, &NANOTIME_INF, buf, sizeof(buf)));
    assert_int_eq(0, memcmp(buf, "ab", 2));


    // Input
    assert_ssize_eq(3, fd_write(ctl, "\033[A", 3));
    expect_input(app, "\033[A");

    assert_int_eq(0, fd_setflags(app, FD_FOP_ADD, O_NONBLOCK));
    errno = 0;
    assert_ssize_eq(-1, fd_read(app, buf, 1));
    assert_int_eq(EAGAIN, errno);


    // Input that doesn't fit is dropped as a whole and the controller doesn't
    // block
    memset(buf, 'x', sizeof(buf));
    assert_ssize_eq(510, fd_write(ctl, buf, 510));
    assert_ssize_eq(3, fd_write(ctl, "\033[A", 3));
    assert_ssize_eq(1, fd_write(ctl, "y", 1));
    assert_ssize_eq(511, fd_read(app, buf, sizeof(buf)));
    assert_char_eq('x', buf[509]);
    assert_char_eq('y', buf[510]);


    // Ctrl-C is ordinary input if there is no foreground process group
    assert_int_eq(0, tty_foreground(app));
    assert_ssize_eq(3, fd_write(ctl, "a" CTRL_C "b", 3));
    expect_input(app, "a" CTRL_C "b");


    // Screen size
    scr.columns = 0;
    scr.rows = 10;
    errno = 0;
    assert_int_eq(-1, tty_setbounds(ctl, &scr));
    assert_int_eq(EINVAL, errno);
    scr.columns = 77;
    assert_ok(tty_setbounds(ctl, &scr));
    scr.columns = 0;
    scr.rows = 0;
    assert_ok(tty_bounds(app, &scr));
    assert_int_eq(77, scr.columns);
    assert_int_eq(10, scr.rows);


    // A big write blocks until the controller has read enough
    assert_int_eq(O_NONBLOCK, fd_setflags(app, FD_FOP_REMOVE, O_NONBLOCK));
    for (int i = 0; i < BIG_WRITE_SIZE; i++) {
        gBigBuf[i] = (char)i;
    }
    vcpu_attr_init(&attr);
    assert_not_null(vcpu_acquire(big_writer, (void*)app, &attr));

    int count = 0;
    while (count < BIG_WRITE_SIZE) {
        nread = fd_read(ctl, buf, sizeof(buf));
        assert_true(nread > 0);

        for (ssize_t i = 0; i < nread; i++) {
            assert_char_eq((char)count, buf[i]);
            count++;
        }
    }
    clock_sleep(CLOCK_MONOTONIC, 0, &delay);
    assert_ssize_eq(BIG_WRITE_SIZE, gBigResult);


    // Drain returns right away if there's no output
    assert_ok(tty_drain(app));

    // Drain waits until all output has been read
    assert_ssize_eq(4, fd_write(app, "abcd", 4));
    gDrainResult = -2;
    assert_not_null(vcpu_acquire(drainer, (void*)app, &attr));
    clock_sleep(CLOCK_MONOTONIC, 0, &delay);
    assert_int_eq(-2, gDrainResult);
    assert_ssize_eq(3, fd_read(ctl, buf, 3));
    clock_sleep(CLOCK_MONOTONIC, 0, &delay);
    assert_int_eq(-2, gDrainResult);

    // Output that is written after the drain has started doesn't extend the wait
    assert_ssize_eq(2, fd_write(app, "ef", 2));
    assert_ssize_eq(1, fd_read(ctl, buf, 1));
    clock_sleep(CLOCK_MONOTONIC, 0, &delay);
    assert_int_eq(0, gDrainResult);
    assert_ssize_eq(2, fd_read(ctl, buf, sizeof(buf)));
    assert_int_eq(0, memcmp(buf, "ef", 2));

    // Discarding the output ends a drain
    assert_ssize_eq(4, fd_write(app, "abcd", 4));
    gDrainResult = -2;
    assert_not_null(vcpu_acquire(drainer, (void*)app, &attr));
    clock_sleep(CLOCK_MONOTONIC, 0, &delay);
    assert_int_eq(-2, gDrainResult);
    assert_ok(tty_discard(app, TTY_DISCARD_OUTPUT));
    clock_sleep(CLOCK_MONOTONIC, 0, &delay);
    assert_int_eq(0, gDrainResult);
    assert_ssize_eq(1, fd_read(ctl, buf, sizeof(buf)));
    assert_char_eq(24, buf[0]);


    // Discard input only
    assert_ssize_eq(2, fd_write(app, "ab", 2));
    assert_ssize_eq(2, fd_write(ctl, "xy", 2));
    assert_ok(tty_discard(app, TTY_DISCARD_INPUT));
    assert_ssize_eq(1, fd_write(ctl, "z", 1));
    expect_input(app, "z");
    assert_ssize_eq(2, fd_read(ctl, buf, sizeof(buf)));
    assert_int_eq(0, memcmp(buf, "ab", 2));

    // Discard output only
    assert_ssize_eq(2, fd_write(app, "ab", 2));
    assert_ssize_eq(2, fd_write(ctl, "xy", 2));
    assert_ok(tty_discard(app, TTY_DISCARD_OUTPUT));
    expect_input(app, "xy");
    assert_ssize_eq(1, fd_read(ctl, buf, sizeof(buf)));
    assert_char_eq(24, buf[0]);

    // No CAN if there is no output to discard
    assert_ok(tty_discard(app, TTY_DISCARD_INPUT | TTY_DISCARD_OUTPUT));
    errno = 0;
    assert_ssize_eq(-1, tty_read_output(ctl, &NANOTIME_ZERO, buf, sizeof(buf)));
    assert_int_eq(EAGAIN, errno);

    // Invalid masks
    errno = 0;
    assert_int_eq(-1, tty_discard(app, 0));
    assert_int_eq(EINVAL, errno);
    errno = 0;
    assert_int_eq(-1, tty_discard(app, 4 | TTY_DISCARD_INPUT));
    assert_int_eq(EINVAL, errno);

    // Input requires read access and output requires write access
    const int app_rd = fs_open(NULL, path, O_RDONLY);
    assert_int_ge(0, app_rd);
    assert_ok(tty_discard(app_rd, TTY_DISCARD_INPUT));
    errno = 0;
    assert_int_eq(-1, tty_discard(app_rd, TTY_DISCARD_INPUT | TTY_DISCARD_OUTPUT));
    assert_int_eq(EBADF, errno);
    errno = 0;
    assert_int_eq(-1, tty_drain(app_rd));
    assert_int_eq(EBADF, errno);
    assert_ok(fd_close(app_rd));


    // Closing the controller hangs up the terminal and wakes the readers and drainers
    gEofResult = -2;
    assert_not_null(vcpu_acquire(eof_reader, (void*)app, &attr));
    clock_sleep(CLOCK_MONOTONIC, 0, &delay);
    assert_int_eq(-2, gEofResult);
    assert_ssize_eq(2, fd_write(app, "ab", 2));
    gDrainResult = -2;
    assert_not_null(vcpu_acquire(drainer, (void*)app, &attr));
    clock_sleep(CLOCK_MONOTONIC, 0, &delay);
    assert_int_eq(-2, gDrainResult);
    assert_ok(fd_close(ctl));
    clock_sleep(CLOCK_MONOTONIC, 0, &delay);
    assert_int_eq(0, gEofResult);
    assert_int_eq(-1, gDrainResult);
    assert_int_eq(EIO, gDrainErrno);

    errno = 0;
    assert_ssize_eq(-1, fd_write(app, "x", 1));
    assert_int_eq(EIO, errno);
    errno = 0;
    assert_int_eq(-1, fs_open(NULL, path, O_RDWR));
    assert_int_eq(ENOENT, errno);
    assert_ok(fd_close(app));
}


////////////////////////////////////////////////////////////////////////////////
// term_int_test

// Doesn't read its input and never returns to the kernel on its own
void term_child_test(int argc, char *argv[])
{
    puts("ready");

    for (;;) {
    }
}

// Creates a suspended child in a process group of its own that executes the test 'name'
static pid_t spawn_child(int app, const char* _Nonnull name)
{
    proc_spawnattr_t attr;
    proc_spawn_actions_t actions;
    proc_spawnres_t res;
    const char* argv2[3];

    argv2[0] = "ctest";
    argv2[1] = name;
    argv2[2] = NULL;

    assert_ok(proc_spawnattr_init(&attr));
    proc_spawnattr_setobserved(&attr, true);
    assert_ok(proc_spawnattr_settype(&attr, SPAWN_GROUP_LEADER));
    proc_spawnattr_setsuspended(&attr, true);
    assert_ok(proc_spawn_actions_init(&actions));
    assert_ok(proc_spawn_actions_share_fd(&actions, app, FD_STDIN));
    assert_ok(proc_spawn_actions_share_fd(&actions, app, FD_STDOUT));
    assert_ok(proc_spawn_actions_share_fd(&actions, app, FD_STDERR));
    assert_ok(proc_spawn(NULL, CTEST_PATH, argv2, NULL, &attr, &actions, &res));
    assert_ok(proc_spawn_actions_destroy(&actions));
    assert_ok(proc_spawnattr_destroy(&attr));

    return res.pid;
}

// Starts the child in a process group of its own, makes this group the foreground
// process group and waits until the child is running
static pid_t start_child(int ctl, int app)
{
    char buf[64];
    size_t len = 0;

    // The child is suspended until its group is the foreground process group
    const pid_t pid = spawn_child(app, "term_child");
    assert_ok(tty_setforeground(app, pid));
    assert_int_eq(pid, tty_foreground(app));
    assert_ok(proc_resume(pid));

    buf[0] = '\0';
    while (strstr(buf, "ready") == NULL) {
        assert_true(len < sizeof(buf) - 1);
        const ssize_t nread = fd_read(ctl, &buf[len], sizeof(buf) - 1 - len);
        assert_true(nread > 0);
        len += nread;
        buf[len] = '\0';
    }

    return pid;
}

// Checks the type, the owner and the permissions of the application end of a terminal
static void expect_perms(const char* _Nonnull path, fs_perms_t perms)
{
    proc_user_info_t info;
    fs_attr_t attr;

    assert_ok(proc_info(PROC_SELF, PROC_INFO_USER, &info));
    assert_ok(fs_attr(NULL, path, &attr));
    assert_true(attr.file_type == FS_FTYPE_TTY);
    assert_true(attr.uid == info.uid);
    assert_true(attr.gid == info.gid);
    assert_true(attr.permissions == perms);
}

void term_perms_test(int argc, char *argv[])
{
    char path[16];

    // The terminal belongs to its creator
    int ctl = tty_create(path, sizeof(path), TTY_DFLT_PERMS);
    assert_int_ge(0, ctl);
    expect_perms(path, fs_perms_from_octal(0600));
    int app = fs_open(NULL, path, O_RDWR);
    assert_int_ge(0, app);


    // The permissions are only checked at open time
    assert_ok(fs_setperms(NULL, path, 0));
    errno = 0;
    assert_int_eq(-1, fs_open(NULL, path, O_RDONLY));
    assert_int_eq(EACCESS, errno);
    assert_ssize_eq(2, fd_write(ctl, "ab", 2));
    expect_input(app, "ab");
    assert_ok(fd_close(app));
    assert_ok(fd_close(ctl));


    // Permissions that are tighter than the default ones apply from the start too
    ctl = tty_create(path, sizeof(path), fs_perms_from_octal(0400));
    assert_int_ge(0, ctl);
    expect_perms(path, fs_perms_from_octal(0400));
    errno = 0;
    assert_int_eq(-1, fs_open(NULL, path, O_RDWR));
    assert_int_eq(EACCESS, errno);
    app = fs_open(NULL, path, O_RDONLY);
    assert_int_ge(0, app);
    assert_ok(fd_close(app));
    assert_ok(fd_close(ctl));


    // Other permissions. The umask does not apply
    ctl = tty_create(path, sizeof(path), fs_perms_from_octal(0622));
    assert_int_ge(0, ctl);
    expect_perms(path, fs_perms_from_octal(0622));
    assert_ok(fd_close(ctl));
}

void term_int_test(int argc, char *argv[])
{
    char path[16], buf[64];
    proc_childstate_t ps;

    const int ctl = tty_create(path, sizeof(path), TTY_DFLT_PERMS);
    assert_int_ge(0, ctl);
    const int app = fs_open(NULL, path, O_RDWR);
    assert_int_ge(0, app);

    const pid_t pid = start_child(ctl, app);


    // Ctrl-C terminates the child but not us. It drops the input that came
    // before it and keeps the input that comes after it. It also replaces the
    // output that wasn't read yet with a CAN character
    assert_ssize_eq(4, fd_write(app, "junk", 4));
    assert_ssize_eq(3, fd_write(ctl, "abc", 3));
    assert_ssize_eq(3, fd_write(ctl, "d" CTRL_C "e", 3));
    assert_ok(proc_waitchild(PROC_STATE_TERMINATED, PROC_CHILD_PID, pid, 0, &ps));
    assert_int_eq(PROC_REASON_EVENT, ps.reason);
    assert_int_eq(PROC_EVT_INTERRUPT, ps.u.event);
    expect_input(app, "e");
    assert_ssize_eq(1, fd_read(ctl, buf, sizeof(buf)));
    assert_char_eq(24, buf[0]);


    // Ctrl-C is ordinary input again since the group is gone
    assert_ssize_eq(1, fd_write(ctl, CTRL_C, 1));
    expect_input(app, CTRL_C);
    assert_int_eq(0, tty_foreground(app));

    errno = 0;
    assert_int_eq(-1, tty_setforeground(app, pid));
    assert_int_eq(ESRCH, errno);
    assert_ok(tty_setforeground(app, 0));

    assert_ok(fd_close(app));
    assert_ok(fd_close(ctl));
}


////////////////////////////////////////////////////////////////////////////////
// term_hotkeys_test

static void expect_hotkeys(int app, const char* _Nonnull bytes)
{
    tty_hotkey_t keys[TTY_HOTKEY_COUNT];

    // A '.' stands for an action without a hot key
    assert_ok(tty_hotkeys(app, keys, TTY_HOTKEY_COUNT));
    for (int i = 0; i < TTY_HOTKEY_COUNT; i++) {
        assert_int_eq((bytes[i] == '.') ? 0 : bytes[i], keys[i].byte);
        assert_int_eq((bytes[i] == '.') ? TTY_ACTION_NONE : i + 1, keys[i].action);
    }
}

static void set_hotkey(int app, int byte, int action)
{
    tty_hotkey_t key;

    key.byte = byte;
    key.action = action;
    assert_ok(tty_sethotkeys(app, &key, 1));
}

static void expect_invalid_hotkey(int app, int byte, int action)
{
    tty_hotkey_t keys[2];

    // The valid entry must not be applied either
    keys[0].byte = 0x0b;
    keys[0].action = TTY_ACTION_INTERRUPT;
    keys[1].byte = byte;
    keys[1].action = action;
    errno = 0;
    assert_int_eq(-1, tty_sethotkeys(app, keys, 2));
    assert_int_eq(EINVAL, errno);
}

static void expect_no_output(int ctl)
{
    char b;

    errno = 0;
    assert_ssize_eq(-1, tty_read_output(ctl, &NANOTIME_ZERO, &b, 1));
    assert_int_eq(EAGAIN, errno);
}

static void expect_output(int ctl, const char* _Nonnull str)
{
    char buf[32];
    const ssize_t len = strlen(str);

    assert_ssize_eq(len, tty_read_output(ctl, &NANOTIME_ZERO, buf, sizeof(buf)));
    assert_int_eq(0, memcmp(buf, str, len));
}

static void write_input(int ctl, const char* _Nonnull str)
{
    const ssize_t len = strlen(str);

    assert_ssize_eq(len, fd_write(ctl, str, len));
}

void term_hotkeys_test(int argc, char *argv[])
{
    // interrupt, quit, suspend, eof, xoff, xon
    static const char* default_keys = "\003\034\032\004\023\021";
    char path[16], buf[16];
    tty_hotkey_t keys[TTY_HOTKEY_COUNT];
    proc_basic_info_t info;
    proc_childstate_t ps;

    const int ctl = tty_create(path, sizeof(path), TTY_DFLT_PERMS);
    assert_int_ge(0, ctl);
    const int app = fs_open(NULL, path, O_RDWR);
    assert_int_ge(0, app);
    assert_int_eq(0, fd_setflags(app, FD_FOP_ADD, O_NONBLOCK));


    // Get and set
    assert_int_eq(TTY_DFLT_FLAGS, tty_flags(app));
    expect_hotkeys(app, default_keys);
    errno = 0;
    assert_int_eq(-1, tty_hotkeys(app, keys, TTY_HOTKEY_COUNT - 1));
    assert_int_eq(ERANGE, errno);

    // Move an action to another key
    set_hotkey(app, 0x0b, TTY_ACTION_INTERRUPT);
    expect_hotkeys(app, "\013\034\032\004\023\021");
    // Take a key away from another action
    set_hotkey(app, 0x1a, TTY_ACTION_INTERRUPT);
    expect_hotkeys(app, "\032\034.\004\023\021");
    // Remove a key. Removing an unassigned key does nothing
    set_hotkey(app, 0x1a, TTY_ACTION_NONE);
    set_hotkey(app, 0x1a, TTY_ACTION_NONE);
    set_hotkey(app, 0, TTY_ACTION_NONE);
    expect_hotkeys(app, ".\034.\004\023\021");
    set_hotkey(app, 0x03, TTY_ACTION_INTERRUPT);
    set_hotkey(app, 0x1a, TTY_ACTION_SUSPEND);
    expect_hotkeys(app, default_keys);

    expect_invalid_hotkey(app, 0, TTY_ACTION_EOF);
    expect_invalid_hotkey(app, 0x1b, TTY_ACTION_EOF);
    expect_invalid_hotkey(app, 'a', TTY_ACTION_EOF);
    expect_invalid_hotkey(app, 0x80, TTY_ACTION_EOF);
    expect_invalid_hotkey(app, 0x04, TTY_HOTKEY_COUNT + 1);
    expect_hotkeys(app, default_keys);


    // Everything is ordinary input if there is no foreground process group
    write_input(ctl, default_keys);
    expect_input(app, default_keys);
    assert_ssize_eq(1, fd_write(app, "a", 1));
    expect_output(ctl, "a");


    // The rest needs a foreground process group. Our own one is good enough as long
    // as we stay away from the keys that send an event
    assert_ok(proc_info(proc_self(), PROC_INFO_BASIC, &info));
    assert_ok(tty_setforeground(app, info.pgrp));


    // EOF
    write_input(ctl, "\004");
    assert_ssize_eq(0, fd_read(app, buf, sizeof(buf)));
    errno = 0;
    assert_ssize_eq(-1, fd_read(app, buf, sizeof(buf)));
    assert_int_eq(EAGAIN, errno);

    // A read stops in front of an EOF and the next read returns it
    write_input(ctl, "ab\004cd\004\004");
    expect_input(app, "ab");
    assert_ssize_eq(0, fd_read(app, buf, sizeof(buf)));
    assert_ssize_eq(1, fd_read(app, buf, 1));
    assert_char_eq('c', buf[0]);
    expect_input(app, "d");
    assert_ssize_eq(0, fd_read(app, buf, sizeof(buf)));
    assert_ssize_eq(0, fd_read(app, buf, sizeof(buf)));
    errno = 0;
    assert_ssize_eq(-1, fd_read(app, buf, sizeof(buf)));
    assert_int_eq(EAGAIN, errno);


    // XOFF and XON
    assert_ssize_eq(2, fd_write(app, "ab", 2));
    write_input(ctl, "x\023y");
    expect_input(app, "xy");
    expect_no_output(ctl);
    assert_ssize_eq(1, fd_write(app, "c", 1));
    expect_no_output(ctl);
    write_input(ctl, "x\021y");
    expect_input(app, "xy");
    expect_output(ctl, "abc");

    // XON works even if there is no foreground process group
    write_input(ctl, "\023");
    assert_ok(tty_setforeground(app, 0));
    assert_ssize_eq(2, fd_write(app, "ab", 2));
    expect_no_output(ctl);
    write_input(ctl, "\021");
    expect_output(ctl, "ab");
    write_input(ctl, "\021");
    expect_input(app, "\021");
    assert_ok(tty_setforeground(app, info.pgrp));

    // Removing the XON key resumes the output and XOFF doesn't work without it
    write_input(ctl, "\023");
    assert_ssize_eq(2, fd_write(app, "ab", 2));
    expect_no_output(ctl);
    set_hotkey(app, 0x11, TTY_ACTION_NONE);
    expect_output(ctl, "ab");
    write_input(ctl, "\023");
    assert_ssize_eq(2, fd_write(app, "ab", 2));
    expect_output(ctl, "ab");
    set_hotkey(app, 0x11, TTY_ACTION_XON);


    // Turning the hot keys off resumes the output and makes them ordinary input
    write_input(ctl, "\023");
    assert_ssize_eq(2, fd_write(app, "ab", 2));
    expect_no_output(ctl);
    assert_int_eq(TTY_DFLT_FLAGS, tty_setflags(app, FD_FOP_REMOVE, TTY_HOTKEYS));
    assert_int_eq(TTY_DFLT_FLAGS & ~TTY_HOTKEYS, tty_flags(app));
    expect_output(ctl, "ab");
    write_input(ctl, default_keys);
    expect_input(app, default_keys);
    expect_hotkeys(app, default_keys);
    assert_int_eq(TTY_DFLT_FLAGS & ~TTY_HOTKEYS, tty_setflags(app, FD_FOP_ADD, TTY_HOTKEYS));
    assert_int_eq(TTY_DFLT_FLAGS, tty_flags(app));


    // We have to be able to read while the child is in the foreground
    assert_int_eq(TTY_DFLT_FLAGS, tty_setflags(app, FD_FOP_REMOVE, TTY_BKG_READ));

    // Ctrl-Z suspends the child and discards nothing
    assert_int_eq(O_NONBLOCK, fd_setflags(app, FD_FOP_REMOVE, O_NONBLOCK));
    const pid_t pid = start_child(ctl, app);
    while (tty_read_output(ctl, &NANOTIME_ZERO, buf, sizeof(buf)) > 0) {
        // Skip the newline of the child if it is still pending
    }

    assert_ssize_eq(2, fd_write(app, "ab", 2));
    write_input(ctl, "x\032y");
    assert_ok(proc_waitchild(PROC_STATE_SUSPENDED, PROC_CHILD_PID, pid, 0, &ps));
    assert_int_eq(PROC_REASON_EVENT, ps.reason);
    assert_int_eq(PROC_EVT_SUSPEND, ps.u.event);
    expect_input(app, "xy");
    expect_output(ctl, "ab");
    assert_ok(proc_resume(pid));

    // Ctrl-\ terminates the child. It resumes the output and discards what is pending
    write_input(ctl, "\023");
    assert_ssize_eq(2, fd_write(app, "ab", 2));
    write_input(ctl, "x\034y");
    assert_ok(proc_waitchild(PROC_STATE_TERMINATED, PROC_CHILD_PID, pid, 0, &ps));
    assert_int_eq(PROC_REASON_EVENT, ps.reason);
    assert_int_eq(PROC_EVT_QUIT, ps.u.event);
    expect_input(app, "y");
    expect_output(ctl, "\030");

    assert_ok(fd_close(app));
    assert_ok(fd_close(ctl));
}


////////////////////////////////////////////////////////////////////////////////
// term_bkg_test

static volatile ssize_t gBkgResult;

static void bkg_reader(void* _Nullable arg)
{
    char b;

    gBkgResult = (fd_read((int)arg, &b, 1) == 1) ? b : -1;
}

static void bkg_writer(void* _Nullable arg)
{
    gBkgResult = fd_write((int)arg, "w", 1);
}

// Reads a single byte and returns it as the exit code
void term_reader_test(int argc, char *argv[])
{
    char b;

    proc_exit((fd_read(FD_STDIN, &b, 1) == 1) ? b : 1);
}

static void sleep_ms(int ms)
{
    nanotime_t dur;

    nanotime_from_ms(&dur, ms);
    clock_sleep(CLOCK_MONOTONIC, 0, &dur);
}

// Waits up to 5 seconds for 'event'. 0 means that there should be no event
static void expect_bkg_event(int d, int event)
{
    evm_event_t evt;
    nanotime_t dur;

    nanotime_from_ms(&dur, (event != 0) ? 5000 : 0);
    const int n = evm_wait(d, &evt, 1, 0, NULL, 0, &dur);

    if (event != 0) {
        assert_int_eq(1, n);
        assert_int_eq(EVM_SRC_PROC, evt.type);
        assert_int_eq(event, evt.id);
    }
    else {
        assert_true(n <= 0);
    }
}

// Reads and writes of a process that isn't in the foreground
void term_bkg_test(int argc, char *argv[])
{
    char path[16], b;
    evm_change_t chg[2];
    proc_basic_info_t info;
    proc_childstate_t ps;
    vcpu_attr_t attr;

    vcpu_attr_init(&attr);
    const int ctl = tty_create(path, sizeof(path), TTY_DFLT_PERMS);
    assert_int_ge(0, ctl);
    const int app = fs_open(NULL, path, O_RDWR);
    assert_int_ge(0, app);
    const int app_nb = fs_open(NULL, path, O_RDWR);
    assert_int_ge(0, app_nb);
    assert_int_eq(0, fd_setflags(app_nb, FD_FOP_ADD, O_NONBLOCK));
    assert_ok(proc_info(proc_self(), PROC_INFO_BASIC, &info));


    // Flags
    assert_int_eq(TTY_DFLT_FLAGS, tty_flags(app));
    assert_int_eq(0, TTY_DFLT_FLAGS & TTY_BKG_WRITE);
    assert_int_eq(TTY_DFLT_FLAGS, tty_setflags(app, FD_FOP_ADD, TTY_BKG_WRITE));
    assert_int_eq(TTY_MODMASK, tty_setflags(app, FD_FOP_REMOVE, TTY_BKG_READ));
    assert_int_eq(TTY_HOTKEYS | TTY_BKG_WRITE, tty_setflags(app, FD_FOP_REPLACE, ~TTY_HOTKEYS));
    assert_int_eq(TTY_BKG_READ | TTY_BKG_WRITE, tty_flags(app));
    errno = 0;
    assert_int_eq(-1, tty_setflags(app, 99, TTY_HOTKEYS));
    assert_int_eq(EINVAL, errno);
    assert_int_eq(TTY_BKG_READ | TTY_BKG_WRITE, tty_setflags(app, FD_FOP_REPLACE, TTY_DFLT_FLAGS));


    // We would be suspended if we didn't register the events
    const int d = evm_create(0);
    assert_int_ge(0, d);
    memset(chg, 0, sizeof(chg));
    chg[0].op = EVM_OP_ADD;
    chg[0].type = EVM_SRC_PROC;
    chg[0].id = PROC_EVT_BKG_READ;
    chg[1].op = EVM_OP_ADD;
    chg[1].type = EVM_SRC_PROC;
    chg[1].id = PROC_EVT_BKG_WRITE;
    assert_int_eq(2, evm_cntl(d, chg, 2));


    // There is no background without a foreground
    write_input(ctl, "a");
    expect_input(app_nb, "a");
    expect_bkg_event(d, 0);


    // Non-blocking read. The input stays in the terminal
    const pid_t pid = start_child(ctl, app);
    // We only need its process group. It would take all the CPU time away from our vcpus
    assert_ok(proc_suspend(pid));
    sleep_ms(50);
    while (tty_read_output(ctl, &NANOTIME_ZERO, &b, 1) > 0) {
        // Skip the newline of the child if it is still pending
    }
    write_input(ctl, "a");
    errno = 0;
    assert_ssize_eq(-1, fd_read(app_nb, &b, 1));
    assert_int_eq(EAGAIN, errno);
    expect_bkg_event(d, PROC_EVT_BKG_READ);
    assert_int_eq(TTY_DFLT_FLAGS, tty_setflags(app, FD_FOP_REMOVE, TTY_BKG_READ));
    expect_input(app_nb, "a");
    expect_bkg_event(d, 0);
    assert_int_eq(TTY_DFLT_FLAGS & ~TTY_BKG_READ, tty_setflags(app, FD_FOP_ADD, TTY_BKG_READ));


    // Non-blocking write. Allowed by default
    assert_ssize_eq(1, fd_write(app_nb, "a", 1));
    expect_output(ctl, "a");
    expect_bkg_event(d, 0);
    (void)tty_setflags(app, FD_FOP_ADD, TTY_BKG_WRITE);
    errno = 0;
    assert_ssize_eq(-1, fd_write(app_nb, "a", 1));
    assert_int_eq(EAGAIN, errno);
    expect_bkg_event(d, PROC_EVT_BKG_WRITE);
    expect_no_output(ctl);


    // A blocking read or write waits until we are in the foreground
    gBkgResult = -2;
    assert_not_null(vcpu_acquire(bkg_reader, (void*)app, &attr));
    sleep_ms(50);
    expect_bkg_event(d, PROC_EVT_BKG_READ);
    write_input(ctl, "b");
    sleep_ms(50);
    assert_ssize_eq(-2, gBkgResult);
    expect_bkg_event(d, PROC_EVT_BKG_READ);
    assert_ok(tty_setforeground(app, info.pgrp));
    sleep_ms(50);
    assert_ssize_eq('b', gBkgResult);

    assert_ok(tty_setforeground(app, pid));
    gBkgResult = -2;
    assert_not_null(vcpu_acquire(bkg_writer, (void*)app, &attr));
    sleep_ms(50);
    expect_bkg_event(d, PROC_EVT_BKG_WRITE);
    assert_ssize_eq(-2, gBkgResult);
    expect_no_output(ctl);
    assert_ok(tty_setforeground(app, info.pgrp));
    sleep_ms(50);
    assert_ssize_eq(1, gBkgResult);
    expect_output(ctl, "w");


    // A read that has started in the foreground doesn't steal the input after we have
    // lost the foreground
    gBkgResult = -2;
    assert_not_null(vcpu_acquire(bkg_reader, (void*)app, &attr));
    sleep_ms(50);
    expect_bkg_event(d, 0);
    assert_ok(tty_setforeground(app, pid));
    write_input(ctl, "c");
    sleep_ms(50);
    assert_ssize_eq(-2, gBkgResult);
    expect_bkg_event(d, PROC_EVT_BKG_READ);

    // The foreground process group goes away
    assert_ok(proc_terminate(pid));
    assert_ok(proc_waitchild(PROC_STATE_TERMINATED, PROC_CHILD_PID, pid, 0, &ps));
    write_input(ctl, "d");
    sleep_ms(50);
    assert_ssize_eq('c', gBkgResult);
    assert_int_eq(0, tty_foreground(app));
    expect_input(app_nb, "d");


    // The default action suspends the process
    (void)tty_setflags(app, FD_FOP_REPLACE, TTY_DFLT_FLAGS);
    assert_ok(tty_setforeground(app, info.pgrp));
    const pid_t pid2 = spawn_child(app, "term_reader");
    assert_ok(proc_resume(pid2));
    do {
        // Skip the state changes that we have caused
        assert_ok(proc_waitchild(PROC_STATE_ANY, PROC_CHILD_PID, pid2, 0, &ps));
    } while (ps.state != PROC_STATE_SUSPENDED || ps.reason != PROC_REASON_EVENT);
    assert_int_eq(PROC_EVT_BKG_READ, ps.u.event);
    write_input(ctl, "x");
    expect_input(app, "x");
    assert_ok(tty_setforeground(app, pid2));
    assert_ok(proc_sendevent(PROC_TARGET_PROCESS, pid2, PROC_EVT_RESUME));
    write_input(ctl, "y");
    assert_ok(proc_waitchild(PROC_STATE_TERMINATED, PROC_CHILD_PID, pid2, 0, &ps));
    assert_int_eq(PROC_REASON_EXITED, ps.reason);
    assert_int_eq('y', ps.u.status);

    assert_ok(fd_close(d));
    assert_ok(fd_close(app_nb));
    assert_ok(fd_close(app));
    assert_ok(fd_close(ctl));
}
