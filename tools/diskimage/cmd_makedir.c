//
//  cmd_makedir.c
//  diskimage
//
//  Created by Dietmar Planitzer on 12/17/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "diskimage.h"
#include <dd/dd.h>
#include <errno.h>


static int create_directory(dd_disk_t _Nonnull disk, const char* _Nonnull path, fs_perms_t perms, uid_t uid, gid_t gid)
{
    errno = 0;

    if (!dd_makedir(disk, path, perms)) {
        if (!dd_chown(disk, path, uid, gid)) {
            return 0;
        }

        dd_remove(disk, path);
    }
    return -1;
}

static int create_directory_recursively(dd_disk_t _Nonnull disk, const char* _Nonnull path, fs_perms_t permissions, uid_t uid, gid_t gid)
{
    dd_path_iter_t it = DD_PATH_ITER_INITIALIZER;

    // Iterate through the path string
    while (!dd_path_next(&it, path)) {
        char* p = (char*)it.end;

        if (*p == '/') {
            *p = '\0';

            if (create_directory(disk, path, permissions, uid, gid) < 0) {
                // Stop if the intermediate "directory" is actually a file
                if (errno == EEXIST && dd_path_kind(disk, path) == DD_KIND_OTHER) {
                    errno = ENOTDIR;
                    break;
                }
            }

            *p = '/';
            errno = 0;
        }
    }

    // Create the final target directory
    if (errno == 0) {
        create_directory(disk, path, permissions, uid, gid);
    }

    return (errno == 0) ? 0 : -1;
}


////////////////////////////////////////////////////////////////////////////////


int cmd_makedir(const char* _Nonnull dmgPath, bool shouldCreateParents, fs_perms_t dirPerms, uid_t uid, gid_t gid, const clap_string_array_t* _Nonnull paths)
{
    int r;

    if (paths->count < 1) {
        errno = ERANGE;
        return -1;
    }

    dd_disk_t disk = dd_open_disk(dmgPath, DDO_RDWR|DDO_MOUNT, NULL);
    if (disk == NULL) {
        return -1;
    }

    for (size_t i = 0; i < paths->count; i++) {
        const char* cur_path = paths->strings[i];

        r = dd_validate_path(cur_path);
        if (r < 0) {
            break;
        }

        if (shouldCreateParents) {
            r = create_directory_recursively(disk, cur_path, dirPerms, uid, gid);
        }
        else {
            r = create_directory(disk, cur_path, dirPerms, uid, gid);
        }

        if (r < 0) {
            break;
        }
    }

    dd_close_disk(disk, (!r) ? DDC_SYNC : 0);

    return r;
}
