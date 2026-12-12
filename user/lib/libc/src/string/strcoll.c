//
//  strcoll.c
//  libc
//
//  Created by Dietmar Planitzer on 12/12/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <string.h>


// The collating sequence of the "C" locale is the byte order of the characters.
int strcoll(const char * _Nonnull s1, const char * _Nonnull s2)
{
    return strcmp(s1, s2);
}
