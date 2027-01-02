// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/nanotime.h>
#include <kpi/disk.h>
#include <kpi/gd_core.h>
#include <machine/vcpu_state.h>
#include <serena/_syscall.h>
#include <serena/clock.h>
#include <serena/exception.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/filesystem.h>
#include <serena/pipe.h>
#include <serena/process.h>
#include <serena/signal.h>
#include <serena/tty.h>
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include "asserts.h"
#include "test_path.h"


static void sleep_ms(int ms)
{
    nanotime_t dly;

    nanotime_from_ms(&dly, ms);
    clock_sleep(CLOCK_MONOTONIC, 0, &dly);
}

static vcpu_t start_vcpu(vcpu_func_t _Nonnull func, void* _Nullable arg)
{
    vcpu_attr_t attr;

    vcpu_attr_init(&attr);
    vcpu_t vp = vcpu_acquire(func, arg, &attr);
    assert_not_null(vp);
    vcpu_attr_destroy(&attr);

    return vp;
}


void kern_test(int argc, char *argv[])
{
    assert_int_eq(0, _syscall(SC_nullsys));
}


////////////////////////////////////////////////////////////////////////////////
// errno_test

void errno_test(int argc, char *argv[])
{
    nanotime_t now;

    // A failing call returns -1 and sets errno
    errno = 0;
    assert_int_eq(-1, fd_close(-1));
    assert_int_eq(EBADF, errno);

    errno = 0;
    assert_int_eq(-1, sig_send(SIG_TARGET_VCPU, VCPUID_SELF, -1));
    assert_int_eq(EINVAL, errno);

    errno = 0;
    assert_int_eq(-1, _syscall(_SC_COUNT));
    assert_int_eq(ENOSYS, errno);

    // excpt_raise() doesn't go through _syscall()
    errno = 0;
    assert_int_eq(-1, excpt_raise(9999, NULL));
    assert_int_eq(EINVAL, errno);


    // A successful call leaves errno alone. This includes calls that return a value
    // and calls that return nothing
    errno = 1234;
    assert_int_eq(0, _syscall(SC_nullsys));
    assert_ok(clock_time(CLOCK_MONOTONIC, &now));
    assert_int_ge(1, proc_self());
    assert_not_null(vcpu_self());
    vcpu_yield();
    assert_int_eq(0, _syscall(SC_vcpu_yield));
    assert_int_eq(1234, errno);
}


////////////////////////////////////////////////////////////////////////////////
// errno_exec_test

// The new process image has its own errno
void errno_exec_test(int argc, char *argv[])
{
    const char* argv2[3];

    argv2[0] = gTestPath;
    argv2[1] = "errno";
    argv2[2] = NULL;

    assert_int_eq(-1, fd_close(-1));
    assert_ok(proc_exec(NULL, argv2[0], argv2, NULL));
}


////////////////////////////////////////////////////////////////////////////////
// errno_vcpu_test

#define ERRNO_ROUNDS    2000

static volatile int gErrnoIsDone;

static void errno_worker(void* _Nullable arg)
{
    int* const mainErrno = (int*)arg;

    // A new vcpu starts out without an error
    assert_int_eq(0, errno);
    assert_true(&errno != mainErrno);

    for (int i = 0; i < ERRNO_ROUNDS; i++) {
        assert_int_eq(-1, fd_close(-1));
        vcpu_yield();
        assert_int_eq(EBADF, errno);
    }
    gErrnoIsDone = 1;
}

// Every vcpu has its own errno
void errno_vcpu_test(int argc, char *argv[])
{
    gErrnoIsDone = 0;
    start_vcpu(errno_worker, &errno);

    do {
        assert_int_eq(-1, sig_send(SIG_TARGET_VCPU, VCPUID_SELF, -1));
        vcpu_yield();
        assert_int_eq(EINVAL, errno);
    } while (!gErrnoIsDone);
}


////////////////////////////////////////////////////////////////////////////////
// syscall_state_test

static volatile int gStateResult;
static volatile int gStateErrno;
static volatile int gStateIsDone;

static void state_worker(void* _Nullable arg)
{
    sigset_t sigs;

    errno = 0;
    gStateResult = sig_wait(sig_bit(3), 0, NULL, &sigs);
    gStateErrno = errno;
    gStateIsDone = 1;

    // Our 'vcpu_t' has to stay valid until the main vcpu is done with it
    assert_ok(sig_wait(sig_bit(4), 0, NULL, &sigs));
}

static void run_state_round(bool changeResult)
{
    vcpu_state_m68k_t regs;

    gStateIsDone = 0;
    vcpu_t vp = start_vcpu(state_worker, NULL);
    sleep_ms(100);

    // The worker is waiting for the signal. It suspends itself at the end of
    // sig_wait() once it has received the signal
    assert_ok(vcpu_suspend(vp));
    assert_ok(sig_send(SIG_TARGET_VCPU, vcpu_id(vp), 3));
    sleep_ms(100);
    assert_int_eq(0, gStateIsDone);

    // The result is already there and we can change it
    assert_ok(vcpu_state(vp, VCPU_STATE_M68K, &regs));
    assert_ulong_eq(0, regs.d[0]);
    if (changeResult) {
        regs.d[0] = (unsigned long)-EPERM;
        regs.d[1] = (unsigned long)vp;
        assert_ok(vcpu_setstate(vp, VCPU_STATE_M68K, &regs));
    }

    vcpu_resume(vp);
    while (!gStateIsDone) {
        sleep_ms(10);
    }
    assert_int_eq((changeResult) ? -1 : 0, gStateResult);
    assert_int_eq((changeResult) ? EPERM : 0, gStateErrno);

    assert_ok(sig_send(SIG_TARGET_VCPU, vcpu_id(vp), 4));
}

// Looks at the result of a system call and changes it while the vcpu is suspended at
// the end of the system call, like a debugger would do it
void syscall_state_test(int argc, char *argv[])
{
    run_state_round(false);
    run_state_round(true);
}


////////////////////////////////////////////////////////////////////////////////
// syscall_stubs_test

#define STUBS_FILE  "/tmp/syscall_stubs"

typedef intptr_t (*syscall_stub_t)(int scno, ...);

extern int syscall_regs(syscall_stub_t _Nonnull stub, int scno, intptr_t arg);

static volatile int gReturnCount;

static void returning_worker(void* _Nullable arg)
{
    gReturnCount++;
}

// Every system call stub passes its arguments on, returns the result, sets errno and
// preserves the registers
void syscall_stubs_test(int argc, char *argv[])
{
    const syscall_stub_t stubs[4] = {__syscall1, __syscall2, __syscall3, _syscall};
    const off_t farpos = 0x123456789all;
    nanotime_t now;
    char buf[8];
    int fds[2];

    // Registers: a successful and a failing call
    for (int i = 0; i < 4; i++) {
        assert_int_eq(0, syscall_regs(stubs[i], SC_nullsys, 1));
        errno = 0;
        assert_int_eq(0, syscall_regs(stubs[i], SC_fd_close, -1));
        assert_int_eq(EBADF, errno);
    }


    // 0 arguments
    assert_int_eq(0, _syscall0(SC_nullsys));
    errno = 0;
    assert_int_eq(-1, _syscall0(_SC_COUNT));
    assert_int_eq(ENOSYS, errno);

    // 1 argument
    assert_int_eq(0, _syscall1(SC_pipe_create, fds));
    errno = 0;
    assert_int_eq(-1, _syscall1(SC_fd_close, -1));
    assert_int_eq(EBADF, errno);

    // 2 arguments
    assert_int_eq(0, _syscall2(SC_clock_time, CLOCK_MONOTONIC, &now));
    errno = 0;
    assert_int_eq(-1, _syscall2(SC_fd_dup, -1, 0));
    assert_int_eq(EBADF, errno);

    // 3 arguments
    assert_int_eq(5, _syscall3(SC_fd_write, fds[1], "Hello", 5));
    assert_int_eq(5, _syscall3(SC_fd_read, fds[0], buf, sizeof(buf)));
    assert_int_eq(0, memcmp(buf, "Hello", 5));
    errno = 0;
    assert_int_eq(-1, _syscall3(SC_fd_read, -1, buf, sizeof(buf)));
    assert_int_eq(EBADF, errno);

    // The generic stub works for all of them
    assert_int_eq(5, _syscall(SC_fd_write, fds[1], "World", 5));
    assert_int_eq(5, _syscall(SC_fd_read, fds[0], buf, sizeof(buf)));
    assert_int_eq(0, memcmp(buf, "World", 5));
    assert_ok(fd_close(fds[0]));
    assert_ok(fd_close(fds[1]));


    // 64bit arguments
    (void)fs_remove(NULL, STUBS_FILE);
    const int fd = fs_create_file(NULL, STUBS_FILE, O_RDWR, fs_perms_from_octal(0644));
    assert_int_ge(0, fd);
    assert_long_long_eq(farpos, fd_seek(fd, farpos, SEEK_SET));
    assert_long_long_eq(farpos + farpos, fd_seek(fd, farpos, SEEK_CUR));
    assert_long_long_eq(farpos, fd_seek(fd, -farpos, SEEK_CUR));
    errno = 0;
    assert_long_long_eq(-1ll, fd_seek(fd, -1ll, SEEK_SET));
    assert_int_eq(EINVAL, errno);

    assert_ok(fd_truncate(fd, 10ll));
    assert_long_long_eq(10ll, fd_seek(fd, 0ll, SEEK_END));
    assert_ok(fs_truncate(NULL, STUBS_FILE, 3ll));
    assert_long_long_eq(3ll, fd_seek(fd, 0ll, SEEK_END));
    errno = 0;
    assert_int_eq(-1, fd_truncate(fd, -1ll));
    assert_int_eq(EINVAL, errno);
    assert_ok(fd_close(fd));
    assert_ok(fs_remove(NULL, STUBS_FILE));


    // The function of a vcpu may return right away
    gReturnCount = 0;
    for (int i = 1; i <= 20; i++) {
        start_vcpu(returning_worker, NULL);
        while (gReturnCount < i) {
            sleep_ms(1);
        }
    }
}


////////////////////////////////////////////////////////////////////////////////
// syscall_args_test

#define ARGS_UNTOUCHED  0x5a5a5a5aul

static sigset_t gArgsSigs;
static sigset_t gArgsTrap;
static volatile int gArgsResult;
static volatile int gArgsIsDone;

static void args_worker(void* _Nullable arg)
{
    sigset_t sigs;

    gArgsResult = sig_wait(sig_bit(3), 0, NULL, &gArgsSigs);
    gArgsIsDone = 1;

    // Our 'vcpu_t' has to stay valid until the main vcpu is done with it
    assert_ok(sig_wait(sig_bit(4), 0, NULL, &sigs));
}

// A system call has its own copy of the arguments. Changing the registers of a vcpu
// that is waiting inside of a system call has no effect on the system call
void syscall_args_test(int argc, char *argv[])
{
    vcpu_state_m68k_t regs;

    gArgsSigs = 0;
    gArgsTrap = ARGS_UNTOUCHED;
    gArgsResult = -1;
    gArgsIsDone = 0;

    vcpu_t vp = start_vcpu(args_worker, NULL);
    sleep_ms(100);

    // The registers are still the ones from the entry to sig_wait()
    assert_ok(vcpu_suspend(vp));
    assert_ok(vcpu_state(vp, VCPU_STATE_M68K, &regs));
    assert_ulong_eq(SC_sig_wait, regs.d[0]);
    assert_ulong_eq(sig_bit(3), regs.d[1]);
    assert_ulong_eq((unsigned long)&gArgsSigs, regs.d[4]);

    // sig_wait() writes the signals through the pointer in d4 after the wait
    regs.d[1] = sig_bit(5);
    regs.d[2] = 0xffff;
    regs.d[3] = 1;
    regs.d[4] = (unsigned long)&gArgsTrap;
    assert_ok(vcpu_setstate(vp, VCPU_STATE_M68K, &regs));

    assert_ok(sig_send(SIG_TARGET_VCPU, vcpu_id(vp), 3));
    vcpu_resume(vp);
    while (!gArgsIsDone) {
        sleep_ms(10);
    }

    assert_int_eq(0, gArgsResult);
    assert_ulong_eq(sig_bit(3), gArgsSigs);
    assert_ulong_eq(ARGS_UNTOUCHED, gArgsTrap);

    assert_ok(sig_send(SIG_TARGET_VCPU, vcpu_id(vp), 4));
}


////////////////////////////////////////////////////////////////////////////////
// fd_cntl_test

// A command returns its result or 0 if it doesn't have one
void fd_cntl_test(int argc, char *argv[])
{
    gd_clut_info_t info;
    const int fd = fs_open(NULL, "/dev/gd0", O_RDWR);

    assert_int_ge(0, fd);

    // Commands with a result
    const int driverId = fd_cntl(fd, IOCMD_DRV_ID);
    assert_int_ge(1, driverId);
    assert_int_eq(driverId, fd_cntl(fd, IOCMD_DRV_ID));

    const int imageId = fd_cntl(fd, GDC_CREATE_IMAGE, 16, 16, GD_COLOR_INDEX1);
    assert_int_ge(1, imageId);

    // Commands without a result
    assert_int_eq(0, fd_cntl(fd, GDC_GET_CLUT_INFO, &info));
    assert_int_eq(0, fd_cntl(fd, GDC_DESTROY_IMAGE, imageId));

    // A failing command and a command that doesn't exist
    errno = 0;
    assert_int_eq(-1, fd_cntl(fd, GDC_CREATE_IMAGE, 0, 0, GD_COLOR_INDEX1));
    assert_int_eq(EINVAL, errno);
    errno = 0;
    assert_int_eq(-1, fd_cntl(fd, IOCMD_TTY_NUMBER));
    assert_int_eq(ENOTIOCTLCMD, errno);
    errno = 0;
    assert_int_eq(-1, fd_cntl(-1, IOCMD_DRV_ID));
    assert_int_eq(EBADF, errno);

    assert_ok(fd_close(fd));
}


////////////////////////////////////////////////////////////////////////////////
// fd_infonly_test

static void assert_open_fails(const char* _Nonnull path, fd_flags_t oflags, int expectedErr)
{
    errno = 0;
    assert_int_eq(-1, fs_open(NULL, path, oflags));
    assert_int_eq(expectedErr, errno);
}

// The boot disk is mounted and thus in use. O_INFONLY must work anyway but it must not
// give access to the data on the disk
void fd_infonly_test(int argc, char *argv[])
{
    static char buf[512];
    char path[32];
    fs_attr_t attr;
    drive_info_t drive;
    disk_info_t disk;
    iocat_t cats[IOCAT_MAX];

    assert_ok(fs_attr(NULL, "/", &attr));
    assert_ok(fs_property(attr.fsid, FS_PROP_DISKPATH, path, sizeof(path)));
    assert_open_fails(path, O_RDONLY, EBUSY);


    // More than one client at the same time is fine
    const int fd = fs_open(NULL, path, O_INFONLY);
    assert_int_ge(0, fd);
    const int fd2 = fs_open(NULL, path, O_INFONLY);
    assert_int_ge(0, fd2);
    assert_ok(fd_close(fd2));
    assert_int_eq(O_INFONLY, fd_flags(fd));


    // Information commands
    assert_int_ge(1, fd_cntl(fd, IOCMD_DRV_ID));
    assert_int_eq(0, fd_cntl(fd, IOCMD_DRV_CATEGORIES, cats, (size_t)IOCAT_MAX));
    assert_int_eq(0, fd_cntl(fd, IOCMD_DISK_DRIVE, &drive));
    assert_int_eq(0, fd_cntl(fd, IOCMD_DISK_MEDIA, &disk));
    assert_true(disk.sectorSize > 0);
    assert_true(disk.sectorsPerDisk > 0);


    // Everything else is off limits
    errno = 0;
    assert_int_eq(-1, fd_read(fd, buf, sizeof(buf)));
    assert_int_eq(EBADF, errno);
    errno = 0;
    assert_int_eq(-1, fd_write(fd, buf, 0));
    assert_int_eq(EBADF, errno);
    errno = 0;
    assert_true(fd_seek(fd, 0ll, SEEK_SET) == -1ll);
    assert_int_eq(EBADF, errno);
    errno = 0;
    assert_int_eq(-1, fd_cntl(fd, IOCMD_DISK_SENSE));
    assert_int_eq(EBADF, errno);


    // The access mode can't be changed later on
    (void)fd_setflags(fd, FD_FOP_ADD, O_RDWR);
    assert_int_eq(O_INFONLY, fd_flags(fd));

    // Closing it doesn't close the disk of the filesystem
    assert_ok(fd_close(fd));
    assert_open_fails(path, O_RDONLY, EBUSY);


    // Can't be combined with an access mode and only works for drivers
    assert_open_fails(path, O_INFONLY | O_RDONLY, EINVAL);
    assert_open_fails(path, O_INFONLY | O_WRONLY, EINVAL);
    assert_open_fails(path, O_INFONLY | O_TRUNC, EINVAL);
    assert_open_fails("/dev/null", O_INFONLY, EINVAL);
    assert_open_fails(gTestPath, O_INFONLY, EINVAL);
}


////////////////////////////////////////////////////////////////////////////////
// fd_preallocate_test

#define PREALLOC_FILE   "/tmp/preallocate"

static void assert_preallocate_fails(int fd, off_t size, int flags, int expectedErr)
{
    errno = 0;
    assert_int_eq(-1, fd_preallocate(fd, size, flags));
    assert_int_eq(expectedErr, errno);
}

static unsigned long used_blocks(fsid_t fsid)
{
    fs_basic_info_t info;

    assert_ok(fs_info(fsid, FS_INFO_BASIC, &info));
    return (unsigned long)info.count;
}

void fd_preallocate_test(int argc, char *argv[])
{
    static char buf[512];
    fs_basic_info_t info;
    fs_attr_t attr;
    int fds[2];

    (void)fs_remove(NULL, PREALLOC_FILE);
    const int fd = fs_create_file(NULL, PREALLOC_FILE, O_RDWR, fs_perms_from_octal(0644));
    assert_int_ge(0, fd);
    assert_ok(fd_attr(fd, &attr));
    assert_ok(fs_info(attr.fsid, FS_INFO_BASIC, &info));

    // 120 blocks need an indirect block. Use fewer if the disk is nearly full
    const unsigned long nBlocks = (info.capacity - info.count > 300) ? 120 : 16;
    const off_t blockSize = (off_t)info.blockSize;
    const off_t size = (off_t)nBlocks * blockSize;
    const unsigned long nUsed = used_blocks(attr.fsid);


    // Errors. Nothing is allocated
    assert_preallocate_fails(fd, 0ll, FD_ALLOC_CONTIGUOUS, EINVAL);
    assert_preallocate_fails(fd, -1ll, FD_ALLOC_CONTIGUOUS, EINVAL);
    assert_preallocate_fails(fd, size, 0, EINVAL);
    assert_preallocate_fails(fd, size, FD_ALLOC_CONTIGUOUS | 0x100, EINVAL);
    assert_preallocate_fails(fd, (off_t)info.capacity * blockSize, FD_ALLOC_CONTIGUOUS, ENOSPC);
    assert_preallocate_fails(fd, LLONG_MAX, FD_ALLOC_CONTIGUOUS, EFBIG);
    assert_preallocate_fails(-1, size, FD_ALLOC_CONTIGUOUS, EBADF);

    const int rfd = fs_open(NULL, PREALLOC_FILE, O_RDONLY);
    assert_int_ge(0, rfd);
    assert_preallocate_fails(rfd, size, FD_ALLOC_CONTIGUOUS, EBADF);
    assert_ok(fd_close(rfd));

    assert_ok(pipe_create(fds));
    assert_preallocate_fails(fds[1], size, FD_ALLOC_CONTIGUOUS, EINVAL);
    assert_ok(fd_close(fds[0]));
    assert_ok(fd_close(fds[1]));
    assert_ulong_eq(nUsed, used_blocks(attr.fsid));


    // The blocks are allocated but the file is still empty
    assert_ok(fd_preallocate(fd, size, FD_ALLOC_CONTIGUOUS));
    const unsigned long nUsed2 = used_blocks(attr.fsid);
    assert_true(nUsed2 >= nUsed + nBlocks);
    assert_ok(fd_attr(fd, &attr));
    assert_long_long_eq(0ll, attr.size);
    assert_int_eq(0, fd_read(fd, buf, sizeof(buf)));

    // Only works for a file without blocks
    assert_preallocate_fails(fd, size, FD_ALLOC_CONTIGUOUS, EINVAL);
    assert_ulong_eq(nUsed2, used_blocks(attr.fsid));


    // Writing uses the allocated blocks
    memset(buf, 'x', sizeof(buf));
    assert_int_eq(sizeof(buf), fd_write(fd, buf, sizeof(buf)));
    assert_ulong_eq(nUsed2, used_blocks(attr.fsid));

    // Blocks that haven't been written yet read as zeros
    assert_ok(fd_truncate(fd, size));
    assert_long_long_eq(size - (off_t)sizeof(buf), fd_seek(fd, -(off_t)sizeof(buf), SEEK_END));
    assert_int_eq(sizeof(buf), fd_read(fd, buf, sizeof(buf)));
    for (size_t i = 0; i < sizeof(buf); i++) {
        assert_int_eq(0, buf[i]);
    }
    assert_ulong_eq(nUsed2, used_blocks(attr.fsid));


    // Truncating to the current size frees the blocks past the end of the file
    assert_ok(fd_truncate(fd, 0ll));
    assert_ulong_eq(nUsed, used_blocks(attr.fsid));
    assert_ok(fd_preallocate(fd, size, FD_ALLOC_CONTIGUOUS));
    assert_long_long_eq(0ll, fd_seek(fd, 0ll, SEEK_SET));
    memset(buf, 'y', sizeof(buf));
    assert_int_eq(sizeof(buf), fd_write(fd, buf, sizeof(buf)));
    assert_ok(fd_truncate(fd, (off_t)sizeof(buf)));
    assert_ulong_eq(nUsed + (sizeof(buf) + info.blockSize - 1) / info.blockSize, used_blocks(attr.fsid));

    assert_long_long_eq(0ll, fd_seek(fd, 0ll, SEEK_SET));
    memset(buf, 0, sizeof(buf));
    assert_int_eq(sizeof(buf), fd_read(fd, buf, sizeof(buf)));
    for (size_t i = 0; i < sizeof(buf); i++) {
        assert_int_eq('y', buf[i]);
    }

    assert_ok(fd_truncate(fd, 0ll));
    assert_ulong_eq(nUsed, used_blocks(attr.fsid));
    assert_ok(fd_preallocate(fd, size, FD_ALLOC_CONTIGUOUS));
    assert_ok(fd_truncate(fd, 0ll));
    assert_ulong_eq(nUsed, used_blocks(attr.fsid));

    assert_ok(fd_close(fd));
    assert_ok(fs_remove(NULL, PREALLOC_FILE));
}
