//
//  disk.c
//  cmd/disk
//
//  Created by Dietmar Planitzer on 4/16/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include <clap.h>
#include <ctype.h>
#include <errno.h>
#include <flowterm.h>
#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdnoreturn.h>
#include <string.h>
#include <serena/file.h>
#include <serena/uid.h>
#include "cmds.h"

typedef struct di_permissions_spec {
    fs_perms_t  p;
    bool        isValid;
} di_permissions_spec_t;

typedef struct di_owner_spec {
    uid_t   uid;
    gid_t   gid;
    bool    isValid;
} di_owner_spec_t;



static const char* gArgv_Zero = "";

_Noreturn static void vfatal(const char* _Nonnull fmt, va_list ap)
{
    clap_verror(gArgv_Zero, fmt, ap);
    exit(EXIT_FAILURE);
    // NOT REACHED
}

_Noreturn static void fatal(const char* _Nonnull fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vfatal(fmt, ap);
    va_end(ap);
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Command Line Parsing
////////////////////////////////////////////////////////////////////////////////

static void parse_required_ulong(const char* str, char** str_end, size_t* pOutVal)
{
    if (!isdigit(*str)) {
        *str_end = (char*)str;
        errno = EINVAL;
    }
    else {
        *pOutVal = strtoul(str, str_end, 10);
    }
}

// -p=rwxrwxrwx | -p=777
static int parsePermissions(const char* _Nonnull proc_name, const struct clap_param_t* _Nonnull param, unsigned int eo, const char* _Nonnull arg)
{
    di_permissions_spec_t* out_perms = (di_permissions_spec_t*)param->value;

    if (isdigit(*arg)) {
        char* ep;

        errno = 0;
        unsigned long bits = strtoul(arg, &ep, 8);

        if (*ep != '\0' || (bits == ULONG_MAX && errno != 0)) {
            clap_param_error(proc_name, param, eo, "invalid permissions: '%s'", arg);
            return EXIT_FAILURE;
        }

        out_perms->p = fs_perms_from_octal(bits & 0777);
        out_perms->isValid = true;
    }
    else if (*arg != '\0') {
        fs_perms_t perms[3] = {0, 0, 0};
        const char* str = arg;

        for (int i = 0; i < 3; i++) {
            fs_perms_t t = 0;

            for (int j = 0; j < 3; j++) {
                switch (*str++) {
                    case 'r': t |= FS_PRM_R; break;
                    case 'w': t |= FS_PRM_W; break;
                    case 'x': t |= FS_PRM_X; break;
                    case '-': break;
                    case '_': break;
                    default:
                        clap_param_error(proc_name, param, eo, "invalid permissions: '%s'", arg);
                        return EXIT_FAILURE;
                }
            }

            perms[i] = t;
        }

        if (*str != '\0') {
            clap_param_error(proc_name, param, eo, "invalid permissions: '%s'", arg);
            return EXIT_FAILURE;
        }

        out_perms->p = fs_perms_from(perms[0], perms[1], perms[2]);
        out_perms->isValid = true;
    }
    else {
        clap_param_error(proc_name, param, eo, "expected permissions");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

// -o=uid:gid
static int parseOwnerId(const char* _Nonnull proc_name, const struct clap_param_t* _Nonnull param, unsigned int eo, const char* _Nonnull arg)
{
    di_owner_spec_t* owner = (di_owner_spec_t*)param->value;

    char* p = (char*)arg;
    size_t uid, gid;

    errno = 0;
    parse_required_ulong(p, &p, &uid);
    if (errno == 0) {
        if (*p == '\0') {
            owner->uid = (uid_t)uid;
            owner->gid = (gid_t)uid;
            owner->isValid = true;
            return EXIT_SUCCESS;
        }

        if (*p == ':') {
            parse_required_ulong(p + 1, &p, &gid);

            if (errno == 0 && *p == '\0') {
                owner->uid = (uid_t)uid;
                owner->gid = (gid_t)gid;
                owner->isValid = true;
                return EXIT_SUCCESS;
            }
        }
    }

    clap_param_error(proc_name, param, eo, "invalid ownership specification: '%s'", arg);
    return EXIT_FAILURE;
}


static const char* cmd_id = "";

// disk format
static bool should_quick_format = false;
static char* disk_path = "";
static char* fs_type = "sefs";
static char* vol_label = "";
static di_permissions_spec_t permissions = {0, false};
static di_owner_spec_t owner = {UID_ROOT, GID_ROOT, false};

// disk fsid
static char* fs_path = "";

// disk mount/unmount
static char* at_path = "";
static bool forced = false;


CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("disk <command> ..."),

    CLAP_REQUIRED_COMMAND("format", &cmd_id, "<disk_path>", "Formats the disk at 'disk_path' with the filesystem <fs_type> (SeFS)."),
        CLAP_BOOL('q', "quick", &should_quick_format, "Do a quick format"),
        CLAP_VALUE('m', "permissions", &permissions, parsePermissions, "Specify file/directory permissions as an octal number or a combination of 'rwx' characters"),
        CLAP_VALUE('o', "owner", &owner, parseOwnerId, "Specify the file/directory owner user and group id"),
        CLAP_STRING('l', "label", &vol_label, "Specify the volume label"),
        CLAP_STRING('t', "type", &fs_type, "Specify the filesystem type (default: sefs)"),
        CLAP_POSITIONAL_STRING(&disk_path),

    CLAP_REQUIRED_COMMAND("fsid", &cmd_id, "<path>", "Prints the filesystem id of the filesystem at path 'path'."),
        CLAP_POSITIONAL_STRING(&fs_path),

    CLAP_REQUIRED_COMMAND("info", &cmd_id, "<path>", "Prints information about the filesystem at path 'path'."),
        CLAP_POSITIONAL_STRING(&fs_path),

    CLAP_REQUIRED_COMMAND("geometry", &cmd_id, "<disk_path>", "Prints information about the geometry of the disk device at path 'disk_path'."),
        CLAP_POSITIONAL_STRING(&disk_path),

    CLAP_REQUIRED_COMMAND("mount", &cmd_id, "<disk_path> --at <at_path>", "Mounts the disk 'disk_path' on top of the directory 'at_path'."),
        CLAP_STRING('t', "at", &at_path, "Specify the mount point"),
        CLAP_POSITIONAL_STRING(&disk_path),

    CLAP_REQUIRED_COMMAND("unmount", &cmd_id, "<at_path>", "Unmounts the filesystem at 'at_path'."),
        CLAP_BOOL('f', "force", &forced, "Force an unmount"),
        CLAP_POSITIONAL_STRING(&at_path)
);


int main(int argc, char* argv[])
{
    int r;

    gArgv_Zero = argv[0];
    clap_parse(0, params, argc, argv);

    if (!strcmp(cmd_id, "format") && strcmp(fs_type, "sefs")) {
        fatal("unknown filesystem type '%s'", fs_type);
        /* NOT REACHED */
    }


    // The terminal is only needed for the format progress display. Thus a
    // failure here is not fatal.
    (void) ft_init(0);
    
    if (!strcmp(cmd_id, "format")) {
        // disk format
        if (!permissions.isValid) {
            permissions.p = fs_perms_from_octal(0777);
        }
        if (!owner.isValid) {
            owner.uid = UID_ROOT;
            owner.gid = GID_ROOT;
            owner.isValid = true;
        }
        r = cmd_format(should_quick_format, permissions.p, owner.uid, owner.gid, vol_label, disk_path);
    }
    else if (!strcmp(cmd_id, "fsid")) {
        // disk fsid
        r = cmd_fsid(fs_path);
    }
    else if (!strcmp(cmd_id, "info")) {
        // disk info
        r = cmd_info(fs_path);
    }
    else if (!strcmp(cmd_id, "geometry")) {
        // disk geometry
        r = cmd_geometry(disk_path);
    }
    else if (!strcmp(cmd_id, "mount")) {
        // disk mount
        r = cmd_mount(disk_path, at_path);
    }
    else if (!strcmp(cmd_id, "unmount")) {
        // disk unmount
        r = cmd_unmount(at_path, forced);
    }
    else {
        errno = EINVAL;
        r = -1;
    }


    const int err = errno;
    ft_cleanup();

    if (r != 0) {
        fatal("%s", strerror(err));
        /* NOT REACHED */
    }

    return EXIT_SUCCESS;
}
