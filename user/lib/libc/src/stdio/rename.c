//
//  rename.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <stdio.h>
#include <serena/file.h>


int rename(const char* _Nonnull oldpath, const char* _Nonnull newpath)
{
    return fs_rename(NULL, oldpath, NULL, newpath);
}
