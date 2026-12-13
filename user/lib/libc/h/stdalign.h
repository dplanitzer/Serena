//
//  stdalign.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#ifndef _STDALIGN_H
#define _STDALIGN_H 1

// alignof is a keyword in C++ and C++ forbids defining macros with this name
#ifndef __cplusplus

#define _Alignof(type) __alignof(type)
#define alignof(type) __alignof(type)

#define __alignof_is_defined 1

// alignas and __alignas_is_defined are intentionally not defined. _Alignas is a
// C11 language feature that has to be implemented by the compiler and vbcc does
// not support it. An alignas macro that expands to nothing would compile but
// silently fail to provide the requested alignment.

#endif /* __cplusplus */

#endif /* _STDALIGN_H */
