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
#include <string.h>


static int create_directory(dd_disk_t _Nonnull disk, const char* _Nonnull path, fs_perms_t perms, uid_t uid, gid_t gid)
{
    errno = 0;

    if (!dd_makedir(disk, path, perms)) {
        if (!dd_chown(disk, path, uid, gid)) {
            return 0;
        }

        const int saved = errno;
        dd_remove(disk, path);
        errno = saved;
    }
    return -1;
}

// Like create_directory() but an existing directory at 'path' is not an error
static int create_directory_if_needed(dd_disk_t _Nonnull disk, const char* _Nonnull path, fs_perms_t perms, uid_t uid, gid_t gid)
{
    if (create_directory(disk, path, perms, uid, gid) == 0) {
        return 0;
    }
    if (errno != EEXIST) {
        return -1;
    }

    switch (dd_path_kind(disk, path)) {
        case DD_KIND_DIRECTORY:
            errno = 0;
            return 0;

        case DD_KIND_ERROR:
            return -1;

        default:
            // The "directory" is actually a file
            errno = ENOTDIR;
            return -1;
    }
}

static int create_directory_recursively(dd_disk_t _Nonnull disk, const char* _Nonnull path, fs_perms_t permissions, uid_t uid, gid_t gid)
{
    dd_path_iter_t it = DD_PATH_ITER_INITIALIZER;
    char buf[DD_PATH_MAX];
    const size_t len = strlen(path);

    // Work on a copy since the path is temporarily cut off after each component
    if (len >= sizeof(buf)) {
        errno = ENAMETOOLONG;
        return -1;
    }
    memcpy(buf, path, len + 1);

    // Create every component of the path, the last one included, that doesn't
    // exist yet. Existing directories are fine, like with mkdir -p.
    while (!dd_path_next(&it, buf)) {
        char* p = (char*)it.end;
        const char ch = *p;

        *p = '\0';
        const int r = create_directory_if_needed(disk, buf, permissions, uid, gid);
        *p = ch;

        if (r < 0) {
            return -1;
        }
    }

    return 0;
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
