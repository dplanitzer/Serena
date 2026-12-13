//
//  iso646.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#ifndef _ISO646_H
#define _ISO646_H 1

// These are keywords in C++ and C++ forbids defining macros with these names
#ifndef __cplusplus

#define and     &&
#define and_eq  &=
#define bitand  &
#define bitor   |
#define compl   ~
#define not     !
#define not_eq  !=
#define or      ||
#define or_eq   |=
#define xor     ^
#define xor_eq  ^=

#endif /* __cplusplus */

#endif /* _ISO646_H */
