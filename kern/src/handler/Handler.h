// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#ifndef Handler_h
#define Handler_h

#include <stdarg.h>
#include <stdbool.h>
#include <ext/atomic.h>
#include <kern/errno.h>
#include <kobj/Object.h>
#include <kpi/attr.h>
#include <kpi/fd.h>
#include <kpi/ioctl.h>
#include <kpi/types.h>
#include <kpi/_seek.h>

struct EventRegistration;
struct EventSource;
struct evm_change;
struct evm_event;


// A handler object acts as a bridge between a user space descriptor and the
// corresponding in-kernel object. E.g. a file, driver instance, pipe, etc.
// Thus a handler can assume that its I/O functions will always be invoked on
// behalf of a user space process and that the kernel will never create a
// handler for use inside the kernel.
//
// The handler base class does not implement any operations. It expects that
// subclasses implement the logic of making the read, write, seek, etc
// operations work. A particular handler subclass may add more operations.
//
// The semantic expectations of a handler are:
// - multiple operations may be started in parallel and run in parallel. However
//   a handler subclass may impose limits on the kind of operations that can run
//   in parallel and the number of operations that can run in parallel.
//
// - the implementation of each operation (read, write, etc) has to call
//   Handler_GetFlags() *once at the beginning* and then act on the flags snapshot
//   that it has received. The flags shall be kept unmodified throughout the
//   execution of the operation.
//
// - O_NONBLOCK is not a handler flag. It belongs to the descriptor through which
//   the operation is invoked. The read and write operations receive it in
//   'slotFlags' (see O_SLOTMASK).
//
// - Code which wants to issue an operation on a handler has to hold a strong
//   reference to the handler and has to maintain it until the operation has
//   returned.
//
// - a handler is "closed" when the last strong reference to it is dropped.
//
// - a private handler belongs to a single descriptor in a single process. It can
//   not be duplicated or shared. shutdown() is called when its descriptor is closed.
//
open_class(Handler, Object,
    atomic_int  flags;
    int         type;           // Constant
    bool        isPrivate;      // Constant. Set by the constructor of the subclass
);
open_class_funcs(Handler, Object,

    // Reads up to 'nBytesToRead' bytes of data from the (current position of the)
    // handler and returns it in 'pBuffer'. An handler may read less data
    // than request. The actual number of bytes read is returned in 'nOutBytesRead'.
    // If 0 is returned then the channel contains no more data. This is also known
    // as the end-of-file condition. If an error is encountered then a suitable
    // error code is returned and the value of 'nOutBytesRead' is undefined. The
    // caller must not use it. An error condition is only returned if a channel
    // can not read at least one byte. If it can read at least one byte then the
    // number of bytes successfully read is returned and no error code.
    // 'slotFlags' are the flags of the descriptor that is used for the read. A
    // read that would have to wait fails with EAGAIN if O_NONBLOCK is set.
    errno_t (*read)(void* _Nonnull self, fd_flags_t slotFlags, void* _Nonnull pBuffer, ssize_t nBytesToRead, ssize_t* _Nonnull nOutBytesRead);

    // Writes up to 'nBytesToWrite' bytes to the handler. Works similar to
    // how read() works.
    errno_t (*write)(void* _Nonnull self, fd_flags_t slotFlags, const void* _Nonnull pBuffer, ssize_t nBytesToWrite, ssize_t* _Nonnull nOutBytesWritten);

    // Sets the current file position of an handler. Returns ESPIPE by
    // default. A channel that supports seeking should override this method and
    // lock the channel and then invoke do_seek().
    errno_t (*seek)(void* _Nonnull self, off_t offset, off_t* _Nullable pOutOldPosition, int whence);

    // Returns the attributes of the Inode to which the handler is connected.
    // Override: Optional
    // Default: Returns EINVAL
    errno_t (*getAttributes)(void* _Nonnull self, fs_attr_t* _Nonnull attr);

    // Reduces or increases the size of a regular file if the handler is connected
    // to an Inode.
    // Override: Optional
    // Default: Returns EINVAL
    errno_t (*truncate)(void* _Nonnull self, off_t length);

    // Allocates the blocks for the first 'size' bytes of a regular file if the
    // handler is connected to an Inode. Doesn't change the size of the file.
    // Override: Optional
    // Default: Returns EINVAL
    errno_t (*preallocate)(void* _Nonnull self, off_t size, int flags);

    // Execute a resource specific command. A command may return an integer >= 0 in
    // 'pOutResult'. It is what fd_cntl() returns to user space if the command was
    // successful. The caller has set it to 0. So a command that has no result doesn't
    // have to touch it. The result is ignored if the command fails.
    errno_t (*control)(void* _Nonnull self, int cmd, va_list ap, int* _Nonnull pOutResult);

    // Called when the descriptor of a private handler is closed. Operations that
    // are still in progress hold a reference to the handler. This method has to
    // abort them if they could go on forever otherwise. Called while holding the
    // lock of the handler table. Must be quick.
    // Override: Optional
    // Default: Does nothing
    void (*shutdown)(void* _Nonnull self);

    // Returns the event source that has to be observed to find out about a state
    // change of the handler. 'chg' describes the events that the program wants to
    // receive. This method checks the thresholds and replaces default values with
    // the real ones. The caller checks that the events match the access mode. The
    // event source must stay valid as long as the handler exists.
    // Called while holding the lock of the handler table. Must not block.
    // Override: Optional. A handler that overrides it has to override queryEvents()
    // Default: Returns EINVAL. The handler can't be registered with an event monitor
    errno_t (*getEventSource)(void* _Nonnull self, struct evm_change* _Nonnull chg, struct EventSource* _Nullable * _Nonnull pOutSource);

    // Returns true if the handler is ready with respect to the registration 'reg'
    // and stores the current events and byte counts in 'evt'. Must not change the
    // state of the handler. Called without holding any lock.
    // Override: Optional
    // Default: Returns false
    bool (*queryEvents)(void* _Nonnull self, const struct EventRegistration* _Nonnull reg, struct evm_event* _Nonnull evt);
);


// Returns the handler type.
#define Handler_GetType(/*_Nonnull*/ __self) \
(((HandlerRef)(__self))->type)


// Descriptor flags that belong to a descriptor (a handler table slot) and not
// to the handler. A handler is shared by all descriptors that refer to it, in
// this process and in other processes. A handler never stores these flags. They
// are passed to those handler methods that need them.
#define O_SLOTMASK  (O_NONBLOCK | O_PERSISTEXEC)

// Returns the handler flags that were passed to it at open() time. Never includes
// the descriptor flags (O_SLOTMASK).
#define Handler_GetFlags(/*_Nonnull*/ __self) \
((fd_flags_t)atomic_int_load(&((HandlerRef)(__self))->flags))

// Returns true if the handler was opened with O_INFONLY.
#define Handler_IsInfoOnly(/*_Nonnull*/ __self) \
((Handler_GetFlags(__self) & O_INFONLY) == O_INFONLY)

// Returns true if the handler was opened with an access mode that allows the
// execution of the I/O command 'cmd' (see IOCMD_ACCESSMODE()). A handler that was
// opened with O_INFONLY only allows information commands. A control()
// override should check this in every case of its command switch, i.e. after
// it has recognized the command. Unknown commands must still return
// ENOTIOCTLCMD and not EBADF, so that user space can detect whether a handler
// supports a command.
#define Handler_HasCommandAccess(/*_Nonnull*/ __self, __cmd) \
((Handler_GetFlags(__self) & IOCMD_ACCESSMODE(__cmd)) != 0 || (Handler_IsInfoOnly(__self) && IOCMD_IS_INFO(__cmd)))

// Updates the handler flags. Note that only a subset of the flags are modifiable
// (O_MODMASK without O_SLOTMASK). All other flags are ignored.
extern errno_t Handler_SetFlags(HandlerRef _Nonnull self, int op, fd_flags_t flags, fd_flags_t* _Nullable pOldFlags);


#define Handler_Read(__self, __slotFlags, __pBuffer, __nBytesToRead, __nOutBytesRead) \
invoke_n(read, Handler, __self, __slotFlags, __pBuffer, __nBytesToRead, __nOutBytesRead)

#define Handler_Write(__self, __slotFlags, __pBuffer, __nBytesToWrite, __nOutBytesWritten) \
invoke_n(write, Handler, __self, __slotFlags, __pBuffer, __nBytesToWrite, __nOutBytesWritten)

#define Handler_Seek(__self, __offset, __pOutNewPos, __whence) \
invoke_n(seek, Handler, __self, __offset, __pOutNewPos, __whence)

#define Handler_GetAttributes(__self, __attr) \
invoke_n(getAttributes, Handler, __self, __attr)

#define Handler_Truncate(__self, __length) \
invoke_n(truncate, Handler, __self, __length)

#define Handler_Preallocate(__self, __size, __flags) \
invoke_n(preallocate, Handler, __self, __size, __flags)

#define Handler_Control(__self, __cmd, __ap, __pOutResult) \
invoke_n(control, Handler, __self, __cmd, __ap, __pOutResult)

#define Handler_Shutdown(__self) \
invoke_0(shutdown, Handler, __self)

#define Handler_GetEventSource(__self, __chg, __pOutSource) \
invoke_n(getEventSource, Handler, __self, __chg, __pOutSource)

#define Handler_QueryEvents(__self, __reg, __evt) \
invoke_n(queryEvents, Handler, __self, __reg, __evt)

#define Handler_Super_Control(__selfClass, __cmd, __ap, __pOutResult) \
super_n(control, Handler, __selfClass, self, __cmd, __ap, __pOutResult)


//
// Subclassers
//

// Creates an instance of an handler. Subclassers should call this method in
// their own constructor implementation and then initialize the subclass specific
// properties. 
extern errno_t Handler_Create(Class* _Nonnull pClass, int type, fd_flags_t oflags, HandlerRef _Nullable * _Nonnull pOutHandler);

// Implements the actual seek logic. 'endPos' is the end position of the
// seekable space. This typically corresponds to the length of the seekable
// space. This parameter is only needed if 'whence' == SEEK_END. 
extern errno_t do_seek(off_t offset, int whence, off_t endPos, off_t* _Nonnull pos);

#endif /* Handler_h */
