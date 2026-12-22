// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "diskimage.h"
#include <dd/dd.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <kpi/fs_perms.h>
#include <kpi/uid.h>

static const char* gArgv_Zero = "";
static char* gErrorPath = NULL;

_Noreturn void vfatal(const char* _Nonnull fmt, va_list ap)
{
    clap_verror(gArgv_Zero, fmt, ap);
    exit(EXIT_FAILURE);
    /* NOT REACHED */
}

void di_note_error_path(const char* _Nonnull path)
{
    const int saved = errno;

    if (gErrorPath == NULL) {
        const size_t len = strlen(path);

        gErrorPath = malloc(len + 1);
        if (gErrorPath) {
            memcpy(gErrorPath, path, len + 1);
        }
    }

    errno = saved;
}

_Noreturn void fatal(const char* _Nonnull fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vfatal(fmt, ap);
    va_end(ap);
}

// Converts a disk address to a LBA address. Note that cylinder and head
// parameters are 0-based while the sector parameter is 1-based.
// https://en.wikipedia.org/wiki/Cylinder-head-sector
int di_lba_from_disk_addr(size_t* _Nonnull pOutLba, const dd_disk_info_t* _Nonnull info, const di_addr_t* _Nonnull addr)
{
    switch (addr->type) {
        case di_addr_type_lba:
            *pOutLba = addr->u.lba;
            break;

        case di_addr_type_chs:
            if (addr->u.chs.cylinder >= info->cylindersPerDisk
                || addr->u.chs.head >= info->headsPerCylinder
                || addr->u.chs.sector == 0
                || addr->u.chs.sector > info->sectorsPerTrack) {
                errno = ERANGE;
                return -1;
            }
            else {
                *pOutLba = (addr->u.chs.cylinder * info->headsPerCylinder + addr->u.chs.head) * info->sectorsPerTrack + (addr->u.chs.sector - 1);
            }
            break;

        default:
            abort();
            break;
    }

    return 0;
}

// Converts a LBA-style disk address to a CHS-style disk address.
void di_chs_from_lba(di_chs_t* _Nonnull chs, const dd_disk_info_t* _Nonnull info, size_t lba)
{
    chs->cylinder = lba / (info->headsPerCylinder * info->sectorsPerTrack);
    chs->head = (lba / info->sectorsPerTrack) % info->headsPerCylinder;
    chs->sector = (lba % info->sectorsPerTrack) + 1;
}

// Returns the LBA of the first sector and the number of sectors of the disk
// slice 'slice'. Fails with ERANGE if the slice doesn't fit on the disk.
int di_slice_extent(const dd_disk_info_t* _Nonnull info, const di_slice_t* _Nonnull slice, size_t* _Nonnull pOutLba, size_t* _Nonnull pOutSectorCount)
{
    const size_t sectorsPerDisk = info->physicalSize / info->bytesPerSector;
    size_t lba, sectorCount;

    switch (slice->type) {
        case di_slice_type_sector:
            sectorCount = 1;
            break;

        case di_slice_type_track:
            sectorCount = info->sectorsPerTrack;
            break;

        default:
            abort();
            break;
    }

    if (di_lba_from_disk_addr(&lba, info, &slice->start) < 0) {
        return -1;
    }
    if (lba >= sectorsPerDisk || sectorCount > sectorsPerDisk - lba) {
        errno = ERANGE;
        return -1;
    }

    *pOutLba = lba;
    *pOutSectorCount = sectorCount;
    return 0;
}


//
// CLI parameter parsing
//

static const dd_disk_params_t gDiskImageFormats[] = {
    {DD_FORMAT_AMIGA_DD, 512, 11 * 2 * 80},   // 880KB
    {DD_FORMAT_AMIGA_HD, 512, 22 * 2 * 80},   // 1.7MB
    {DD_FORMAT_SERENA, 512, 128}
};

static const char* const gDiskImageFormatNames[] = {
    "adf-dd",
    "adf-hd",
    "smg",
    NULL
};

static bool parseDiskFormat(const char* _Nonnull proc_name, const char* _Nonnull arg, dd_disk_params_t* _Nonnull pOutFormat)
{
    int idx = 0;

    while (gDiskImageFormatNames[idx]) {
        if (!strcmp(arg, gDiskImageFormatNames[idx])) {
            *pOutFormat = gDiskImageFormats[idx];
            return true;
        }
        idx++;
    }

    clap_error(proc_name, "unknown disk image type '%s'", arg);

    return false;
}

// One of:
// 26326    (positive integer)
// 880k     (power-of-two unit postfix: k, K, m, M, g, G, t, T)
static int parseDiskSize(const char* _Nonnull proc_name, const struct clap_param_t* _Nonnull param, unsigned int eo, const char* _Nonnull arg)
{
    long long size = 0ll;
    char* pptr = NULL;

    errno = 0;
    size = strtoll(arg, &pptr, 10);
    if (pptr != arg) {
        // Some numeric input
        if (errno == 0) {
            long long mtp = 1ll;
            long long limit = LLONG_MAX;

            switch (*pptr) {
                case 'k':
                case 'K':   pptr++; mtp = 1024ll;
                    break;

                case 'm':
                case 'M':   pptr++; mtp = 1024ll * 1024ll;
                    break;

                case 'g':
                case 'G':   pptr++; mtp = 1024ll * 1024ll * 1024ll;
                    break;

                case 't':
                case 'T':   pptr++; mtp = 1024ll * 1024ll * 1024ll * 1024ll;
                    break;

                default:
                    break;
            }

            if (*pptr != '\0') {
                clap_param_error(proc_name, param, eo, "unknown disk size multiplier '%s'", pptr);
                return EXIT_FAILURE;
            }

            if (size < 0ll) {
                clap_param_error(proc_name, param, eo, "disk size must not be negative");
                return EXIT_FAILURE;
            }

            limit /= mtp;
            if (size <= limit) {
                long long r = size * mtp;

                if (r <= SIZE_MAX) {
                    *(size_t*)param->value = r;
                    return EXIT_SUCCESS;
                }
            }
        }

        clap_param_error(proc_name, param, eo, "disk size too large");
    }
    else {
        // Syntax error
        clap_param_error(proc_name, param, eo, "not a valid disk size '%s'", arg);
    }

    return EXIT_FAILURE;
}

static int parse_required_ulong(const char* str, char** str_end, size_t* pOutVal)
{
    if (!isdigit((unsigned char)*str)) {
        *str_end = (char*)str;
        return -1;
    }

    errno = 0;
    *pOutVal = strtoul(str, str_end, 10);
    if (errno != 0) {
        errno = 0;
        return -1;
    }

    return 0;
}

static bool parseDiskAddress(di_addr_t* _Nonnull addr, const char* _Nonnull arg, di_slice_type sliceType)
{
    char* p = (char*)arg;
    size_t v0, v1, v2;

    if (parse_required_ulong(p, &p, &v0) < 0) {
        return false;
    }
    if (*p == '\0') {
        addr->type = di_addr_type_lba;
        addr->u.lba = v0;
        return true;
    }

    if (*p == ':') {
        if (parse_required_ulong(p + 1, &p, &v1) < 0) {
            return false;
        }

        if (sliceType == di_slice_type_sector) {
            // A sector address requires all three of c:h:s
            if (*p != ':' || parse_required_ulong(p + 1, &p, &v2) < 0) {
                return false;
            }
        }
        else {
            v2 = 1;
        }

        if (*p == '\0') {
            addr->type = di_addr_type_chs;
            addr->u.chs.cylinder = v0;
            addr->u.chs.head = v1;
            addr->u.chs.sector = v2;
            return true;
        }
    }

    return false;
}

// c:h:s
static int parseSectorSlice(const char* _Nonnull proc_name, const struct clap_param_t* _Nonnull param, unsigned int eo, const char* _Nonnull arg)
{
    di_slice_t* slice = (di_slice_t*)param->value;

    if (slice->type == di_slice_type_track) {
        clap_param_error(proc_name, param, eo, "only one of --sector and --track may be specified");
        return EXIT_FAILURE;
    }

    slice->type = di_slice_type_sector;
    if (!parseDiskAddress(&slice->start, arg, di_slice_type_sector)) {
        clap_param_error(proc_name, param, eo, "invalid disk address '%s'", arg);
        return EXIT_FAILURE;
    }
    else {
        return EXIT_SUCCESS;
    }
}

// c:h
static int parseTrackSlice(const char* _Nonnull proc_name, const struct clap_param_t* _Nonnull param, unsigned int eo, const char* _Nonnull arg)
{
    di_slice_t* slice = (di_slice_t*)param->value;

    if (slice->type == di_slice_type_sector) {
        clap_param_error(proc_name, param, eo, "only one of --sector and --track may be specified");
        return EXIT_FAILURE;
    }

    slice->type = di_slice_type_track;
    if (!parseDiskAddress(&slice->start, arg, di_slice_type_track)) {
        clap_param_error(proc_name, param, eo, "invalid disk address '%s'", arg);
        return EXIT_FAILURE;
    }
    else {
        return EXIT_SUCCESS;
    }
}

// -p=rwxrwxrwx | -p=777
static int parsePermissions(const char* _Nonnull proc_name, const struct clap_param_t* _Nonnull param, unsigned int eo, const char* _Nonnull arg)
{
    di_permissions_spec_t* out_perms = (di_permissions_spec_t*)param->value;

    if (isdigit((unsigned char)*arg)) {
        char* ep;
        
        errno = 0;
        unsigned long bits = strtoul(arg, &ep, 8);

        if (*ep != '\0' || errno != 0 || bits > 0777) {
            clap_param_error(proc_name, param, eo, "invalid permissions: '%s'", arg);
            return EXIT_FAILURE;
        }

        out_perms->p = fs_perms_from_octal(bits);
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

    if (!parse_required_ulong(p, &p, &uid) && uid <= UINT_MAX) {
        if (*p == '\0') {
            owner->uid = (uid_t)uid;
            owner->gid = (gid_t)uid;
            owner->isValid = true;
            return EXIT_SUCCESS;
        }

        if (*p == ':') {
            if (!parse_required_ulong(p + 1, &p, &gid) && gid <= UINT_MAX) {
                if (*p == '\0') {
                    owner->uid = (uid_t)uid;
                    owner->gid = (gid_t)gid;
                    owner->isValid = true;
                    return EXIT_SUCCESS;
                }
            }
        }
    }

    clap_param_error(proc_name, param, eo, "invalid ownership specification: '%s'", arg);
    return EXIT_FAILURE;
}


static void assert_has_slice_type(const di_slice_t* _Nonnull slice)
{
    switch (slice->type) {
        case di_slice_type_sector:
        case di_slice_type_track:
            break;

        default:
            fatal("expected a disk address");
            break;
    }
}


static di_permissions_spec_t permissions = {0, false};
static di_owner_spec_t owner = {UID_ROOT, GID_ROOT, false};
static clap_string_array_t paths = {NULL, 0};
static const char* cmd_id = "";
static bool should_recurse = false;
static bool should_list_all = false;

// diskimage create
static size_t disk_size = 0;       // disk size as specified by user; 0 by default -> use the disk format defined size
static char* disk_type = "";
static char* dmg_path = "";
static bool should_override_existing = false;

// diskimage diff
static char* dmg_path2 = "";

// diskimage get, type
static di_slice_t disk_slice = {0};
static bool is_hex = false;

// diskimage format
static bool should_quick_format = false;
static char* fs_type = "";
static char* vol_label = "";

// diskimage makedir
static bool should_create_parents = false;

// diskimage type
static char* type_path = "";


CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("diskimage --disk <dmg_path> <command> ..."),

    CLAP_STRING('d', "disk", &dmg_path, "Path to the disk image file [env: DISKIMAGE_DISK]"),


    //
    // block-level commands
    //

    CLAP_REQUIRED_COMMAND("create", &cmd_id, "<disk_type>", "Creates an empty disk image of format 'disk_type'."),
        CLAP_BOOL('f', "force", &should_override_existing, "Force diskimage to override an existing file"),
        CLAP_VALUE('s', "size", &disk_size, parseDiskSize, "Set the size of the disk image (default: depends on the disk image format)"),
        CLAP_POSITIONAL_STRING(&disk_type),

    CLAP_REQUIRED_COMMAND("describe", &cmd_id, "", "Print information about a disk image."),

    CLAP_REQUIRED_COMMAND("diff", &cmd_id, "<dmg2_path>", "Compares two disk images and prints a list of the sectors with differing contents."),
        CLAP_POSITIONAL_STRING(&dmg_path2),

    CLAP_REQUIRED_COMMAND("get", &cmd_id, "", "Reads a sector from a disk image writes it to stdout."),
        CLAP_VALUE('s', "sector", &disk_slice, parseSectorSlice, "Specify a sector to read. Accepts a logical block address or a cylinder:head:sector style address"),
        CLAP_VALUE('t', "track", &disk_slice, parseTrackSlice, "Specify a track to read. Accepts a logical block address or a cylinder:head style address"),
        CLAP_BOOL('x', "hex", &is_hex, "Output the disk contents as a hex dump instead of binary data"),

    CLAP_REQUIRED_COMMAND("put", &cmd_id, "", "Replaces a sector in a disk image with bytes from stdin."),
        CLAP_VALUE('s', "sector", &disk_slice, parseSectorSlice, "Specify a sector to replace. Accepts a logical block address or a cylinder:head:sector style address"),
        CLAP_VALUE('t', "track", &disk_slice, parseTrackSlice, "Specify a track to replace. Accepts a logical block address or a cylinder:head style address"),


    //
    // filesystem-level commands
    //

    CLAP_REQUIRED_COMMAND("delete", &cmd_id, "<path>...", "Delete a file or directory at 'path'."),
        CLAP_BOOL('r', "recursive", &should_recurse, "Recursively delete a file hierarchy"),
        CLAP_VARARG(&paths),

    CLAP_REQUIRED_COMMAND("format", &cmd_id, "<fs_type>", "Formats a disk image with the filesystem <fs_type> (SeFS)."),
        CLAP_BOOL('q', "quick", &should_quick_format, "Do a quick format"),
        CLAP_VALUE('m', "permissions", &permissions, parsePermissions, "Specify file/directory permissions as an octal number or a combination of 'rwx' characters"),
        CLAP_VALUE('o', "owner", &owner, parseOwnerId, "Specify the file/directory owner user and group id"),
        CLAP_STRING('l', "label", &vol_label, "Specify the volume label"),
        CLAP_POSITIONAL_STRING(&fs_type),

    CLAP_REQUIRED_COMMAND("list", &cmd_id, "<path>...", "Lists the contents of the directory at 'path'."),
        CLAP_BOOL('a', "all", &should_list_all, "Include directory entries whose names begin with a dot (.)"),
        CLAP_VARARG(&paths),

    CLAP_REQUIRED_COMMAND("makedir", &cmd_id, "<path>...", "Creates a new directory at 'path'."),
        CLAP_BOOL('p', "parents", &should_create_parents, "Create missing parent directories"),
        CLAP_VALUE('m', "permissions", &permissions, parsePermissions, "Specify file/directory permissions as an octal number or a combination of 'rwx' characters"),
        CLAP_VALUE('o', "owner", &owner, parseOwnerId, "Specify the file/directory owner user and group id"),
        CLAP_VARARG(&paths),

    CLAP_REQUIRED_COMMAND("pull", &cmd_id, "<src_path>... <dst_path>", "Copies the file at 'src_path' from the disk image to the location 'dst_path' in the local filesystem."),
        CLAP_BOOL('r', "recursive", &should_recurse, "Recursively pull a file hierarchy"),
        CLAP_VARARG(&paths),

    CLAP_REQUIRED_COMMAND("push", &cmd_id, "<src_path>... <path>", "Copies the file at 'src_path' stored in the local filesystem to the location 'path' in the disk image."),
        CLAP_VALUE('m', "permissions", &permissions, parsePermissions, "Specify file/directory permissions as an octal number or a combination of 'rwx' characters"),
        CLAP_VALUE('o', "owner", &owner, parseOwnerId, "Specify the file/directory owner user and group id"),
        CLAP_BOOL('r', "recursive", &should_recurse, "Recursively push a file hierarchy"),
        CLAP_VARARG(&paths),

    CLAP_REQUIRED_COMMAND("type", &cmd_id, "<path>", "Prints the contents of the file at 'path'."),
        CLAP_BOOL('x', "hex", &is_hex, "Print the file contents as a hex dump instead of text"),
        CLAP_REQUIRED_POSITIONAL_STRING(&type_path, "expected a file to type")
);


int main(int argc, const char* argv[])
{
    int r = -1;
    int errorStatus = EXIT_FAILURE;

    gArgv_Zero = argv[0];
    clap_parse(0, params, argc, argv);

#if 0
    for (int i = 0; i < argc; i++) {
        printf("%s ", argv[i]);
    }
    printf("\n");
#endif

    dd_init();

    if (*dmg_path == '\0') {
        dmg_path = getenv("DISKIMAGE_DISK");
        
        if (dmg_path == NULL) {
            fatal("missing disk image file path");
            /* NOT REACHED */
        }
    }

    errno = 0;

    if (!strcmp(cmd_id, "create")) {
        // diskimage create
        dd_disk_params_t fmt;
        
        if (!parseDiskFormat(gArgv_Zero, disk_type, &fmt)) {
            return EXIT_FAILURE;
        }
        
        if (disk_size > 0 && fmt.format != DD_FORMAT_SERENA) {
            clap_error(gArgv_Zero, "--size is only supported for the 'smg' disk image type");
            return EXIT_FAILURE;
        }
        if (disk_size > 0) {
            fmt.blocksPerDisk = disk_size / fmt.blockSize;
            if (fmt.blocksPerDisk * fmt.blockSize < disk_size) {
                fmt.blocksPerDisk++;
            }
        }

        r = cmd_create(dmg_path, &fmt, should_override_existing);
    }
    else if (!strcmp(cmd_id, "describe")) {
        // diskimage describe
        r = cmd_describe(dmg_path);
    }
    else if (!strcmp(cmd_id, "diff")) {
        // diskimage diff
        // Like diff(1): 0 -> same, 1 -> different, 2 -> trouble
        errorStatus = 2;
        if (*dmg_path2 == '\0') {
            clap_error(gArgv_Zero, "expected a second disk image path");
            return errorStatus;
        }
        r = cmd_diff(dmg_path, dmg_path2);
    }
    else if (!strcmp(cmd_id, "get")) {
        // diskimage get
        assert_has_slice_type(&disk_slice);

        r = cmd_get(dmg_path, &disk_slice, is_hex);
    }
    else if (!strcmp(cmd_id, "put")) {
        // diskimage put
        assert_has_slice_type(&disk_slice);

        r = cmd_put(dmg_path, &disk_slice);
    }
    else if (!strcmp(cmd_id, "delete")) {
        // diskimage delete
        r = cmd_delete(dmg_path, should_recurse, &paths);
    }
    else if (!strcmp(cmd_id, "format")) {
        // diskimage format
        // Same default as the Serena 'disk format' command
        if (!permissions.isValid) {
            permissions.p = fs_perms_from_octal(0777);
        }
        if (!owner.isValid) {
            owner.uid = UID_ROOT;
            owner.gid = GID_ROOT;
            owner.isValid = true;
        }
        r = cmd_format(dmg_path, fs_type, vol_label, permissions.p, owner.uid, owner.gid, should_quick_format);
    }
    else if (!strcmp(cmd_id, "list")) {
        // diskimage list
        r = cmd_list(dmg_path, should_list_all, &paths);
    }
    else if (!strcmp(cmd_id, "makedir")) {
        // diskimage makedir
        if (!permissions.isValid) {
            permissions.p = fs_perms_from_octal(0755);
        }
        if (!owner.isValid) {
            owner.uid = UID_ROOT;
            owner.gid = GID_ROOT;
            owner.isValid = true;
        }
        r = cmd_makedir(dmg_path, should_create_parents, permissions.p, owner.uid, owner.gid, &paths);
    }
    else if (!strcmp(cmd_id, "pull")) {
        // diskimage pull
        r = cmd_pull(dmg_path, &paths, should_recurse);
    }
    else if (!strcmp(cmd_id, "push")) {
        // diskimage push
        if (!permissions.isValid) {
            permissions.p = fs_perms_from_octal(0644);
        }
        if (!owner.isValid) {
            owner.uid = UID_ROOT;
            owner.gid = GID_ROOT;
            owner.isValid = true;
        }
        r = cmd_push(dmg_path, permissions.p, owner.uid, owner.gid, &paths, should_recurse);
    }
    else if (!strcmp(cmd_id, "type")) {
        // diskimage type
        r = cmd_type(dmg_path, type_path, is_hex);
    }
    else {
        errno = EINVAL;
    }


    if (r == 0) {
        return EXIT_SUCCESS;
    }
    else if (r > 0) {
        // diff: the disk images are different
        return r;
    }
    else {
        const char* errstr = strerror((errno != 0) ? errno : EIO);

        if (gErrorPath) {
            clap_error(gArgv_Zero, "%s: %s", gErrorPath, errstr);
        }
        else {
            clap_error(gArgv_Zero, "%s", errstr);
        }
        return errorStatus;
    }
}
