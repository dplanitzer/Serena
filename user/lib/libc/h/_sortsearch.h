//
//  _sortsearch.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 12/26/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#ifndef __SORTSEARCH_H
#define __SORTSEARCH_H 1

#include <_cmndef.h>
#include <_size.h>

__CPP_BEGIN

extern void * _Nullable bsearch(const void * _Nonnull key, const void * _Nonnull values, size_t count, size_t size,
                        int (* _Nonnull comp)(const void * _Nonnull, const void * _Nonnull));
extern void qsort(void * _Nonnull values, size_t count, size_t size,
                        int (* _Nonnull comp)(const void * _Nonnull, const void * _Nonnull));

__CPP_END

#endif /* __SORTSEARCH_H */
