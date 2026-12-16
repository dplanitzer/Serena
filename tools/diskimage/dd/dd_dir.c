//
//  dd_dir.c
//  libc
//
//  Created by Dietmar Planitzer on 11/26/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "dd_dir.h"
#include "dd_priv.h"
#include <errno.h>
#include <stddef.h>
#include <stdlib.h>
#include <kpi/dir.h>
#include <kpi/types.h>
#include <handler/Handler.h>


// 2kb
#define __DIRENT_COUNT 8

struct dd_dir {
    HandlerRef      hnd;

    // Read next set of entries if:
    // nextEntryToRead >= endOfBuffer
    dir_entry_t*    nextEntryToRead;
    dir_entry_t*    endOfBuffer;
    
    dir_entry_t  entbuf[__DIRENT_COUNT];
};


dd_dir_t dd_opendir(dd_disk_t disk, const char* path)
{
    dd_dir_t dir = calloc(1, sizeof(struct dd_dir));

    if (dir == NULL) {
        errno = ENOMEM;
    }
    else {
        const errno_t err = FileManager_OpenDirectory(&disk->fm, path, &dir->hnd);

        if (err != EOK) {
            free(dir);
            errno = err;
            return NULL;
        }

        dir->nextEntryToRead = dir->entbuf;
        dir->endOfBuffer = dir->entbuf;
    }
    return dir;
}

int dd_closedir(dd_dir_t dir)
{
    int r = 0;

    if (dir) {
        Object_Release(dir->hnd);
        dir->hnd = NULL;
        free(dir);
    }
    return r;
}

void dd_rewinddir(dd_dir_t dir)
{
    Handler_Seek(dir->hnd, (off_t)0ll, NULL, SEEK_SET);
    dir->nextEntryToRead = dir->entbuf;
    dir->endOfBuffer = dir->entbuf;
}

const dir_entry_t* dd_dirnext(dd_dir_t dir)
{
    if (dir->nextEntryToRead >= dir->endOfBuffer) {
        ssize_t nBytesRead;
        const errno_t err = Handler_Read(dir->hnd, dir->entbuf, sizeof(dir_entry_t) * __DIRENT_COUNT, &nBytesRead);

        if (err != EOK) {
            errno = err;
            return NULL;
        }
        if (nBytesRead == 0) {
            errno = 0;
            return NULL;
        }

        dir->nextEntryToRead = dir->entbuf;
        dir->endOfBuffer = (dir_entry_t*) (((char*)dir->entbuf) + nBytesRead);
    }

    dir_entry_t* dp = dir->nextEntryToRead;
    dir->nextEntryToRead++;

    return dp;
}
