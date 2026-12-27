// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef HandlerTable_h
#define HandlerTable_h

#include <handler/Handler.h>
#include <sched/mtx.h>


// A descriptor slot. 'flags' holds the descriptor flags (O_SLOTMASK subset).
// These flags belong to the descriptor and not to the handler which may be
// shared by multiple descriptors in this and other processes.
typedef struct fd_slot {
    HandlerRef _Nullable    hnd;
    uint8_t                 flags;
    uint8_t                 reserved;
} fd_slot_t;


typedef struct HandlerTable {
    fd_slot_t* _Nonnull     table;
    int                     table_size;
    int                     max_fd_num;
    mtx_t                   mtx;
} HandlerTable;


extern void HandlerTable_Init(HandlerTable* _Nonnull self);
extern void HandlerTable_Deinit(HandlerTable* _Nonnull self);

// Finds an empty slot in the handler table and stores the handler there.
// 'slotFlags' are the descriptor flags of the new descriptor. Only the
// O_SLOTMASK subset is used; all other flags are ignored.
// Returns the handler descriptor and EOK on success and a suitable error and
// -1 otherwise. Note that this function takes ownership of the provided handler
// on success only. The caller keeps ownership and has to release the handler if
// this function fails.
// A private handler never gets the descriptor of a standard stream.
extern errno_t HandlerTable_AdoptHandler(HandlerTable* _Nonnull self, HandlerRef _Consuming _Nonnull hnd, fd_flags_t slotFlags, int * _Nonnull pOutIoc);

// Returns and updates the flags of the descriptor 'fd'. The flags in O_SLOTMASK
// are applied to the descriptor and all other modifiable flags to the handler
// (see Handler_SetFlags()). 'op' is one of the FD_FOP_ modes. Returns the
// combined old flags (handler flags + descriptor flags) in 'pOldFlags'.
// Returns EPERM if O_PERSISTEXEC should be set on a private handler.
extern errno_t HandlerTable_SetFlags(HandlerTable* _Nonnull self, int fd, int op, fd_flags_t flags, fd_flags_t* _Nonnull pOldFlags);

// Returns the handler that is named by the descriptor 'fd'. The handler is
// guaranteed to stay alive until it is released. You should release the handler
// by calling Object_Release() once done. Returns the handler and EOK on success
// and a suitable error otherwise. 'pOutSlotFlags' receives the descriptor flags
// of 'fd' at the time of the call. They have to be passed to the read() and
// write() methods of the handler.
extern errno_t HandlerTable_CopyHandler(HandlerTable* _Nonnull self, int fd, HandlerRef _Nullable * _Nonnull pOutHandler, fd_flags_t* _Nullable pOutSlotFlags);

// Creates a new named reference of the handler 'fd'. The new descriptor/name
// value will be at least 'min_fd'. The new descriptor starts out with no
// descriptor flags (O_NONBLOCK and O_PERSISTEXEC are clear). Returns EPERM if the
// handler is private.
extern errno_t HandlerTable_DupHandler(HandlerTable* _Nonnull self, int fd, int min_fd, int * _Nonnull pOutNewIoc);

// Assigns a new reference of the existing handler 'fd' to 'target_fd'. If
// 'target_fd" names an existing handler then this handler is implicitly
// closed. 'target_fd' starts out with no descriptor flags (O_NONBLOCK and
// O_PERSISTEXEC are clear). Returns EPERM if the handler is private.
extern errno_t HandlerTable_DupHandlerTo(HandlerTable* _Nonnull self, int fd, HandlerTable* _Nonnull other, int target_fd);

// Closes the handler at the index 'fd'. Releasing a handler means that
// the entry (name/descriptor) 'fd' is removed from the table and that one
// strong reference is dropped. The handler is closed altogether if the last
// reference is removed. Returns EBADF if 'fd' does not name an open handler and
// EOK otherwise. The close itself always succeeds.
extern errno_t HandlerTable_CloseHandler(HandlerTable* _Nonnull self, int fd);

// Close all handlers.
extern void HandlerTable_CloseAll(HandlerTable* _Nonnull self);

// Closes all descriptors that don't have the O_PERSISTEXEC flag set. Clears the
// descriptor flags of all others. Must only be called once the exec can't fail
// anymore.
extern void HandlerTable_CloseHandlersOnExec(HandlerTable* _Nonnull self);

#endif /* HandlerTable_h */
