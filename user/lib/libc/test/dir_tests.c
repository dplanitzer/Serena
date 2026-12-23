// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <kpi/syslimits.h>
#include <serena/_syscall.h>
#include <serena/dir.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/rdir.h>
#include "asserts.h"

#define ROOT        "/tmp/dir_test"
#define ROOT_LEN    (sizeof(ROOT) - 1)

// More files than dir_next() reads at once, to make it read more than one time
#define FILE_COUNT  20

#define SUBDIR_COUNT 3
#define SUBFILE_COUNT 2
#define MAX_DEPTH   3


// Parents come before their children
static const char* const gSubdirs[SUBDIR_COUNT] = {"alpha", "alpha/beta", "alpha/beta/gamma"};
static const char* const gSubfiles[SUBFILE_COUNT] = {"alpha/aa.txt", "alpha/beta/bb.txt"};

static char gPath[PATH_MAX];


static const char* _Nonnull test_path(const char* _Nonnull relPath)
{
    snprintf(gPath, sizeof(gPath), "%s/%s", ROOT, relPath);
    return gPath;
}

static const char* _Nonnull numbered_file_path(int i)
{
    snprintf(gPath, sizeof(gPath), "%s/file%02d", ROOT, i);
    return gPath;
}

// Errors are ignored because an earlier test run may have left only some of the
// files behind
static void remove_tree(void)
{
    // Left behind by dir_wd_test()
    (void)fs_remove(NULL, ROOT "/three");
    (void)fs_remove(NULL, ROOT "/alpha/two");
    (void)fs_remove(NULL, ROOT "/alpha/new/one");
    (void)fs_remove(NULL, ROOT "/alpha/new");

    for (int i = 0; i < FILE_COUNT; i++) {
        (void)fs_remove(NULL, numbered_file_path(i));
    }
    for (int i = 0; i < SUBFILE_COUNT; i++) {
        (void)fs_remove(NULL, test_path(gSubfiles[i]));
    }
    for (int i = SUBDIR_COUNT - 1; i >= 0; i--) {
        (void)fs_remove(NULL, test_path(gSubdirs[i]));
    }
    (void)fs_remove(NULL, ROOT);
}

static void create_file(const char* _Nonnull path)
{
    const int fd = fs_create_file(NULL, path, O_WRONLY|O_EXCL, fs_perms_from_octal(0644));

    assert_int_ge(0, fd);
    assert_ok(fd_close(fd));
}

static void create_tree(void)
{
    remove_tree();

    assert_ok(fs_create_directory(NULL, ROOT, fs_perms_from_octal(0755)));
    for (int i = 0; i < SUBDIR_COUNT; i++) {
        assert_ok(fs_create_directory(NULL, test_path(gSubdirs[i]), fs_perms_from_octal(0755)));
    }
    for (int i = 0; i < SUBFILE_COUNT; i++) {
        create_file(test_path(gSubfiles[i]));
    }
    for (int i = 0; i < FILE_COUNT; i++) {
        create_file(numbered_file_path(i));
    }
}

// Returns the index of the file 'fileXX' or -1 if 'name' is some other name
static int numbered_file_index(const char* _Nonnull name)
{
    char buf[8];

    for (int i = 0; i < FILE_COUNT; i++) {
        snprintf(buf, sizeof(buf), "file%02d", i);
        if (!strcmp(name, buf)) {
            return i;
        }
    }
    return -1;
}

static int index_of(const char* const * _Nonnull table, int count, const char* _Nonnull path)
{
    for (int i = 0; i < count; i++) {
        if (!strcmp(table[i], path)) {
            return i;
        }
    }
    return -1;
}


////////////////////////////////////////////////////////////////////////////////
// dir
////////////////////////////////////////////////////////////////////////////////

static bool is_dot_name(const char* _Nonnull name)
{
    return !strcmp(name, ".") || !strcmp(name, "..");
}

// Every entry has to be returned exactly once
static void check_dir(dir_t _Nonnull dir)
{
    const dir_entry_t* dep;
    int seen[FILE_COUNT] = {0};
    int subdirs = 0;
    int r;

    // A stale errno must not have an effect on the result
    errno = EIO;
    while ((r = dir_next(dir, &dep)) == 0) {
        assert_not_null(dep);
        if (is_dot_name(dep->name)) {
            continue;
        }

        const int idx = numbered_file_index(dep->name);
        if (idx >= 0) {
            seen[idx]++;
        }
        else {
            assert_int_eq(0, strcmp(dep->name, "alpha"));
            subdirs++;
        }
    }
    assert_int_eq(1, r);
    assert_null(dep);

    for (int i = 0; i < FILE_COUNT; i++) {
        assert_int_eq(1, seen[i]);
    }
    assert_int_eq(1, subdirs);

    // Still at the end
    assert_int_eq(1, dir_next(dir, &dep));
    assert_null(dep);
}

void dir_test(int argc, char *argv[])
{
    const dir_entry_t* dep;
    dir_t dir;
    int r;

    create_tree();

    dir = fs_open_directory(NULL, ROOT);
    assert_not_null(dir);
    check_dir(dir);

    // Rewind at the end
    dir_rewind(dir);
    check_dir(dir);

    // Rewind in the middle
    dir_rewind(dir);
    assert_int_eq(0, dir_next(dir, &dep));
    dir_rewind(dir);
    check_dir(dir);
    assert_ok(dir_close(dir));


    // Empty directory
    dir = fs_open_directory(NULL, test_path("alpha/beta/gamma"));
    assert_not_null(dir);
    while ((r = dir_next(dir, &dep)) == 0) {
        assert_true(is_dot_name(dep->name));
    }
    assert_int_eq(1, r);
    assert_null(dep);
    assert_ok(dir_close(dir));


    // Directory doesn't exist
    dir = fs_open_directory(NULL, test_path("missing"));
    assert_null(dir);
    assert_int_eq(ENOENT, errno);

    remove_tree();
}


////////////////////////////////////////////////////////////////////////////////
// working directory override
////////////////////////////////////////////////////////////////////////////////

// Checks that the filesystem object at 'path' relative to 'wd' is the same one as
// the object at the absolute path 'absPath'
static void check_same(dir_t _Nullable wd, const char* _Nonnull path, const char* _Nonnull absPath)
{
    fs_attr_t a, b;

    assert_ok(fs_attr(wd, path, &a));
    assert_ok(fs_attr(NULL, absPath, &b));
    assert_true(a.fsid == b.fsid && a.ino == b.ino);
}

static void check_missing(dir_t _Nullable wd, const char* _Nonnull path)
{
    fs_attr_t attr;

    errno = 0;
    assert_int_eq(-1, fs_attr(wd, path, &attr));
    assert_int_eq(ENOENT, errno);
}

static void check_bad_wd(int expectedError, int wd)
{
    fs_attr_t attr;

    errno = 0;
    assert_int_eq(-1, (int)_syscall(SC_fs_attr, wd, "alpha", &attr));
    assert_int_eq(expectedError, errno);
}

void dir_wd_test(int argc, char *argv[])
{
    fs_attr_t attr;
    dir_t wd, sub;
    int fd;

    create_tree();

    wd = fs_open_directory(NULL, ROOT);
    assert_not_null(wd);

    // Lookup
    check_same(wd, "alpha", ROOT "/alpha");
    check_same(wd, "alpha/beta/bb.txt", ROOT "/alpha/beta/bb.txt");
    check_same(wd, ".", ROOT);
    check_same(wd, "..", "/tmp");
    check_same(wd, "/tmp", "/tmp");     // an absolute path doesn't depend on 'wd'
    check_missing(wd, "missing");
    check_missing(NULL, "alpha/beta/gamma");    // the working directory of the process is unchanged

    // Open a directory relative to another one
    sub = fs_open_directory(wd, "alpha");
    assert_not_null(sub);
    check_same(sub, "aa.txt", ROOT "/alpha/aa.txt");
    check_same(sub, "../file00", ROOT "/file00");

    // Create, open, change
    assert_ok(fs_create_directory(sub, "new", fs_perms_from_octal(0755)));
    check_same(sub, "new", ROOT "/alpha/new");

    fd = fs_create_file(sub, "new/one", O_WRONLY|O_EXCL, fs_perms_from_octal(0644));
    assert_int_ge(0, fd);
    assert_ok(fd_close(fd));
    check_same(sub, "new/one", ROOT "/alpha/new/one");

    fd = fs_open(sub, "new/one", O_RDONLY);
    assert_int_ge(0, fd);

    // A file is not a working directory
    check_bad_wd(ENOTDIR, fd);
    assert_ok(fd_close(fd));
    // Neither is a descriptor that is not open
    check_bad_wd(EBADF, fd);
    check_bad_wd(EBADF, -2);

    assert_ok(fs_access(sub, "new/one", R_OK));
    assert_ok(fs_truncate(sub, "new/one", 10ll));
    assert_ok(fs_settimes(sub, "new/one", NULL));
    assert_ok(fs_setperms(sub, "new/one", fs_perms_from_octal(0600)));
    assert_ok(fs_attr(NULL, ROOT "/alpha/new/one", &attr));
    assert_true(attr.size == 10ll);
    assert_true(attr.permissions == fs_perms_from_octal(0600));

    // Both names are relative to the same working directory
    assert_ok(fs_rename(sub, "new/one", "two"));
    check_missing(sub, "new/one");
    check_same(sub, "two", ROOT "/alpha/two");
    assert_ok(fs_rename(sub, "two", "../three"));
    check_missing(sub, "two");
    check_same(wd, "three", ROOT "/three");

    // Remove
    assert_ok(fs_remove(wd, "three"));
    check_missing(NULL, ROOT "/three");
    assert_ok(fs_remove(sub, "new"));
    check_missing(NULL, ROOT "/alpha/new");

    assert_ok(dir_close(sub));
    assert_ok(dir_close(wd));

    remove_tree();
}


////////////////////////////////////////////////////////////////////////////////
// rdir
////////////////////////////////////////////////////////////////////////////////

static void check_rdir_entry(const rdir_entry_t* _Nonnull e)
{
    int depth = 1;

    for (const char* p = e->rel_path; *p != '\0'; p++) {
        if (*p == '/') {
            depth++;
        }
    }

    assert_int_eq(0, strncmp(e->full_path, ROOT "/", ROOT_LEN + 1));
    assert_true(e->rel_path == &e->full_path[ROOT_LEN + 1]);
    assert_true(e->name == strrchr(e->full_path, '/') + 1);
    assert_int_eq(depth, e->depth);
}

// Every file has to be returned once and every directory twice: before and after
// its contents
static void check_rdir(rdir_t _Nonnull it)
{
    const rdir_entry_t* e;
    int seenFiles[FILE_COUNT] = {0};
    int seenSubfiles[SUBFILE_COUNT] = {0};
    int seenSubdirs[SUBDIR_COUNT] = {0};
    int openDirs[MAX_DEPTH];
    int depth = 0;
    int idx, r;

    // A stale errno must not have an effect on the result
    errno = EIO;
    while ((r = rdir_next(it, &e)) == 0) {
        assert_not_null(e);
        check_rdir_entry(e);

        switch (e->type) {
            case RDIR_TYPE_BEGIN_DIRECTORY:
                idx = index_of(gSubdirs, SUBDIR_COUNT, e->rel_path);
                assert_int_ge(0, idx);
                assert_true(depth < MAX_DEPTH);
                openDirs[depth++] = idx;
                assert_int_eq(depth, e->depth);
                seenSubdirs[idx]++;
                break;

            case RDIR_TYPE_END_DIRECTORY:
                assert_true(depth > 0);
                assert_int_eq(depth, e->depth);
                idx = index_of(gSubdirs, SUBDIR_COUNT, e->rel_path);
                assert_int_eq(openDirs[--depth], idx);
                break;

            case RDIR_TYPE_FILE:
                assert_int_eq(depth + 1, e->depth);
                idx = numbered_file_index(e->rel_path);
                if (idx >= 0) {
                    seenFiles[idx]++;
                }
                else {
                    idx = index_of(gSubfiles, SUBFILE_COUNT, e->rel_path);
                    assert_int_ge(0, idx);
                    seenSubfiles[idx]++;
                }
                break;

            default:
                assert_true(false);
                break;
        }
    }
    assert_int_eq(1, r);
    assert_null(e);
    assert_int_eq(0, depth);

    for (int i = 0; i < FILE_COUNT; i++) {
        assert_int_eq(1, seenFiles[i]);
    }
    for (int i = 0; i < SUBFILE_COUNT; i++) {
        assert_int_eq(1, seenSubfiles[i]);
    }
    for (int i = 0; i < SUBDIR_COUNT; i++) {
        assert_int_eq(1, seenSubdirs[i]);
    }

    // Still at the end
    assert_int_eq(1, rdir_next(it, &e));
    assert_null(e);
}

// Iterates the tree with a root path that is so long that the full path of an
// entry doesn't fit in PATH_MAX. The path is made longer with additional '/'
// which don't change its meaning.
static void check_rdir_error(void)
{
    const char* prefix = "/tmp";
    const char* suffix = "/dir_test";
    const size_t prefixLen = strlen(prefix);
    const size_t suffixLen = strlen(suffix);
    const size_t len = PATH_MAX - 3;    // leaves room for '/', a single character and the NUL
    const rdir_entry_t* e;

    memset(gPath, '/', len);
    memcpy(gPath, prefix, prefixLen);
    memcpy(&gPath[len - suffixLen], suffix, suffixLen);
    gPath[len] = '\0';

    rdir_t it = rdir_open(gPath);
    assert_not_null(it);

    errno = 0;
    assert_int_eq(-1, rdir_next(it, &e));
    assert_int_eq(ENAMETOOLONG, errno);
    assert_null(e);

    // The error sticks
    errno = 0;
    assert_int_eq(-1, rdir_next(it, &e));
    assert_int_eq(ENAMETOOLONG, errno);
    assert_null(e);

    // Rewinding starts over and runs into the same error again
    rdir_rewind(it);
    errno = 0;
    assert_int_eq(-1, rdir_next(it, &e));
    assert_int_eq(ENAMETOOLONG, errno);
    assert_null(e);
    rdir_close(it);
}

void rdir_test(int argc, char *argv[])
{
    const rdir_entry_t* e;
    rdir_t it;
    int r;

    create_tree();

    it = rdir_open(ROOT);
    assert_not_null(it);
    check_rdir(it);

    // Rewind at the end
    rdir_rewind(it);
    check_rdir(it);

    // Rewind while a subdirectory is open
    rdir_rewind(it);
    while ((r = rdir_next(it, &e)) == 0) {
        if (e->type == RDIR_TYPE_BEGIN_DIRECTORY && e->depth == 2) {
            break;
        }
    }
    assert_int_eq(0, r);
    rdir_rewind(it);
    check_rdir(it);
    rdir_close(it);


    // Empty directory
    it = rdir_open(test_path("alpha/beta/gamma"));
    assert_not_null(it);
    assert_int_eq(1, rdir_next(it, &e));
    assert_null(e);
    rdir_close(it);


    // Directory doesn't exist
    it = rdir_open(test_path("missing"));
    assert_null(it);
    assert_int_eq(ENOENT, errno);


    check_rdir_error();

    remove_tree();
}
