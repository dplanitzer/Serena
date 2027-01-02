// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#ifndef Inode_h
#define Inode_h

#include <ext/queue.h>
#include <kern/errno.h>
#include <kobj/Any.h>
#include <kpi/attr.h>
#include <kpi/dir.h>
#include <kpi/file.h>
#include <kpi/types.h>
#include <sched/mtx.h>

// Inode flags
enum {
    kInodeFlag_Accessed = 0x04,         // [Inode mtx] access date needs update
    kInodeFlag_Updated = 0x02,          // [Inode mtx] mod date needs update
    kInodeFlag_StatusChanged = 0x08,    // [Inode mtx] status changed date needs update
};


// Inode state
enum {
    kInodeState_Reading = 0,
    kInodeState_Cached,
    kInodeState_Writeback,
    kInodeState_Deleting
};


// An Inode represents the meta information of a file or directory. This is an
// abstract class that must be subclassed and fully implemented by a file system.
// See the description of the Filesystem class to learn about how locking for
// Inodes works.
open_class(Inode, Any,
    deque_node_t                    sibling;        // Protected by Filesystem.inLock
    int                             useCount;       // Number of clients currently using this inode. Incremented on acquisition and decremented on relinquishing (protected by Filesystem.inLock)
    int                             state;

    mtx_t                           mtx;
    nanotime_t                      accessTime;
    nanotime_t                      modificationTime;
    nanotime_t                      statusChangeTime;
    off_t                           size;       // File size
    FilesystemRef _Weak _Nonnull    filesystem; // The owning filesystem instance
    ino_t                           inid;       // Filesystem specific ID of the inode
    ino_t                           pnid;       // Filesystem specific ID of the parent inode (directory in which inid is stored)
    nlink_t                         linkCount;  // Number of directory entries referencing this inode. Incremented on create/link and decremented on unlink
    fs_ftype_t                      fileType;
    fs_perms_t                      permissions;
    uid_t                           uid;
    gid_t                           gid;
    uint32_t                        flags;
);
any_subclass_funcs(Inode,
    // Invoked when the last strong reference of the inode has been released.
    // Overrides should release all resources held by the inode.
    // Note that you do not need to call the super implementation from your
    // override. The object runtime takes care of that automatically. 
    void (*deinit)(void* _Nonnull self);


    //
    // Get/Set Inode Attributes
    //

    // Returns the attributes of the given node. The node may be of any
    // type.
    // Override: Optional
    // Default: Returns the node's file info
    void (*getAttributes)(void* _Nonnull _Locked self, fs_attr_t* _Nonnull attr);

    // Sets the access permissions of the inode.
    // Override: Optional
    // Default: Updates the inode's permissions
    void (*setPermissions)(void* _Nonnull _Locked self, fs_perms_t fsperms);

    // Sets the user and group id of the inode.
    // Override: Optional
    // Default: Updates the inode's owner info
    void (*setOwner)(void* _Nonnull _Locked self, uid_t uid, gid_t gid);

    // Sets the access and modification timestamps of the inode.
    // Override: Optional
    // Default: Updates the inode's timestamp info
    void (*setTimes)(void* _Nonnull _Locked self, const nanotime_t times[_Nullable 2]);


    //
    // File Specific Operations
    //

    // Reads up to 'nBytesToRead' bytes starting at the file offset 'pOffset'
    // from the file 'self'.
    errno_t (*read)(void* _Nonnull _Locked self, off_t* _Nonnull pOffset, void* _Nonnull pBuffer, ssize_t nBytesToRead, ssize_t* _Nonnull nOutBytesRead);

    // Writes up to 'nBytesToWrite' bytes starting at file offset 'pOffset'
    // to the file 'self'.
    errno_t (*write)(void* _Nonnull _Locked self, off_t* _Nonnull pOffset, const void* _Nonnull pBuffer, ssize_t nBytesToWrite, ssize_t* _Nonnull nOutBytesWritten);

    // Change the size of the file 'self' to 'length'. 'length' is guaranteed
    // to be >= 0. No longer needed blocks are deallocated if the new length is
    // less than the old length and zero-fille blocks are allocated and assigned
    // to the file if the new length is longer than the old length. Note that a
    // filesystem implementation is free to defer the actual allocation of the
    // new blocks until an attempt is made to read or write them.
    errno_t (*truncate)(void* _Nonnull _Locked self, off_t length);

    // Allocates the blocks that are needed to store the first 'size' bytes of the
    // file 'self' without changing the size of the file. The blocks are cleared
    // and a later write uses them. 'flags' is a combination of FD_ALLOC_XXX
    // flags. Nothing is allocated if this function fails.
    // Override: Optional
    // Default: Returns EINVAL
    errno_t (*preallocate)(void* _Nonnull _Locked self, off_t size, int flags);


    //
    // Handlers
    //

    // Creates and returns a handler that is suitable for reading/writing data.
    // Called with the inode unlocked. An override may only use constant inode
    // state or it has to lock the inode itself.
    errno_t (*createHandler)(void* _Nonnull self, fd_flags_t flags, HandlerRef _Nullable * _Nonnull pOutHandler);


    //
    // Handlers
    //

    // Returns a weak reference to the resource, if this inode represents a
    // resource. E.g. a driver or a pipe. Returns NULL if the inode does not
    // represent a resource. E.g. it is a file or directory.
    // Note that the inode must be locked before calling this method and that
    // if you want to keep the resource alive, that you must retain it before
    // unlocking the inode.
    ObjectRef _Nullable (*getResource)(void* _Nonnull _Locked self);
);


//
// The following functions may be called without holding the inode lock.
//

// Reacquiring and relinquishing an existing inode

#define Inode_Reacquire(__self) \
    Filesystem_ReacquireNode(((InodeRef)__self)->filesystem, __self)

extern errno_t Inode_Relinquish(InodeRef _Nullable self);
extern errno_t Inode_UnlockRelinquish(InodeRef _Nullable _Locked self);

// Returns a weak reference to the resource that is associated with the inode.
// NULL is returned if the inode has no associated resource. The returned
// reference is guaranteed to remain valid as long as the call holds a strong
// reference to the inode. Furthermore, the resource reference is guaranteed to
// stay constant as long as the inode stays alive. Thus it is not necessary to
// hold the inode lock when calling this function. 
#define Inode_GetResource(__self) \
invoke_0(getResource, Inode, __self)


//
// Locking/unlocking an inode
//

#define Inode_Lock(__self) \
    mtx_lock(&((InodeRef)__self)->mtx)

#define Inode_Unlock(__self) \
    mtx_unlock(&((InodeRef)__self)->mtx)


//
// The caller must hold the inode mtx while calling any of the functions below.
//

// Inode timestamps

#define Inode_GetAccessTime(__self) \
    (&((InodeRef)__self)->accessTime)

#define Inode_SetAccessTime(__self, __time) \
    ((InodeRef)__self)->accessTime = *(__time)

#define Inode_GetModificationTime(__self) \
    (&((InodeRef)__self)->modificationTime)

#define Inode_SetModificationTime(__self, __time) \
    ((InodeRef)__self)->modificationTime = *(__time)

#define Inode_GetStatusChangeTime(__self) \
    (&((InodeRef)__self)->statusChangeTime)

#define Inode_SetStatusChangeTime(__self, __time) \
    ((InodeRef)__self)->statusChangeTime = *(__time)


// Inode modified and timestamp changed flags

#define Inode_IsModified(__self) \
    ((((InodeRef)__self)->flags & (kInodeFlag_Accessed | kInodeFlag_Updated | kInodeFlag_StatusChanged)) != 0)

#define Inode_SetModified(__self, __mflags) \
    (((InodeRef)__self)->flags |= ((__mflags) & (kInodeFlag_Accessed | kInodeFlag_Updated | kInodeFlag_StatusChanged)))

#define Inode_IsAccessed(__self) \
    ((((InodeRef)__self)->flags & kInodeFlag_Accessed) != 0)

#define Inode_IsUpdated(__self) \
    ((((InodeRef)__self)->flags & kInodeFlag_Updated) != 0)

#define Inode_IsStatusChanged(__self) \
    ((((InodeRef)__self)->flags & kInodeFlag_StatusChanged) != 0)


// Inode link counts

#define Inode_GetLinkCount(__self) \
    ((InodeRef)__self)->linkCount

#define Inode_Link(__self) \
    ((InodeRef)__self)->linkCount++

void Inode_Unlink(InodeRef _Nonnull self);


// Returns the node type. See FS_FTYPE_XXX.
#define Inode_GetFileType(__self) \
    ((InodeRef)__self)->fileType

// Returns true if the inode is a directory
#define Inode_IsDirectory(__self) \
    (((InodeRef)__self)->fileType == FS_FTYPE_DIR)

// Returns true if the inode is a regular file
#define Inode_IsRegularFile(__self) \
    (((InodeRef)__self)->fileType == FS_FTYPE_REG)

// Returns true if the inode is a device
#define Inode_IsDevice(__self) \
    (((InodeRef)__self)->fileType == FS_FTYPE_DEV)

// Returns the node access permissions.
#define Inode_GetPermissions(__self) \
    ((InodeRef)__self)->permissions

// Returns the User ID of the node.
#define Inode_GetUserId(__self) \
    ((InodeRef)__self)->uid

// Returns the group ID of the node.
#define Inode_GetGroupId(__self) \
    ((InodeRef)__self)->gid



// Inode file size

#define Inode_GetFileSize(__self) \
    ((InodeRef)__self)->size

#define Inode_SetFileSize(__self, __size) \
    ((InodeRef)__self)->size = (__size)

#define Inode_IncrementFileSize(__self, __delta) \
    ((InodeRef)__self)->size += (__delta)

#define Inode_DecrementFileSize(__self, __delta) \
    ((InodeRef)__self)->size -= (__delta)



// Returns the inode id of the parent inode. This function may return 0 because
// tracking the parent node for the given inode type is not supported by the
// filesystem.
#define Inode_GetParentId(__self) \
((InodeRef)__self)->pnid

// Sets the inode id of the parent inode. This should only be called by the
// Filesystem.move() function
#define Inode_SetParentId(__self, __id) \
((InodeRef)__self)->pnid = (__id)


// Returns the filesystem specific ID of the node.
#define Inode_GetId(__self) \
    ((InodeRef)__self)->inid

// Returns the ID of the filesystem to which this node belongs.
#define Inode_GetFilesystemId(__self) \
    Filesystem_GetId(((InodeRef)__self)->filesystem)

// Returns the filesystem that owns the inode. The returned reference is unowned
// and guaranteed to be valid as long as the inode reference remains valid.
#define Inode_GetFilesystem(__self) \
    ((InodeRef)__self)->filesystem

#define Inode_GetFilesystemAs(__self, __class) \
    ((__class##Ref)((InodeRef)__self)->filesystem)


// Returns true if the receiver and 'pOther' are the same node; false otherwise
extern bool Inode_Equals(InodeRef _Nonnull self, InodeRef _Nonnull pOther);


#define Inode_CreateHandler(__self, __mode, __pOutHandler) \
invoke_n(createHandler, Inode, __self, __mode, __pOutHandler)


#define Inode_GetAttributes(__self, __attr) \
invoke_n(getAttributes, Inode, __self, __attr)

#define Inode_SetPermissions(__self, __fsperms) \
invoke_n(setPermissions, Inode, __self, __fsperms)

#define Inode_SetOwner(__self, __uid, __gid) \
invoke_n(setOwner, Inode, __self, __uid, __gid)

#define Inode_SetTimes(__self, __times) \
invoke_n(setTimes, Inode, __self, __times)


#define Inode_Read(__self, __pOffset, __pBuffer, __nBytesToRead, __nOutBytesRead) \
invoke_n(read, Inode, __self, __pOffset, __pBuffer, __nBytesToRead, __nOutBytesRead)

#define Inode_Write(__self, __pOffset, __pBuffer, __nBytesToWrite, __nOutBytesWritten) \
invoke_n(write, Inode, __self, __pOffset, __pBuffer, __nBytesToWrite, __nOutBytesWritten)

#define Inode_Truncate(__self, __length) \
invoke_n(truncate, Inode, __self, __length)

#define Inode_Preallocate(__self, __size, __flags) \
invoke_n(preallocate, Inode, __self, __size, __flags)


//
// Only filesystem implementations should call the following functions.
//

// Creates an instance of the inode subclass 'pClass'. 'id' is the unique id of
// the inode. This id must be unique with respect to the owning filesystem 'fs'.
// 'pnid' is the id of the parent inode. This is the directory inside of which
// 'id' exists. Note that the parent id is optional: if it is 0 then this means
// that the filesystem does not support tracking the parent for inodes of type
// 'type'. If it is > 0 then the provided id is the id of the directory in which
// the inode of type 'type' and 'id' resides. Note that the parent id of the root
// node of the filesystem should be equal to the root node id.
extern errno_t Inode_Create(Class* _Nonnull pClass,
    FilesystemRef _Nonnull pFS,
    ino_t id,
    fs_ftype_t fileType,
    fs_perms_t fsperms,
    uid_t uid,
    gid_t gid,
    int linkCount,
    off_t size,
    const nanotime_t* _Nonnull accessTime,
    const nanotime_t* _Nonnull modTime,
    const nanotime_t* _Nonnull statusChangeTime,
    ino_t pnid,
    InodeRef _Nullable * _Nonnull pOutNode);
extern void Inode_Destroy(InodeRef _Nullable self);

// Unconditionally writes the inode's metadata to disk. Does not write the file
// content.
extern errno_t Inode_Writeback(InodeRef _Nonnull _Locked self);

#endif /* Inode_h */
