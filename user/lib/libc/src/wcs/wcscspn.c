//
//  wcscspn.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <wchar.h>


// Length of the initial segment of 's1' that consists of wide characters not in
// 's2'
size_t wcscspn(const wchar_t * _Nonnull s1, const wchar_t * _Nonnull s2)
{
    const wchar_t* p = s1;

    while (*p != 0 && wcschr(s2, *p) == NULL) {
        p++;
    }
    return (size_t)(p - s1);
}
