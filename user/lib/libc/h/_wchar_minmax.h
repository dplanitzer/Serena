//
//  _wchar_minmax.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 12/12/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef __WCHAR_MINMAX_H
#define __WCHAR_MINMAX_H 1

#include <_dmdef.h>

// Limits of wchar_t (an unsigned int, see _wchar.h). Both stdint.h and wchar.h
// define these macros (C99 7.18.3 and 7.24.1). This header lets wchar.h get them
// without including stdint.h.
#define WCHAR_MIN 0u
#define WCHAR_MAX __UINT_MAX

#endif /* __WCHAR_MINMAX_H */
