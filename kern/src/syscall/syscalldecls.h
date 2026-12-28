// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _SYSCALLDECLS_H_
#define _SYSCALLDECLS_H_

#include <assert.h>
#include <stdint.h>
#include <process/ProcessPriv.h>
#include <sched/vcpu.h>


typedef intptr_t (*syscall_func_t)(vcpu_t _Nonnull vp, void* _Nonnull args);

typedef struct syscall_entry {
    syscall_func_t  f;
    char            ret_type;   // return type
} syscall_entry_t;


// Defines what the function that implements a system call returns. User space always
// gets a signed integer: a negated error code if it is < 0 and success otherwise.
#define SC_INT      0       /* A value >= 0 or a negated error code */
#define SC_ERRNO    1       /* An errno_t. User space gets 0 or the negated error code */
#define SC_PTR      2       /* Any value. The system call can not fail and user space must use _syscall_raw() */
#define SC_VOID     3       /* Nothing. The user space registers are not touched. Only for sig_urgent() because _syscall() expects a result */
#define SC_NORETURN SC_VOID /* System call does not return */


// Result of a system call of type SC_INT: the value '__val' if '__err' is EOK and the
// negated error code otherwise. '__val' must be >= 0.
#define syscall_result(__err, __val) \
(((__err) == EOK) ? (intptr_t)(__val) : -(intptr_t)(__err))


#define SYSCALL_REF(__name) \
extern intptr_t _SYSCALL_##__name(vcpu_t _Nonnull vp, void* _Nonnull args)


#define SYSCALL_ENTRY(__name, __flags) \
{(syscall_func_t)_SYSCALL_##__name, __flags}


// The maximum number of argument words that a system call can have. All arguments are
// passed in CPU registers and thus this depends on the CPU type. Note that a 64bit
// argument takes two words.
#define SYSCALL_MAX_ARG_WORDS   7

// The system call arguments follow right after this header. This is a copy of the CPU
// registers on the kernel stack. Nobody can change it behind our back.
typedef struct syscall_args {
    unsigned int scno;
} syscall_args_t;

#define _SYSCALL_CHECK_ARGS(__name) \
__STATIC_ASSERT(sizeof(struct args##__name) <= sizeof(syscall_args_t) + SYSCALL_MAX_ARG_WORDS * sizeof(intptr_t), args##__name)


#define SYSCALL_0(__name) \
struct args##__name { \
    syscall_args_t  h; \
}; \
_SYSCALL_CHECK_ARGS(__name); \
intptr_t _SYSCALL_##__name(vcpu_t _Nonnull vp, const struct args##__name* _Nonnull pa)

#define SYSCALL_1(__name, __p1) \
struct args##__name { \
    syscall_args_t  h; \
    __p1; \
}; \
_SYSCALL_CHECK_ARGS(__name); \
intptr_t _SYSCALL_##__name(vcpu_t _Nonnull vp, const struct args##__name* _Nonnull pa)

#define SYSCALL_2(__name, __p1, __p2) \
struct args##__name { \
    syscall_args_t  h; \
    __p1; \
    __p2; \
}; \
_SYSCALL_CHECK_ARGS(__name); \
intptr_t _SYSCALL_##__name(vcpu_t _Nonnull vp, const struct args##__name* _Nonnull pa)

#define SYSCALL_3(__name, __p1, __p2, __p3) \
struct args##__name { \
    syscall_args_t  h; \
    __p1; \
    __p2; \
    __p3; \
}; \
_SYSCALL_CHECK_ARGS(__name); \
intptr_t _SYSCALL_##__name(vcpu_t _Nonnull vp, const struct args##__name* _Nonnull pa)

#define SYSCALL_4(__name, __p1, __p2, __p3, __p4) \
struct args##__name { \
    syscall_args_t  h; \
    __p1; \
    __p2; \
    __p3; \
    __p4; \
}; \
_SYSCALL_CHECK_ARGS(__name); \
intptr_t _SYSCALL_##__name(vcpu_t _Nonnull vp, const struct args##__name* _Nonnull pa)

#define SYSCALL_5(__name, __p1, __p2, __p3, __p4, __p5) \
struct args##__name { \
    syscall_args_t  h; \
    __p1; \
    __p2; \
    __p3; \
    __p4; \
    __p5; \
}; \
_SYSCALL_CHECK_ARGS(__name); \
intptr_t _SYSCALL_##__name(vcpu_t _Nonnull vp, const struct args##__name* _Nonnull pa)

#define SYSCALL_6(__name, __p1, __p2, __p3, __p4, __p5, __p6) \
struct args##__name { \
    syscall_args_t  h; \
    __p1; \
    __p2; \
    __p3; \
    __p4; \
    __p5; \
    __p6; \
}; \
_SYSCALL_CHECK_ARGS(__name); \
intptr_t _SYSCALL_##__name(vcpu_t _Nonnull vp, const struct args##__name* _Nonnull pa)

#define SYSCALL_7(__name, __p1, __p2, __p3, __p4, __p5, __p6, __p7) \
struct args##__name { \
    syscall_args_t  h; \
    __p1; \
    __p2; \
    __p3; \
    __p4; \
    __p5; \
    __p6; \
    __p7; \
}; \
_SYSCALL_CHECK_ARGS(__name); \
intptr_t _SYSCALL_##__name(vcpu_t _Nonnull vp, const struct args##__name* _Nonnull pa)


// Validates the timeout parameters of a system call and calculates the deadline.
// 'flags' may only contain TIMER_ABSTIME. 'wtp' is a pointer to user space memory;
// NULL means that there is no timeout.
extern errno_t syscall_calc_deadline(int flags, const nanotime_t* _Nullable wtp, ticks_t* _Nonnull pOutDeadline);

#endif /* _SYSCALLDECLS_H_ */
