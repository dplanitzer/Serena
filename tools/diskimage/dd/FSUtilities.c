//
//  FSUtilities.c
//  diskimage
//
//  Created by Dietmar Planitzer on 10/17/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include <stdlib.h>
#include <time.h>
#include <filesystem/FSUtilities.h>
#include <hd/hd_time.h>


// Returns the current time. This time value is suitable for use as a timestamp
// for filesystem objects.
// The host clock is read by the hd package, which may use host APIs.
void FSGetCurrentTime(nanotime_t* _Nonnull ts)
{
    long long sec;
    long nsec;

    hd_current_time(&sec, &nsec);
    ts->tv_sec = (time_t)sec;
    ts->tv_nsec = nsec;
}


// Allocates a memory block. Note that the allocated block is not cleared.
errno_t FSAllocate(size_t nbytes, void* _Nullable * _Nonnull pOutPtr)
{
    *pOutPtr = malloc(nbytes);
    return *pOutPtr ? EOK : ENOMEM;
}

// Allocates a memory block.
errno_t FSAllocateCleared(size_t nbytes, void* _Nullable * _Nonnull pOutPtr)
{
    *pOutPtr = calloc(1, nbytes);
    return *pOutPtr ? EOK : ENOMEM;
}

// Frees a memory block allocated by FSAllocate().
void FSDeallocate(void* ptr)
{
    free(ptr);
}
