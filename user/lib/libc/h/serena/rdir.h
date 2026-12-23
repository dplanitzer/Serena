// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _SERENA_RDIR_H
#define _SERENA_RDIR_H 1

#include <_cmndef.h>

__CPP_BEGIN

// Recursive, depth-first iterator over a directory tree.
//
// Every file system object below the root is reported once. A directory is
// reported twice: with RDIR_TYPE_BEGIN_DIRECTORY when the iterator enters it,
// before its contents, and with RDIR_TYPE_END_DIRECTORY when it leaves it,
// after its contents. The root itself and the "." / ".." entries are never
// reported. Entries within a directory are reported in the order the file
// system returns them.
//
// Each entry has a full path that can be passed to file system calls
// ('root_path' + '/' + relative path, e.g. "src/a/b/c.txt") and, pointing into
// it, the path relative to the root ("a/b/c.txt") and the name ("c.txt"). Paths
// are built with pathjoin_r().
//
// Symbolic links are reported but never followed, so link cycles can not cause
// infinite recursion.
//
// Iterators are not safe for concurrent use. Application code has to provide
// its own locking if more than one vcpu uses the same iterator.


// An iterator; rdir_open() returns one, rdir_close() frees it.
typedef struct rdir *rdir_t;

// Kind of entry.
typedef enum rdir_type {
    RDIR_TYPE_FILE,             // regular file
    RDIR_TYPE_BEGIN_DIRECTORY,  // entering a directory; its contents follow
    RDIR_TYPE_END_DIRECTORY,    // leaving a directory; all its contents were reported
    RDIR_TYPE_SYMLINK,          // symbolic link
    RDIR_TYPE_OTHER             // FIFO, device, or the type could not be determined
} rdir_type_t;

typedef struct rdir_entry {
    const char* _Nonnull    full_path;  // e.g. "src/a/b/c.txt"
    const char* _Nonnull    rel_path;   // points into 'full_path': relative to the root, e.g. "a/b/c.txt"
    const char* _Nonnull    name;       // points into 'full_path': the last component, e.g. "c.txt"
    rdir_type_t             type;
    int                     depth;      // 1 for entries directly inside the root, 2 for
                                        // entries inside those directories, ... Both
                                        // entries of a directory have the same depth.
} rdir_entry_t;


// Creates an iterator for the tree rooted at 'root_path'.
// Returns NULL and sets errno if the root can not be opened, is too long for
// PATH_MAX (ENAMETOOLONG) or memory can not be allocated.
extern rdir_t _Nullable rdir_open(const char* _Nonnull root_path);

// Frees all resources owned by the iterator.
extern void rdir_close(rdir_t _Nullable it);

// Resets the iterator to the start, wherever it currently is and also after
// the iteration ended or failed: the next rdir_next() returns the first entry
// of the root directory again, as after rdir_open(). Entries returned earlier
// become invalid.
extern void rdir_rewind(rdir_t _Nonnull it);

// Advances to the next entry. The entry and the strings it points to belong to
// the iterator and stay valid until the next call to rdir_next(), rdir_rewind()
// or rdir_close().
//
// RDIR_TYPE_BEGIN_DIRECTORY is only returned once the directory was opened
// successfully, so every BEGIN entry is followed by a matching END entry unless
// an error ends the iteration first.
//
// Returns 0 and the entry in 'pOutEntry' if there is one, 1 when there are no
// more entries and -1 with errno set when an error occurred. 'pOutEntry' is set
// to NULL if no entry is returned. An error ends the iteration: all further
// calls return -1 with the same errno, until rdir_rewind() is called.
//   ENAMETOOLONG  a full path plus its NUL doesn't fit in PATH_MAX bytes
//   other         a directory could not be opened or read (e.g. EACCES)
extern int rdir_next(rdir_t _Nonnull it, const rdir_entry_t* _Nullable * _Nonnull pOutEntry);

__CPP_END

#endif /* _SERENA_RDIR_H */
