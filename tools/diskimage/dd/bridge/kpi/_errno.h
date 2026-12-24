// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _DI_ERRNO_H
#define _DI_ERRNO_H 1

#include <errno.h>

#define EOK 0

#ifndef EACCESS
#define EACCESS EACCES
#endif
#ifndef ENOTEMPTY
#define ENOTEMPTY EEXIST
#endif
#ifndef ENOFS
#define ENOFS EIO
#endif
#ifndef ENOTIOCTLCMD
#define ENOTIOCTLCMD EINVAL
#endif

#endif /* _DI_ERRNO_H */
