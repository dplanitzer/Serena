//
//  kern/errno.h
//  kernel
//
//  Created by Dietmar Planitzer on 2/11/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#ifndef _KERN_ERRNO_H
#define _KERN_ERRNO_H 1

#include <_cmndef.h>
#include <kpi/_errno.h>
#include <stdnoreturn.h>

__CPP_BEGIN

// The error type used by all kernel code. A function which can fail returns EOK on
// success and one of the EXXX constants from <kpi/_errno.h> on failure. Note that
// this type is not available to user space. User space code uses the standard C
// error model and <errno.h> instead.
typedef int errno_t;


#if __TRY_BANG_LOD == 1
_Noreturn extern void _Try_bang_failed1(int lineno, const char* _Nonnull funcname, errno_t err);
#elif __TRY_BANG_LOD == 2
_Noreturn extern void _Try_bang_failed2(const char* _Nonnull filename, int lineno, const char* _Nonnull funcname, errno_t err);
#else
_Noreturn extern void _Try_bang_failed0(void);
#endif


// Macros to detect errors and to jump to the 'catch' label if an error is
// detected. The statement macros are wrapped in do { } while (0) so that they
// behave like a single statement after an if without braces or before an else.

// Declares an error variable 'err' which is assigned to by the try_xxx macros
// and available at the 'catch' label
#define _Decl_try_err()      errno_t err = EOK

// Go to the 'catch' label if 'f' does not return EOK. The error returned by 'f'
// is assigned to 'err'. Call this instead of 'try_bang' if you are calling a
// failable function and it is by design expected that the function can actually
// fail at runtime and there is a way to recover from the failure. Most of the
// time 'recovering' from a failure will simply mean to abort the system call
// and to return to user space. The application will then need to figure out
// how to proceed.
#define _Try(f)              do { if ((err = (f)) != EOK) { goto catch; } } while (0)

// Go to the 'catch' label if 'f' returns a NULL pointer. The pointer is stored
// in the variable 'p'. 'e' is the error that should be assigned to 'err'
#define _Try_null(p, f, e)   do { if (((p) = (f)) == NULL) { err = (e); goto catch; } } while (0)

// Halt the machine if the function 'f' does not return EOK. Use this instead of
// 'try' if you are calling a failable function but based on the design of the
// code the function you call should never fail in actual reality.
#if __TRY_BANG_LOD == 1
#define _Try_bang(f)         do { const errno_t _err_ = (f);  if (_err_ != EOK) { _Try_bang_failed1(__LINE__, __func__, _err_); } } while (0)
#elif __TRY_BANG_LOD == 2
#define _Try_bang(f)         do { const errno_t _err_ = (f);  if (_err_ != EOK) { _Try_bang_failed2(__FILE__, __LINE__, __func__, _err_); } } while (0)
#else
#define _Try_bang(f)         do { const errno_t _err_ = (f);  if (_err_ != EOK) { _Try_bang_failed0(); } } while (0)
#endif

// Set 'err' to the given error and go to the 'catch' label if the given pointer
// is null. Otherwise fall through to the next statement.
#define _Throw_ifnull(p, e)  do { if ((p) == NULL) { err = (e); goto catch; } } while (0)

// Set 'err' to the given error and go to the 'catch' label if the given error
// is not EOK. Otherwise fall through to the next statement. 'e' is evaluated
// once.
#define _Throw_iferr(e)  do { const errno_t _err_ = (e);  if (_err_ != EOK) { err = _err_; goto catch; } } while (0)

// Set 'err' to the given error and go to the 'catch' label.
#define _Throw(e)            do { err = (e); goto catch; } while (0)


#ifndef __cplusplus

// Make the official names available in C. We don't in C++ because some of these
// names would clash with the C++ exception handling related keywords. C++ code
// should use the underscored names defined above.

#define decl_try_err        _Decl_try_err

#define try(f)              _Try(f)
#define try_null(p, f, e)   _Try_null(p, f, e)
#define try_bang(f) _Try_bang(f)

#define throw_ifnull(p, e)  _Throw_ifnull(p, e)
#define throw_iferr(e)      _Throw_iferr(e)
#define throw(e)            _Throw(e)

#endif  /* __cplusplus */

__CPP_END

#endif /* _KERN_ERRNO_H */
