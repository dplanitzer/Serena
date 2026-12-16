//
//  hd_time.h
//  diskimage
//
//  Created by Dietmar Planitzer on 12/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef HD_TIME_H
#define HD_TIME_H

// Returns the current host wall clock time in seconds and nanoseconds since the
// epoch. Uses plain C types only, so that the dd package (which is compiled as
// pure C without any host POSIX declarations) can call it.
extern void hd_current_time(long long* sec, long* nsec);

#endif /* HD_TIME_H */
