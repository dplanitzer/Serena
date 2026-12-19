//
//  KfsDirectory.c
//  kernel
//
//  Created by Dietmar Planitzer on 2/18/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include "KfsDirectory.h"
#include "KernFSPriv.h"
#include <string.h>
#include <filesystem/FSUtilities.h>
#include <handler/InodeHandler.h>


errno_t KfsDirectory_Create(KernFSRef _Nonnull fs, ino_t inid, fs_perms_t fsperms, uid_t uid, gid_t gid, ino_t pnid, KfsNodeRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    nanotime_t now;
    KfsDirectoryRef self = NULL;

    FSGetCurrentTime(&now);
    
    try(Inode_Create(
        class(KfsDirectory),
        (FilesystemRef)fs,
        inid,
        FS_FTYPE_DIR,
        fsperms,
        uid,
        gid,
        1,
        0ll,
        &now,
        &now,
        &now,
        pnid,
        (InodeRef*)&self));
    try(KfsDirectory_InsertEntry(self, inid, false, &kPathComponent_Self));
    try(KfsDirectory_InsertEntry(self, pnid, false, &kPathComponent_Parent));
    
catch:
    if (err != EOK) {
        Inode_Destroy((InodeRef)self);
        self = NULL;
    }
    *pOutSelf = (KfsNodeRef)self;
    return err;
}

void KfsDirectory_deinit(KfsDirectoryRef _Nonnull self)
{
    deque_for_each(&self->entries, KfsDirectoryEntry, it,
        FSDeallocate(it);
    )
}

// Returns true if the directory contains nothing except "." and ".."
bool KfsDirectory_IsEmpty(KfsDirectoryRef _Nonnull _Locked self)
{
    size_t count = 0;

    deque_for_each(&self->entries, KfsDirectoryEntry, it,
        count++;
        if (count > 2) {
            break;
        }
    )

    return (count <= 2) ? true : false;
}

errno_t _Nullable KfsDirectory_GetEntryForName(KfsDirectoryRef _Nonnull _Locked self, const PathComponent* _Nonnull pc, KfsDirectoryEntry* _Nullable * _Nonnull pOutEntry)
{
    *pOutEntry = NULL;

    if (pc->count == 0) {
        return ENOENT;
    }
    else if (pc->count > MAX_NAME_LENGTH) {
        return ENAMETOOLONG;
    }

    deque_for_each(&self->entries, KfsDirectoryEntry, it,
        if (PathComponent_EqualsString(pc, it->name, it->nameLength)) {
            *pOutEntry = it;
            return EOK;
        }
    )

    return ENOENT;
}

errno_t KfsDirectory_GetNameOfEntryWithId(KfsDirectoryRef _Nonnull _Locked self, ino_t inid, MutablePathComponent* _Nonnull mpc)
{
    deque_for_each(&self->entries, KfsDirectoryEntry, it,
        if (it->inid == inid) {
            return MutablePathComponent_SetString(mpc, it->name, it->nameLength);
        }
    )

    mpc->count = 0;
    return ENOENT;
}

// Validates that adding an entry with name 'name' and file type 'type' to this
// directory is possible. This checks things like the length of the filename and
// the link count of this directory. Returns EOK if adding the entry is possible.
// The expectation is that 'self' is locked before this function is called and
// that 'self' remains locked until after the directory entry has been added to
// self.
errno_t KfsDirectory_CanAcceptEntry(KfsDirectoryRef _Nonnull _Locked self, const PathComponent* _Nonnull name, fs_ftype_t ftype)
{
    if (name->count > MAX_NAME_LENGTH) {
        return ENAMETOOLONG;
    }

    if (ftype == FS_FTYPE_DIR) {
        // Adding a subdirectory increments our link count by 1
        if (Inode_GetLinkCount(self) >= MAX_LINK_COUNT) {
            return EMLINK;
        }
    }

    return EOK;
}

// Inserts a new directory entry of the form (pName, id) into the directory node
// 'self'.
// NOTE: this function does not verify that the new entry is unique. The caller
// has to ensure that it doesn't try to add a duplicate entry to the directory.
// NOTE: expects that you called KfsDirectory_CanAcceptEntry() before calling
// this function and that it returned EOK.
errno_t KfsDirectory_InsertEntry(KfsDirectoryRef _Nonnull _Locked self, ino_t inid, bool isChildDir, const PathComponent* _Nonnull pc)
{
    decl_try_err();
    KfsDirectoryEntry* entry;

    try(FSAllocateCleared(sizeof(KfsDirectoryEntry), (void**)&entry));
    entry->inid = inid;
    entry->nameLength = pc->count;
    memcpy(entry->name, pc->name, pc->count);

    deque_add_last(&self->entries, &entry->sibling);
    Inode_IncrementFileSize(self, sizeof(KfsDirectoryEntry));


    // Increment the link count of the directory if the child node is itself a
    // directory (accounting for its '..' entry)
    if (isChildDir) {
        Inode_Link(self);
    }


    // Mark the directory as modified
    Inode_SetModified(self, kInodeFlag_Updated | kInodeFlag_StatusChanged);

catch:
    return err;
}

errno_t KfsDirectory_RemoveEntry(KfsDirectoryRef _Nonnull _Locked self, InodeRef _Nonnull pNodeToRemove)
{
    KfsDirectoryEntry* entry = NULL;

    deque_for_each(&self->entries, KfsDirectoryEntry, it,
        if (it->inid == Inode_GetId(pNodeToRemove)) {
            entry = it;
            break;
        }
    )

    if (entry == NULL) {
        return ENOENT;
    }

    deque_remove(&self->entries, &entry->sibling);
    FSDeallocate(entry);
    Inode_DecrementFileSize(self, sizeof(KfsDirectoryEntry));


    // If this is a directory then unlink it from its parent since we remove a
    // '..' entry that points to the parent
    if (Inode_IsDirectory(pNodeToRemove)) {
        Inode_Unlink((InodeRef)self);
    }


    // Mark the directory as modified
    Inode_SetModified(self, kInodeFlag_Updated | kInodeFlag_StatusChanged);

    return EOK;
}

errno_t KfsDirectory_createHandler(KfsDirectoryRef _Nonnull _Locked self, fd_flags_t flags, HandlerRef _Nullable * _Nonnull pOutHandler)
{
    return InodeHandler_Create((InodeRef)self, O_RDONLY, pOutHandler);
}

// Directory file offsets are byte offsets. Every entry counts as
// sizeof(KfsDirectoryEntry) bytes, which matches how the directory file size
// is maintained by InsertEntry() and RemoveEntry().
errno_t KfsDirectory_read(KfsDirectoryRef _Nonnull _Locked self, off_t* _Nonnull pOffset, void* _Nonnull pBuffer, ssize_t nBytesToRead, ssize_t* _Nonnull nOutBytesRead)
{
    decl_try_err();
    dir_entry_t* pOutEntry = (dir_entry_t*)pBuffer;
    off_t offset = *pOffset;
    ssize_t nAllDirEntriesRead = 0;
    ssize_t nBytesRead = 0;

    if (nBytesToRead < 0) {
        throw(EINVAL);
    }
    if (nBytesToRead > 0 && offset < 0ll) {
        throw(EOVERFLOW);
    }
    if ((offset % (off_t)sizeof(KfsDirectoryEntry)) != 0) {
        throw(EINVAL);
    }

    KfsDirectoryEntry* curEntry = (KfsDirectoryEntry*)self->entries.first;
    off_t idx = offset / (off_t)sizeof(KfsDirectoryEntry);

    // Move to the first entry that we are supposed to read. There is nothing
    // to read if the offset is at or past the end of the directory
    while (curEntry && idx > 0) {
        curEntry = (KfsDirectoryEntry*)curEntry->sibling.next;
        idx--;
    }

    // Read as many entries as we can fit into 'nBytesToRead'
    while (curEntry && nBytesToRead >= sizeof(dir_entry_t)) {
        pOutEntry->inid = curEntry->inid;
        memcpy(pOutEntry->name, curEntry->name, curEntry->nameLength);
        pOutEntry->name[curEntry->nameLength] = '\0';

        nBytesRead += sizeof(dir_entry_t);
        nBytesToRead -= sizeof(dir_entry_t);

        nAllDirEntriesRead++;
        pOutEntry++;

        curEntry = (KfsDirectoryEntry*)curEntry->sibling.next;
    }

    *pOffset += (off_t)nAllDirEntriesRead * (off_t)sizeof(KfsDirectoryEntry);

catch:
    *nOutBytesRead = nBytesRead;
    return err;
}

class_func_defs(KfsDirectory, KfsNode,
override_func_def(deinit, KfsDirectory, Inode)
override_func_def(createHandler, KfsDirectory, Inode)
override_func_def(read, KfsDirectory, Inode)
);
