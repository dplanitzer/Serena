//
//  stdnoreturn.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#ifndef _STDNORETURN_H
#define _STDNORETURN_H 1

#include <_noreturn.h>

// noreturn is an attribute name in C++ ([[noreturn]]) which this macro would break
#ifndef __cplusplus
#ifndef noreturn
#define noreturn _Noreturn
#endif
#endif

#endif /* _STDNORETURN_H */
