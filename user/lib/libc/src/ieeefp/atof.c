//
//  atof.c
//  libc
//
//  Created by Dietmar Planitzer on 12/12/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <stdlib.h>


double atof(const char * _Nonnull str)
{
    return strtod(str, NULL);
}
