//
//  _noreturn.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 12/12/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef __NORETURN_H
#define __NORETURN_H 1

// Defines _Noreturn without defining the noreturn macro from <stdnoreturn.h>.
// Headers which mark functions as not returning should include this header
// instead of <stdnoreturn.h> so that they do not take the noreturn identifier
// away from programs that did not include <stdnoreturn.h>.
//
// vbcc does not support the C11 _Noreturn keyword but offers __noreturn with
// the same meaning. __IDE__ is defined by the editor configuration (VS Code)
// which parses the sources with a non-vbcc compiler that would otherwise flag
// every use of _Noreturn as an error. _Noreturn is also empty in C++ because
// C++'s [[noreturn]] can not be placed after 'extern' like _Noreturn is used in
// the Serena headers.
#ifndef _Noreturn
#if defined(__VBCC__) && !defined(__IDE__)
#define _Noreturn __noreturn
#else
#define _Noreturn
#endif
#endif

#endif /* __NORETURN_H */
