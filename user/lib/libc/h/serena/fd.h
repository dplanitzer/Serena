// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _SERENA_FD_H
#define _SERENA_FD_H 1

#include <kpi/_seek.h>
#include <kpi/attr.h>
#include <kpi/fd.h>
#include <kpi/nanotime.h>
#include <serena/types.h>

__CPP_BEGIN

// Closes the given I/O channel. All still pending data is written to the
// underlying device and then all resources allocated to the I/O channel are
// freed. If this function encounters an error while flushing pending data to
// the underlying device, then this error is recorded and returned by this
// function. However, note that the error does not stop this function from
// closing the channel. The I/O channel is guaranteed to be closed once this
// function returns. The error returned here is in this sense purely advisory.
// @Concurrency: Safe
extern int fd_close(int fd);


// Reads up to 'nbytes' bytes from the I/O channel 'fd' and writes them to the
// buffer 'buf'. The buffer must be big enough to hold 'nbytes' bytes. If at
// least one byte could be read successfully then the actual number of bytes
// read is returned as a positive number. If no bytes are available for reading
// because EOF is encountered then 0 is returned instead. If an error is
// encountered before at least one byte could be successfully read then -1 is
// returned and errno is set to a suitable error code. If however at least one
// byte could be successfully read before an error is encountered then all the
// successfully read bytes are returned.
// @Concurrency: Safe
extern ssize_t fd_read(int fd, void* _Nonnull buf, size_t nbytes);

// Writes up to 'nbytes' bytes to the I/O channel 'fd'. The bytes are taken from
// the buffer 'buf' which must be big enough to hold 'nbytes' bytes. The number
// of bytes actually written is returned as a positive number. -1 is returned if
// an error is encountered before at least one byte could be successfully written
// to the destination. The errno variable is set to a suitable error in this
// case.
// @Concurrency: Safe
extern ssize_t fd_write(int fd, const void* _Nonnull buf, size_t nbytes);


// Sets the current file position. Note that the file position may be set to a
// value past the current file size. Doing this implicitly expands the size of
// the file to encompass the new file position. The byte range between the old
// end of file and the new end of file is automatically filled with zero bytes.
// @Concurrency: Safe
extern off_t fd_seek(int fd, off_t offset, int whence);


// Similar to fs_truncate() but operates on the open file identified by 'fd'.
// Also frees blocks past the new end of the file that were allocated with
// fd_preallocate().
// @Concurrency: Safe
extern int fd_truncate(int fd, off_t length);

// Allocates the disk blocks for the first 'size' bytes of the regular file 'fd'
// before the data is written. The size of the file and the file position don't
// change. Writing to this part of the file later on uses the allocated blocks.
// 'fd' must be open for writing. 'flags' must be FD_ALLOC_CONTIGUOUS:
// FD_ALLOC_CONTIGUOUS  the blocks are next to each other on the disk. The file
//                      must not have any blocks yet
// Call fd_truncate() with the current size of the file to free the allocated
// blocks past the end of the file.
// Returns 0 on success. Returns -1, sets errno and allocates nothing if:
// EINVAL   'size' is <= 0, 'flags' is not valid, the file already has blocks or
//          'fd' is not a regular file on a disk
// EBADF    'fd' is not open for writing
// EFBIG    'size' is bigger than the maximum file size
// ENOSPC   there are not enough free blocks next to each other
// @Concurrency: Safe
extern int fd_preallocate(int fd, off_t size, int flags);


// Returns a copy of file/directory attributes. Similar to fs_attr() but
// operates on the file descriptor 'fd'.
// @Concurrency: Safe
extern int fd_attr(int fd, fs_attr_t* _Nonnull attr);


// Convenience function that returns the type of the descriptor. FD_TYPE_INVAL
// is returned if the descriptor is not valid.
// @Concurrency: Safe
extern int fd_type(int fd);


// Returns a copy of the current descriptor flags. -1 is returned and errno is
// set to a suitable error if the descriptor 'fd' is not valid.
// Note that O_NONBLOCK and O_PERSISTEXEC belong to the descriptor 'fd' itself
// while all other flags belong to the I/O channel that 'fd' refers to. The I/O
// channel may be shared with other descriptors in this or other processes (e.g.
// after a fd_dup() or if it was passed to a child process). A new descriptor that
// fd_dup(), fd_dup_to() or a spawn action creates starts out without O_NONBLOCK
// and O_PERSISTEXEC. proc_exec() clears both flags on all descriptors that stay
// open.
// @Concurrency: Safe
extern fd_flags_t fd_flags(int fd);

// Atomically updates the descriptor flags by combining the current descriptor
// flags with the modifiable flags 'flags' based on the combination operation
// 'op'. Note that this function only updates those descriptor flags which are
// in the modifiable subset (O_MODMASK). All other flags are silently ignored.
// Returns the O_MODMASK subset of the old flags on success and -1 on failure.
// @Concurrency: Safe
extern fd_flags_t fd_setflags(int fd, int op, fd_flags_t flags);


// Creates a new reference to the descriptor 'fd' and assigns it to a new
// descriptor which it returns. The newly allocated descriptor id is greater or
// equal 'min_fd'. Returns -1 and sets errno accordingly on an error.
// @Concurrency: Safe
extern int fd_dup(int fd, int min_fd);

// Creates a new reference to the existing descriptor 'fd' and assigns it to the
// descriptor 'target_fd'. 'target_fd' is closed if it is a valid descriptor. An
// unused is selected if 'target_fd' is < 0.
// Returns -1 and sets errno appropriately on an error.
extern int fd_dup_to(int fd, int target_fd);


// Invokes a descriptor resource specific function. A descriptor is a handle to
// an in-kernel resource and this function allows you to call a function on that
// resource.
// The number of arguments is limited and the limit depends on the CPU type: 'fd', 'cmd'
// and the arguments of the command must not take up more than 7 words on 68k. A 64bit
// argument counts as two words. The limit is not checked.
// Returns the result of the command, which is >= 0, if the command was successful. This
// is 0 if the command doesn't return a result this way. Returns -1 and sets errno
// appropriately on an error.
// @Concurrency: Safe
extern int fd_cntl(int fd, int cmd, ...);

__CPP_END

#endif /* _SERENA_FD_H */
