//
//  strdup.h
//  diskimage
//
//  Created by Dietmar Planitzer on 11/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef STRDUP_H
#define STRDUP_H

#if !defined(_POSIX_C_SOURCE) && !defined(_GNU_SOURCE)
extern char *strdup(const char *src);
#endif

#endif /* STRDUP_H */
