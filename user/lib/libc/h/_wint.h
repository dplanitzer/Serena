//
//  _wint.h
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef __WINT_H
#define __WINT_H 1

// wint_t and WEOF are defined by wchar.h and wctype.h
typedef int wint_t;

#define WEOF ((wint_t)(-1))

#endif /* __WINT_H */
