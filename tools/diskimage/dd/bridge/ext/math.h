//
//  ext/math.h
//  diskimage
//
//  Created by Dietmar Planitzer on 5/15/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#if defined(_WIN32) || defined(_WIN64)
// MSVC's <stdlib.h> defines __min() and __max() itself. Include it here so that
// they are defined even if the including file doesn't include <stdlib.h>
#include <stdlib.h>
#define __MIN_MAX_DEFINED 1
#endif
#include "../../../../user/lib/libc/h/ext/math.h"
