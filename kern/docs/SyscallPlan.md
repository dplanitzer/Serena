# System Call Convention and errno: Design and Implementation Plan

**Status:** 2026-12-27. All 5 steps are done and tested.

## Why

* **errno lives in the kernel.** User space reads and writes `vcpu->uerrno` through a pointer that it gets from the kernel. This violates the kernel/user separation and can not work with virtual memory.
* **System call arguments live on the user stack.** Another vcpu can change them while the kernel is using them, and reading them may cause a page fault once we have virtual memory.
* **A system call can not return a positive integer.** This is why e.g. `fs_open()` returns the descriptor by reference. It is especially annoying for `fd_cntl()`.

## Design

### Calling Convention (68k)

| Register | On entry | On return |
|---|---|---|
| d0 | system call number | result |
| d1 | argument word 1 | error: user space data pointer of the vcpu. Otherwise unchanged |
| d2 - d7 | argument words 2 to 7 | unchanged |
| all others | - | unchanged |

* A 64bit argument takes two consecutive registers, high word first. This is the same order as in memory.
* The maximum number of argument words depends on the CPU type. It is 7 on 68k.

### Result

The result `r` is a signed integer with the size of a CPU word:

* `r < 0`: the call has failed and the error code is `-r`
* `r >= 0`: the call was successful and `r` may carry a value, e.g. a descriptor

Values that do not fit this rule are still returned by reference: `off_t`, `sigset_t` and the pointer from `vm_allocate()`. `vcpu_getdata()` returns an arbitrary word. It can not fail and user space calls it through a stub that does not check for errors.

Functions inside the kernel still return a positive `errno_t`. The system call table says how the result of a system call is treated:

| Type | Meaning |
|---|---|
| `SC_ERRNO` | Returns an `errno_t`. The common handler negates it. This is what most calls use and they do not change |
| `SC_INT` | Returns a value `>= 0` or a negated error code |
| `SC_PTR` | Returns an arbitrary word. Never fails |
| `SC_VOID` | Returns nothing. The saved registers are not touched |

This way a forgotten negation can not turn an error into a successful result, except in the few `SC_INT` calls.

### errno

* errno is a field in the user space `struct vcpu`.
* The kernel only knows the opaque `udata` pointer to this structure, as it does today. If a system call fails, it returns `udata` in d1.
* The `_syscall()` stubs store the error code through this pointer and return -1. They skip the store if it is NULL, which is the case before `__vcpu_init()` has run.
* `errno` gets the address of the field from `vcpu_self()`. This costs one system call, the same as today.
* `proc_exec()` has to clear `udata`. It would otherwise point into the old process image.

The stubs need nothing from libc besides the offset of the errno field. libc and libsc can share them.

### Private Copy of the Arguments

The registers in the system call save area are the user state of the vcpu. `vcpu_setstate()` may change them, even while the vcpu is waiting in the middle of a system call. System calls therefore do not read their arguments from the save area. The entry code pushes a second copy on the kernel stack while the arguments are still in the registers:

```
__sys_entry:
    SAVE_CPU_STATE
    move.l  sp, a0
    movem.l d0 - d7, -(sp)          ; private copy: scno, 7 argument words
__sys_entry_common:
    GET_CURRENT_VP a1
    move.l  a0, vp_syscall_sa(a1)
    move.l  sp, -(sp)
    move.l  a1, -(sp)
    jsr     __syscall_handler
    lea     (8 + 32)(sp), sp
    RESTORE_CPU_STATE
    rte
```

Nobody else can change the copy and no system call has to follow special rules. The `SYSCALL_n` macros and `pa->xxx` stay as they are. Only the `dummy` word in `syscall_args_t` goes away.

### Result and Suspension

The result is written to the save area **before** `vcpu_syscall_epilog()`, which is where a pending suspension takes effect. The kernel never reads it back. A debugger sees the result and can change it while the vcpu is suspended there.

If the vcpu is still inside the system call (waiting, or it has suspended itself), then the result overwrites d0 later and also d1 if the call fails. The comment of `vcpu_setstate()` in `serena/vcpu.h` has to say this.

### sig_urgent()

The kernel injects a call to `sig_urgent()` between two arbitrary user space instructions. It must not change any register and also not the condition codes. It gets its own trap:

```
_sig_urgent:
    trap    #4
    rts
_sig_urgent_end:
```

Trap #3 is the breakpoint trap and trap #4 is free. The entry code of trap #4 saves the CPU state, loads `SC_sig_urgent` into d0 and then continues like `__sys_entry`. The saved d0 of the user is not touched, because `SC_VOID` calls have no result.

This also fixes a bug that exists today: `move.l #62, -(sp)` changes the condition codes. A conditional branch goes the wrong way if the injection happens between it and the compare in front of it.

### fd_cntl()

`fd_cntl()` passes the argument words themselves instead of a `va_list`. The kernel creates a `va_list` that points into the private copy, so the handlers still use `va_arg()`.

The number of arguments is limited to 7 words on 68k, including `fd` and `cmd`. This is documented in `serena/fd.h` together with the fact that the limit depends on the CPU type. It is not enforced. The biggest command today is `HID_CMD_SHIELD_CURSOR`, which needs exactly 7.

### excpt_raise() and excpt_return()

These use trap #2 and trap #1 and also write the errno in the kernel.

* `excpt_raise()`: arguments in d0 (CPU code) and d1 (fault address). It returns errors like a system call: `-EINVAL` in d0 and `udata` in d1.
* `excpt_return()`: returns `-EINVAL` in d0 if it is used outside of an exception handler. Nobody stores an errno in this case.

### User Space Stubs

There are optimized stubs for calls with 1, 2 and 3 argument words and a generic one for everything else. `fd_read()` and `fd_write()` have 3 arguments once they return the byte count as their result. These two matter most for typical applications, especially for terminal oriented ones.

```
___syscall1:
    move.l  4(sp), d0
    move.l  8(sp), d1
    trap    #0
    tst.l   d0
    bmi.s   __syscall_error
    rts

___syscall2:
    move.l  d2, a1
    movem.l 4(sp), d0 - d2
    trap    #0
    move.l  a1, d2
    tst.l   d0
    bmi.s   __syscall_error
    rts

___syscall3:
    move.l  d2, a0
    move.l  d3, a1
    movem.l 4(sp), d0 - d3
    trap    #0
    move.l  a0, d2
    move.l  a1, d3
    tst.l   d0
    bmi.s   __syscall_error
    rts

__syscall:
    movem.l d2 - d7, -(sp)
    movem.l 28(sp), d0 - d7         ; scno, 7 argument words
    trap    #0
    movem.l (sp)+, d2 - d7
    tst.l   d0
    bmi.s   __syscall_error
    rts

__syscall_error:
    neg.l   d0
    tst.l   d1
    beq.s   .1
    move.l  d1, a0
    move.l  d0, vcpu_uerrno(a0)
.1:
    moveq.l #-1, d0
    rts
```

The short stubs keep d2 and d3 in a0 and a1. A function may change these two registers, but the kernel preserves them. No register has to be saved on the stack. This is why the kernel returns `udata` in d1 and not in an address register.

`serena/_syscall.h` declares the stubs as variadic functions like `_syscall()`, so that the callers need no casts. Macros in front of them check the number of arguments at compile time:

```
#define _syscall0(__scno)                       __syscall1(__scno)
#define _syscall1(__scno, __a1)                 __syscall1(__scno, __a1)
#define _syscall2(__scno, __a1, __a2)           __syscall2(__scno, __a1, __a2)
#define _syscall3(__scno, __a1, __a2, __a3)     __syscall3(__scno, __a1, __a2, __a3)
```

The macros count arguments and not words. They must not be used for calls with a 64bit argument. These are `fd_seek()`, `fd_truncate()`, `fd_preallocate()` and `fs_truncate()`, which use the generic `_syscall()`.

The generic stub always reads 7 argument words, even if the caller has passed fewer. This may run past the end of the user stack if the caller is close to its top. The kernel therefore leaves 32 bytes unused at the top of every user stack.

## Rules for Every Step

* Every step leaves a system that boots and runs all existing tests. It ends with at least one commit.
* The ROM and the boot disk must always come from the same build.
* The sizes of the debug kernel and the ROM are checked after every step.

## Overview

| Step | Content | Risk |
|---|---|---|
| 1 | Speed baseline, `sig_urgent()` trap | Low |
| 2 | Signed results, errno in user space | **High** |
| 3 | Return integers directly | Medium |
| 4 | Arguments in registers | **High** |
| 5 | Results for `fd_cntl()` commands | Medium |

Results come before registers, because `evm_wait()` has 8 arguments. It only fits into 7 registers once it returns the event count as its result.

## Step 1: Speed Baseline and sig_urgent()

* `ctest speed`: new lines for `__nullsys()`, for a call with 3 arguments and for a failing call. We need the numbers from before the change.
* `cpu_vectors.s`: vector 36 and its entry code, the new `_sig_urgent`.
* `syscalls.c`: update the comment at the static assert for `SC_sig_urgent`.

**Tests:** new ctest `sig_urgent_regs`: one vcpu runs a loop of compares and branches with known register values and checks them, another one suspends and resumes it all the time.

### Baseline

`ctest speed`, release build, 2026-12-27, before the convention changes. Fastest run in microseconds:

| | A1200 | A3000 | A4000 | A4000T |
|---|---|---|---|---|
| System call, 0 args | 44.92 | 17.08 | 6.75 | 3.25 |
| System call, 3 args | 46.21 | 17.57 | 6.91 | 3.37 |
| System call, error | 74.84 | 32.22 | 12.69 | 6.10 |
| Reading errno | 46.87 | 18.38 | 7.24 | 3.45 |
| `fd_write()`, 1 byte to `/dev/null` | 111.95 | 53.35 | 21.48 | 9.92 |

## Step 2: Signed Results and errno in User Space

The arguments are still on the user stack.

* `syscalls.c`: the result types, `udata` in d1 on an error, write the result before the epilog.
* `cpu.h`: macro to set the error result.
* `cpu_vectors.s`: `excpt_raise()` and `excpt_return()` return `-EINVAL`.
* `Process_Exec.c`: clear `udata` together with the switch to the new user stack.
* `vcpu.h`, `vcpu.c`, `lowmem.i`: remove `uerrno`. The offsets in `lowmem.i` move.
* `syscall.s`: the error path, a stub without error check for `vcpu_getdata()`, the error path of `_excpt_raise()`.
* libc `__vcpu.h`: the errno field and a static assert for its offset. `__vcpu_errno.c` uses `vcpu_self()`.
* Remove `SC_vcpu_errno` and renumber.
* `serena/vcpu.h`: the comment for `vcpu_setstate()`.

**Tests:** errno is separate for every vcpu, errno after a failing call and unchanged after a successful one, a failing `excpt_raise()`, exec followed by a failing call, `vcpu_state()`/`vcpu_setstate()` on a vcpu that was suspended at the end of a system call.

## Step 3: Return Integers Directly

These calls lose their out parameter and become `SC_INT`:

* `fs_open`, `fs_create_file`, `fs_open_directory`, `fd_dup`, `fd_dup_to`, `evm_create`, `tty_create`: the descriptor
* `fd_read`, `fd_write`: the byte count
* `fd_type`, `fd_setflags`: the type, the old flags
* `evm_cntl`, `evm_wait`: the count
* `host_processes`, `host_filesystems`, `host_cpus`, `proc_vcpus`: 0 or 1 for "has more"

The public libc functions do not change, because they already return these values. The functions inside the kernel do not change either. Only the system call functions combine the error and the value.

**Tests:** all existing tests, since nearly all of them use these calls.

### Speed after Step 3

Same test as the baseline:

| | A1200 | A3000 | A4000 | A4000T |
|---|---|---|---|---|
| System call, 0 args | 45.54 | 17.41 | 6.83 | 3.33 |
| System call, 3 args | 46.21 | 17.90 | 7.08 | 3.41 |
| System call, error | 78.12 | 34.49 | 13.50 | 6.59 |
| Reading errno | 48.16 | 19.04 | 7.48 | 3.62 |
| `fd_write()`, 1 byte to `/dev/null` | 111.95 | 52.73 | 20.82 | 9.76 |

## Step 4: Arguments in Registers

* `cpu_vectors.s`: the new entry code. `syscalldecls.h`: remove `dummy`.
* `syscall.s`, `serena/_syscall.h`: the stubs and macros from above. All libc functions with up to 3 arguments use the short versions. `_excpt_raise()` and trap #2: arguments in d0 and d1.
* `vcpu_hard_reset_stacks()` and `vcpu_reset_user_stack()`: 32 unused bytes at the top of the user stack.
* `min_vcpu_kernel_stack_size()`: account for the private copy.
* `sys_fd.c`, `fd_cntl.c`, `serena/fd.h`: `fd_cntl()` and the comment about the limit.
* Static assert that no system call has more than 7 argument words.
* Update the comments about the stack layout in `cpu_vectors.s`, `syscall.s` and `Process_Exec.c`.
* Compare `ctest speed` with the numbers from step 1.

**Tests:** new ctests `syscall_stubs` and `syscall_args`: every stub with a successful and a failing call, `fd_seek()` with offsets above 4GB, `evm_wait()` and `proc_spawn()` with all arguments, d2 - d7 and a2 - a6 are unchanged after a call, a vcpu with a function that returns right away, `vcpu_setstate()` on a vcpu that is waiting in `sig_wait()`, `ctest speed`.

### Speed after Step 4

Same test as the baseline. The calls now use the short stubs, except the one with 7 arguments:

| | A1200 | A3000 | A4000 | A4000T |
|---|---|---|---|---|
| System call, 0 args | 48.82 | 17.90 | 7.08 | 3.45 |
| System call, 3 args | 51.40 | 19.04 | 7.48 | 3.62 |
| System call, 7 args | 57.26 | 19.36 | 7.64 | 3.70 |
| System call, error | 82.03 | 35.15 | 13.82 | 6.66 |
| Reading errno | 51.40 | 19.53 | 7.64 | 3.70 |
| `fd_write()`, 1 byte to `/dev/null` | 117.18 | 54.02 | 21.48 | 9.92 |

## Step 5: Results for fd_cntl() Commands

* `Handler.h`: `control()` still returns an `errno_t` and gets an additional out parameter for the result. `sys_fd.c` sets it to 0 before the call.
* These commands return an integer as their result instead of by reference: `GDC_CREATE_IMAGE`, `HID_CMD_PORT_COUNT`, `IOCMD_DRV_ID`, `IOCMD_TTY_FOREGROUND`, `IOCMD_TTY_HOTKEYS_ENABLED`, `IOCMD_TTY_NUMBER` and `IOCMD_TTY_READ_OUTPUT`.
* `HID_CMD_PORT_FOR_DEVICE` does not change because -1 is a valid value there. `GDC_CREATE_CMDBUF` does not change because it returns the id as part of a structure.
* `IOCMD_TTY_HOTKEYS_ENABLED` was later replaced by `IOCMD_TTY_SETFLAGS`, which returns the old flags.
* libc: `tty_foreground()` returns the process group instead of storing it through a pointer.
