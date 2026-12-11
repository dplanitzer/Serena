//
//  path.h
//  libc
//
//  Created by Dietmar Planitzer on 10/24/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef _SERENA_PATH_H
#define _SERENA_PATH_H 1

#include <_cmndef.h>
#include <_ssize.h>
#include <_size.h>


#define PATH_SEPARATOR  '/'


__CPP_BEGIN

// Constructs a path from the given directory, stem and extension components.
// The resulting path is stored in the buffer 'buf' which has sized 'buf_size'
// bytes. This size includes the space that is needed for the trailing '\0'
// character. The function returns 0 on success and -1 on an error. An EINVAL
// error is returned if incorrect parameters are passed to this function. I.e.
// 'buf_size' has to be at least 1 if 'buf' is not NULL. An ENAMETOOLONG error
// is returned if the resulting path does not fit inside the provided buffer.
// Calling this function with 'buf' equal NULL causes it to simply calculate
// the size of the resulting path and this size is returned as the function
// result.
extern ssize_t makepath_r(char* _Nullable buf, size_t buf_size, const char* _Nullable dir, const char* _Nullable stem, const char* _Nullable ext);


// Converts the provided relative path 'rel_path' to an absolute path and stores
// it in 'buf'. 'buf_size' is the size of 'buf' including the trailing '\0'
// character. If 'rel_path' is actually absolute, then 'rel_path' is simply
// copied to 'buf' as is. Otherwise 'rel_path' is prefixed with the path to the
// process' current working directory and the result is stored in 'buf'. A
// pointer to 'buf' is returned on success and NULL is returned and errno is set
// to ENAMETOOLONG if 'buf' is too small to hold the full path. 
extern char* _Nullable fullpath_r(char* _Nonnull buf, size_t buf_size, const char* _Nullable rel_path);


// Returns true if the provided path is a full (absolute) path and false otherwise.
#define isfullpath(__path) \
(*(__path) == PATH_SEPARATOR)


// Converts the path 'path' to a real path. The following transformations are
// applied to 'path' to produce the real path:
// - the path is converted into an absolute path if it is relative
// - multiple consecutive slashes are collapsed into a single slash
// - "." entries are removed
// - ".." entries and the path component right in front of it are removed
// - symlinks are expanded (not yet implemented)
// Note that this function also validates that each path component exists in the
// filesystem. -1 is returned and errno is set to a suitable error if a path
// component does not exist. The validation is applied to all path components
// including the last one. If 'path' ends in a '/' character then the last path
// component has to point to a directory. -1 is returned and errno is set to
// ENOTDIR if the last path component is not a directory in this case.
// The final path is written to the buffer 'buf' of size 'buf_size'. The buffer
// size is assumed to include the space needed for the trailing '\0' character.
// -1 is returned and errno is set to ENAMETOOLONG if the resolved path does not
// fit in the provided buffer.
extern int realpath_r(char* _Nonnull buf, size_t buf_size, const char* _Nonnull path);


// Calculates a relative path based on the (absolute) path 'path' and the path
// prefix 'path_prefix'. The relative path is the suffix of 'path' that does not
// include the prefix 'path_prefix' and this path is written to the buffer 'buf'.
// The size of the buffer 'buf' is 'buf_size' and this size includes space for a
// trailing '\0' character. If 'buf' is NULL then this function calculates the
// amount of space that is needed for the relative path and it returns this
// amount as the function result. If 'buf' is not NULL then the relative path is
// written to 'buf' and 0 is returned. If the relative path does not fit in 'buf'
// errno is set to ENAMETOOLONG and the function returns -1.
// Multiple consecutive path separators in 'path_prefix' and 'path' are treated
// as if they would be a single path separator for matching purposes.  
extern ssize_t relpath_r(char* _Nullable buf, size_t buf_size, const char* _Nonnull path_prefix, const char* _Nonnull path);


// Copies the path 'path' into the path buffer 'buf' with size 'buf_size'. The
// 'buf_size' includes the trailing '\0' character. The function returns 0 on
// success and -1 on failure. It sets errno to ENAMETOOLONG if the provided path
// does not fit in the destination buffer. Use this function to copy a path while
// making sure that the path to copy isn't larger than expected.
extern int pathcopy_r(char* _Nonnull buf, size_t buf_size, const char* _Nonnull path);


// Appends the path component 'component' to the path stored in the buffer 'buf'
// and returns 0 on success. 'buf_size' is the size of the path buffer 'buf'.
// Note that this size includes space for the trailing '\0' character. If 'buf'
// is NULL then this function calculates the size of the resulting path including
// the trailing '\0' and it returns this size. -1 is returned and errno is set to
// ENAMETOOLONG if the resulting path does not fit in the provided buffer.
// If 'buf' holds an empty string then the 'component' is appended as is to the
// empty string and without removing any leading '/' characters. If 'buf' holds
// a non-empty string then leading '/' characters are stripped from 'component'
// and a single '/' is appended to 'buf' together with the remainder of 'component'.
extern ssize_t pathjoin_r(char* _Nullable buf, size_t buf_size, const char* _Nonnull component);


// Extracts the directory sub-path of the path 'path'. The result is written to
// the buffer 'buf' of size 'buf_size'. The buffer size includes the space for
// the required trailing '\0' character. If 'buf' is NULL then the function
// returns the required buffer size. The function returns "." if path is the
// empty string.
extern ssize_t dirname_r(char* _Nullable buf, size_t buf_size, const char* _Nonnull path);


// Extracts the last path component of the path 'path', stores it in 'buf' and.
// returns 0 on success. 'buf' is of size 'buf_size'. This size includes space
// for the trailing '\0' character. If 'buf' is NULL then this function calculates
// the space needed to store the last path component and returns this number as
// the function result. -1 is returned and errno is set to ENAMETOOLONG if 'buf'
// is not big enough to hold the last path component. Note that this function
// returns a last path component of "." if 'path' is the empty string.
extern ssize_t basename_r(char* _Nullable buf, size_t buf_size, const char* _Nonnull path);


// Similar to basename_r() but returns the stem of the file name only. The stem
// is the filename minus the extension.
extern ssize_t stemname_r(char* _Nullable buf, size_t buf_size, const char* _Nonnull path);


// Similar to basename_r() but returns the extension of the file name only. Returns
// an empty string if the file name has no extension attached to it. The extension
// of a file name starts with the last "." in the file name. Note that there has
// to be at least one non-slash character in front and after the dot for it to
// count as a extension separator.
extern ssize_t extname_r(char* _Nullable buf, size_t buf_size, const char* _Nonnull path);


// Path iterator structure
typedef struct path_iter {
    // Outputs
    int index;              // 0-based component index

    const char* _Nullable   start;      // Pointer to the first character of the current path component. NULL if there is no more component
    const char* _Nullable   end;        // Pointer to the '/' or '\0' following the path component. NULL if there is no more component
    size_t  length;                     // Length of teh path component. 0 if there is no more component
    
    // Internal (do not modify)
    const char* _Nullable   _next_ptr;
} path_iter_t;


// Initialize a path iterator
#define PATH_ITER_INITIALIZER {0, 0, 0, 0, 0}

// Iterates through the path 'path' and returns the next path component on each
// invocation. A pointer to the first character of the path component and a pointer
// that points to the trailing '/' or '\0' of the path component is returned plus
// its length and index in the path. The index of the first path component is 0.
// The index is incremented for each recognized path component. The function
// returns 0 when it recognized a new path component and 1 if all path components
// have been enumerated. The index entry in the iterator marks the index of the
// last recognized path component when the function returns 1. Note that the
// index is set to -1 if the function returns with 1 and no path component has
// been recognized at all. I.e. a path of the form "/" has no recognized path
// component and thus the function will return immediately with 1 as the result
// and index set to -1.
extern int pathnext(path_iter_t* _Nonnull it, const char* _Nonnull path);

__CPP_END

#endif /* _SERENA_PATH_H */
