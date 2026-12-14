//
//  _va_list.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef __VA_LIST_H
#define __VA_LIST_H 1

// The type behind va_list. Headers other than stdarg.h use __va_list in their
// prototypes so that they don't expose va_list and the va_xxx macros.
typedef unsigned char *__va_list;

#endif /* __VA_LIST_H */
