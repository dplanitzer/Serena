//
//  stdbool.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#ifndef _STDBOOL_H
#define _STDBOOL_H 1

// Note that a boolean value of true must have bit #0 set. All other bits may or
// may not be set in addition to bit #0. The reason for this design choice is
// that by requiring only one bit to be set for a true value that we can take
// advantage of CPU bit set/get instructions to implement an atomic boolean set
// operation that can return the old value of the boolean. That way we do not
// need to turn off interrupts while manipulating the atomic bool. Functions
// which accept boolean values as input should check for ==0 (false) and != 0
// (true) instead of checking for a specific bit pattern to detect a true value.
// Functions which return a boolean value should return the canonical values
// defined below.
//
// C99 requires that bool expands to _Bool. However vbcc reserves the _Bool
// keyword but does not implement the type. Thus bool is an unsigned char. Note
// that converting a value to an unsigned char keeps only the low 8 bits instead
// of mapping every non-zero value to 1 like a conversion to _Bool would do. Eg
// 'bool b = flags & 0x100;' assigns false. Always normalize a value with '!= 0'
// (or a similar comparison) before assigning it to a bool.

// bool, true and false are keywords in C++ and C++ forbids defining macros with
// these names
#ifndef __cplusplus

#define bool    unsigned char
#define true    1
#define false   0
#define __bool_true_false_are_defined 1

#endif /* __cplusplus */

#endif /* _STDBOOL_H */
