//
//  bsearch.c
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <_sortsearch.h>
#include <stddef.h>


// <https://en.wikipedia.org/wiki/Binary_search_algorithm>
void * _Nullable bsearch(const void * _Nonnull key, const void * _Nonnull ptr, size_t count, size_t size, int (* _Nonnull comp)(const void * _Nonnull, const void * _Nonnull))
{
    if (count == 0 || size == 0 || comp == NULL || key == NULL || ptr == NULL) {
        return NULL;
    }

    size_t l = 0;
    size_t r = count;

    while (l < r) {
        const size_t m = l + (r - l) / 2;     // can't overflow
        const char* mptr = ((const char*)ptr) + (m * size);
        const int t = comp(key, mptr);

        if (t < 0) {
            r = m;
        }
        else if (t > 0) {
            l = m + 1;
        }
        else {
            return (void*)mptr;
        }
    }

    return NULL;
}
