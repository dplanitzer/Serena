//
//  _uimaxdiv.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 12/12/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef __UIMAXDIV_H
#define __UIMAXDIV_H 1

#include <_cmndef.h>
#include <stdint.h>

__CPP_BEGIN

typedef struct uimaxdiv_t { uintmax_t quot; uintmax_t rem; } uimaxdiv_t;

extern uimaxdiv_t uimaxdiv(uintmax_t x, uintmax_t y);

__CPP_END

#endif /* __UIMAXDIV_H */
