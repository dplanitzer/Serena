// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "HandlerTable.h"
#include <assert.h>
#include <limits.h>
#include <string.h>
#include <evm/EventMonitor.h>
#include <ext/math.h>
#include <handler/EventMonitorHandler.h>
#include <kern/kalloc.h>
#include <kpi/fd.h>
#include <kpi/syslimits.h>


#define FDTAB_PAGE_SHIFT    7
#define FDTAB_PAGE_SIZE     (1 << FDTAB_PAGE_SHIFT)


void HandlerTable_Init(HandlerTable* _Nonnull self)
{
    self->table = NULL;
    self->table_size = 0;
    self->max_fd_num = -1;
    self->monitors = DEQUE_INIT;
    mtx_init(&self->mtx);
}

void HandlerTable_Deinit(HandlerTable* _Nonnull self)
{
    HandlerTable_CloseAll(self);
    mtx_deinit(&self->mtx);
}

// Ends everything that depends on the descriptor 'fd'. Must be called before the
// handler is removed from the slot. This has to happen while holding the table lock:
// - the descriptor could otherwise be reused for a different file before its old
//   registrations are gone
// - a monitor must not disappear from the list of monitors as long as it still has
//   registrations. We wouldn't find those anymore when their descriptor is closed.
//
// The caller releases the handler after it has dropped the table lock because this
// can take a while. Ie buffered data is drained.
static void _disconnect_fd_slot(HandlerTable* _Nonnull _Locked self, int fd)
{
    fd_slot_t* slot = &self->table[fd];

    if (slot->isMonitored) {
        deque_for_each(&self->monitors, EventMonitor, it,
            (void)EventMonitor_RemoveRegistration(it, EVM_SRC_FD, fd);
        )
        slot->isMonitored = false;
    }

    if (slot->hnd->isPrivate) {
        Handler_Shutdown(slot->hnd);

        if (Handler_GetType(slot->hnd) == FD_TYPE_EVENT_MONITOR) {
            deque_remove(&self->monitors, &EventMonitorHandler_GetMonitor(slot->hnd)->table_qe);
        }
    }
}

static errno_t _ensure_fd_slot_exists(HandlerTable* _Nonnull _Locked self, int fd_slot)
{
    decl_try_err();
    void* new_table;

    if (self->table_size > fd_slot) {
        return EOK;
    }
    if (fd_slot > _FDNO_MAX) {
        return EMFILE;
    }


    const int new_page_count = (fd_slot >> FDTAB_PAGE_SHIFT) + 1;
    const int new_table_size = new_page_count * FDTAB_PAGE_SIZE;
    const int new_memblk_size = new_table_size * sizeof(fd_slot_t);
    if (new_memblk_size < 0) {
        // overflow
        return EMFILE;
    }


    err = kalloc_cleared(new_memblk_size, &new_table);
    if (err == EOK) {
        if (self->table) {
            memcpy(new_table, self->table, sizeof(fd_slot_t) * (self->max_fd_num + 1));
            kfree(self->table);
        }

        self->table = new_table;
        self->table_size = new_table_size;
    }

    return err;
}

static errno_t _alloc_fd_slot(HandlerTable* _Nonnull _Locked self, int min_fd, int* _Nonnull out_fd)
{
    decl_try_err();

    do {
        // The table may be bigger than _FDNO_MAX + 1 slots because it grows in
        // whole pages. Never hand out a descriptor above _FDNO_MAX.
        const int last_fd = __min(self->table_size - 1, _FDNO_MAX);

        for (int i = min_fd; i <= last_fd; i++) {
            if (self->table[i].hnd == NULL) {
                *out_fd = i;
                self->max_fd_num = __max(self->max_fd_num, i);
                return EOK;
            }
        }

        if (self->table_size > _FDNO_MAX) {
            return EMFILE;
        }
        err = _ensure_fd_slot_exists(self, __max(min_fd, self->table_size));
    } while (err == EOK);

    return err;
}

static void _clear_fd_slot(HandlerTable* _Nonnull _Locked self, int fd)
{
    self->table[fd].hnd = NULL;
    self->table[fd].flags = 0;
    self->table[fd].isMonitored = false;

    if (fd == self->max_fd_num) {
        while (self->max_fd_num >= 0 && self->table[self->max_fd_num].hnd == NULL) {
            self->max_fd_num--;
        }
    }
}

errno_t HandlerTable_AdoptHandler(HandlerTable* _Nonnull self, HandlerRef _Consuming _Nonnull hnd, fd_flags_t slotFlags, int * _Nonnull pOutIoc)
{
    decl_try_err();
    int new_fd = -1;

    // A private handler can't be passed to another process. Don't let it become the
    // stdin, stdout or stderr of a program that has closed its standard descriptors
    const int min_fd = (hnd->isPrivate) ? FD_STDERR + 1 : 0;

    mtx_lock(&self->mtx);

    err = _alloc_fd_slot(self, min_fd, &new_fd);
    if (err == EOK) {
        self->table[new_fd].hnd = hnd;
        self->table[new_fd].flags = (uint8_t)(slotFlags & O_SLOTMASK);
        self->table[new_fd].isMonitored = false;

        if (Handler_GetType(hnd) == FD_TYPE_EVENT_MONITOR) {
            deque_add_last(&self->monitors, &EventMonitorHandler_GetMonitor(hnd)->table_qe);
        }
    }

    mtx_unlock(&self->mtx);

    *pOutIoc = new_fd;
    return err;
}

errno_t HandlerTable_CopyHandler(HandlerTable* _Nonnull self, int fd, HandlerRef _Nullable * _Nonnull pOutHandler, fd_flags_t* _Nullable pOutSlotFlags)
{
    decl_try_err();

    mtx_lock(&self->mtx);

    if (fd >= 0 && fd <= self->max_fd_num && self->table[fd].hnd) {
        *pOutHandler = Object_Retain(self->table[fd].hnd);
        if (pOutSlotFlags) {
            *pOutSlotFlags = self->table[fd].flags;
        }
    }
    else {
        err = EBADF;
    }
    
    mtx_unlock(&self->mtx);
    return err;
}

errno_t HandlerTable_SetFlags(HandlerTable* _Nonnull self, int fd, int op, fd_flags_t flags, fd_flags_t* _Nonnull pOldFlags)
{
    decl_try_err();
    fd_flags_t old_hnd_flags = 0;
    int old_slot_flags = 0;

    mtx_lock(&self->mtx);

    if (fd < 0 || fd > self->max_fd_num || self->table[fd].hnd == NULL) {
        throw(EBADF);
    }


    fd_slot_t* slot = &self->table[fd];
    const int new_slot_flags = flags & O_SLOTMASK;

    // A private handler never survives an exec
    if (slot->hnd->isPrivate && (new_slot_flags & O_PERSISTEXEC) != 0
        && (op == FD_FOP_ADD || op == FD_FOP_REPLACE)) {
        throw(EPERM);
    }

    // Update the handler flags first because this validates 'op'
    try(Handler_SetFlags(slot->hnd, op, flags & ~O_SLOTMASK, &old_hnd_flags));
    old_slot_flags = slot->flags;

    switch (op) {
        case FD_FOP_REPLACE:
            slot->flags = (uint8_t)new_slot_flags;
            break;

        case FD_FOP_ADD:
            slot->flags = (uint8_t)(old_slot_flags | new_slot_flags);
            break;

        case FD_FOP_REMOVE:
            slot->flags = (uint8_t)(old_slot_flags & ~new_slot_flags);
            break;

        default:
            // _FD_FOP_NOP
            break;
    }

catch:
    mtx_unlock(&self->mtx);

    *pOldFlags = (old_hnd_flags & ~O_SLOTMASK) | old_slot_flags;
    return err;
}

errno_t HandlerTable_DupHandler(HandlerTable* _Nonnull self, int fd, int min_fd, int * _Nonnull pOutNewIoc)
{
    decl_try_err();
    int new_fd = -1;

    mtx_lock(&self->mtx);

    if (fd < 0 || fd > self->max_fd_num || self->table[fd].hnd == NULL) {
        err = EBADF;
    }
    else if (min_fd < 0 || min_fd > _FDNO_MAX) {
        err = EINVAL;
    }
    else if (self->table[fd].hnd->isPrivate) {
        err = EPERM;
    }
    else {
        err = _alloc_fd_slot(self, min_fd, &new_fd);
        if (err == EOK) {
            // A new descriptor does not inherit the descriptor flags
            self->table[new_fd].hnd = Object_Retain(self->table[fd].hnd);
            self->table[new_fd].flags = 0;
            self->table[new_fd].isMonitored = false;
        }
    }

    mtx_unlock(&self->mtx);

    *pOutNewIoc = new_fd;
    return err;
}

errno_t HandlerTable_DupHandlerTo(HandlerTable* _Nonnull self, int fd, HandlerTable* _Nonnull other, int target_fd)
{
    decl_try_err();
    HandlerRef hnd_to_close = NULL;

    mtx_lock(&self->mtx);
    if (self != other) {
        mtx_lock(&other->mtx);
    }

    if (fd < 0 || fd > self->max_fd_num || self->table[fd].hnd == NULL) {
        throw(EBADF);
    }
    if (target_fd < 0 || target_fd > _FDNO_MAX) {
        throw(EBADF);
    }
    if (self->table[fd].hnd->isPrivate) {
        throw(EPERM);
    }
    if (self == other && fd == target_fd) {
        // Duplicating a descriptor onto itself changes nothing. Keep its flags
        goto catch;
    }


    if (target_fd <= other->max_fd_num) {
        // target-fd slot exists: close the existing fd and replace with the new one
        hnd_to_close = other->table[target_fd].hnd;
        if (hnd_to_close) {
            _disconnect_fd_slot(other, target_fd);
        }
    }
    else {
        // target_fd slot does not exist: allocate it
        try(_ensure_fd_slot_exists(other, target_fd));
    }

    // A new descriptor does not inherit the descriptor flags
    other->table[target_fd].hnd = Object_Retain(self->table[fd].hnd);
    other->table[target_fd].flags = 0;
    other->table[target_fd].isMonitored = false;
    other->max_fd_num = __max(other->max_fd_num, target_fd);


catch:
    if (self != other) {
        mtx_unlock(&other->mtx);
    }
    mtx_unlock(&self->mtx);

    // We close the old handler outside the table lock because the close can
    // take a while. Ie buffered data is drained.
    // Also note that we always treat a close as successful because the handler
    // is in fact always closed even if it encounters a problem while doing so.
    if (hnd_to_close) {
        Object_Release(hnd_to_close);
    }

    return err;
}

errno_t HandlerTable_CloseHandler(HandlerTable* _Nonnull self, int fd)
{
    decl_try_err();
    HandlerRef hnd = NULL;

    // Do the actual handler close outside the table lock because the close
    // may take some time to execute. Ie it's synchronously draining some buffered
    // data.
    mtx_lock(&self->mtx);

    if (fd >= 0 && fd <= self->max_fd_num && self->table[fd].hnd) {
        hnd = self->table[fd].hnd;
        _disconnect_fd_slot(self, fd);
        _clear_fd_slot(self, fd);
    }

    mtx_unlock(&self->mtx);

    if (hnd) {
        Object_Release(hnd);
    }
    else {
        err = EBADF;
    }

    return err;
}

static void _monitored_handler_retain(void* _Nonnull object)
{
    Object_Retain(object);
}

static void _monitored_handler_release(void* _Nonnull object)
{
    Object_Release(object);
}

static bool _monitored_handler_query(void* _Nonnull object, EventRegistration* _Nonnull reg, evm_event_t* _Nonnull evt)
{
    return Handler_QueryEvents(object, reg, evt);
}

static const EventSourceMethods g_monitored_handler_methods = {
    _monitored_handler_retain,
    _monitored_handler_release,
    _monitored_handler_query
};

errno_t HandlerTable_MonitorDescriptor(HandlerTable* _Nonnull self, EventMonitorRef _Nonnull monitor, const evm_change_t* _Nonnull chg)
{
    decl_try_err();
    evm_change_t the_chg = *chg;
    const int fd = the_chg.id;
    EventSource* source = NULL;

    if ((the_chg.events & ~(FD_EVT_READABLE | FD_EVT_WRITABLE | FD_EVT_HANGUP | FD_EVT_ERROR)) != 0) {
        return EINVAL;
    }

    mtx_lock(&self->mtx);

    if (fd < 0 || fd > self->max_fd_num || self->table[fd].hnd == NULL) {
        throw(EBADF);
    }

    HandlerRef hnd = self->table[fd].hnd;
    const fd_flags_t flags = Handler_GetFlags(hnd);

    // Ask the handler first: something that can't be monitored always fails with EINVAL
    try(Handler_GetEventSource(hnd, &the_chg, &source));
    if (((the_chg.events & FD_EVT_READABLE) != 0 && (flags & O_RDONLY) == 0)
        || ((the_chg.events & FD_EVT_WRITABLE) != 0 && (flags & O_WRONLY) == 0)) {
        throw(EBADF);
    }

    // The registration has only a weak reference to the handler. It goes away before
    // the handler is removed from the slot. See _disconnect_fd_slot()
    try(EventMonitor_AddRegistration(monitor, &the_chg, source, &g_monitored_handler_methods, hnd));
    self->table[fd].isMonitored = true;

catch:
    mtx_unlock(&self->mtx);

    return err;
}

void HandlerTable_RemoveRegistrations(HandlerTable* _Nonnull self, int type, int id)
{
    mtx_lock(&self->mtx);
    deque_for_each(&self->monitors, EventMonitor, it,
        (void)EventMonitor_RemoveRegistration(it, type, id);
    )
    mtx_unlock(&self->mtx);
}

void HandlerTable_CloseAll(HandlerTable* _Nonnull self)
{
    fd_slot_t* table;
    int max_fd_num;

    mtx_lock(&self->mtx);
    table = self->table;
    max_fd_num = self->max_fd_num;

    for (int i = 0; i <= max_fd_num; i++) {
        if (table[i].hnd) {
            _disconnect_fd_slot(self, i);
        }
    }

    self->table = NULL;
    self->table_size = 0;
    self->max_fd_num = -1;
    mtx_unlock(&self->mtx);


    for (int i = 0; i <= max_fd_num; i++) {
        if (table[i].hnd) {
            Object_Release(table[i].hnd);
            table[i].hnd = NULL;
        }
    }
    kfree(table);
}

void HandlerTable_CloseHandlersOnExec(HandlerTable* _Nonnull self)
{
    int fd;

    mtx_lock(&self->mtx);
    fd = self->max_fd_num;

    for (;;) {
        HandlerRef hnd = NULL;

        while (fd >= 0 && hnd == NULL) {
            HandlerRef cur = self->table[fd].hnd;

            if (cur && (self->table[fd].flags & O_PERSISTEXEC) == 0) {
                hnd = cur;
                _disconnect_fd_slot(self, fd);
                _clear_fd_slot(self, fd);
            }
            fd--;
        }

        if (hnd == NULL) {
            break;
        }


        // Close the handler outside the table lock because the close may take
        // a while (see HandlerTable_CloseHandler()). The table may have changed
        // while we didn't hold the lock: continue below the current highest fd.
        mtx_unlock(&self->mtx);
        Object_Release(hnd);
        mtx_lock(&self->mtx);

        fd = __min(fd, self->max_fd_num);
    }


    // The new process image starts out with no descriptor flags. The event monitors
    // are gone and thus nobody monitors the remaining descriptors anymore
    for (int i = 0; i <= self->max_fd_num; i++) {
        self->table[i].flags = 0;
        self->table[i].isMonitored = false;
    }

    mtx_unlock(&self->mtx);
}
