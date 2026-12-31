// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef IODriver_h
#define IODriver_h

#include <stdarg.h>
#include <ext/queue.h>
#include <kobj/Object.h>
#include <kern/devfs.h>
#include <kpi/fd.h>
#include <kpi/file.h>
#include <kpi/ioctl.h>
#include <kpi/uid.h>
#include <sched/mtx.h>


typedef errno_t (*IOHandlerFunc)(InodeRef _Nonnull ip, fd_flags_t flags, HandlerRef _Nullable * _Nullable pOutHandler);

// The max length of a devfs name entry (includes the trailing '\0' character).
// The system will automatically make the name unique if necessary. It does this
// by inserting a decimal number into the provided string. Place a '$' character
// inside the string to specify where the number should be inserted. The number
// is appended to the string if no '$' is inside the string. The '$' is removed
// from the string and the provided string is used as provided if it is already
// unique.
#define kIODFSMaxName   48


typedef struct IODFSInfo {
    char                    name[kIODFSMaxName];
    IOHandlerFunc _Nonnull  func;
    uid_t                   uid;
    gid_t                   gid;
    fs_perms_t              perms;
} IODFSInfo;


// A driver object manages a device. A device is a piece of hardware while a
// driver is the software that manages the hardware.
//
// A driver may manage some piece of hardware directly or it may employ the help
// of another driver to do this. This other driver is called a provider and the
// driver that is using the provider is called a client driver.
//
// The IODriver base class implements a lifecycle mechanism. The lifecycle of a
// driver looks like this:
//
// - Driver_Create()            driver is created
// - Driver_Launch()            driver is started
//     - Driver_Start()         driver start() override is invoked
//     - Driver_OnLaunched()    driver onLaunched() override is invoked
// - Driver_Open()              user app, kernel or another driver is opening the driver for use
//     - Commands               driver user is issuing I/O commands to the driver
// - Driver_Close()             driver user is no longer interested in using the driver
// - Driver_Terminate()         driver is told to shut down and stop accessing its provider/hardware
//     - Driver_OnTerminating() driver onTerminating() override is invoked
//     - Driver_Stop()          driver stop() override is invoked
// - Driver_AwaitTermination()  driver user is potentially waiting for driver termination to complete
//
//
// Permissible lifecycle state changes
//
// Created -> Launched (Started) -> Opened
//
// A driver starts out in created state. It may not access hardware at this
// point nor is opening and invoking any of its operations that require that the
// driver is open, allowed. E.g. the usual read/write functions may not be invoked
// at this point since they require that the driver is open.
//
// Next a driver must be launched before it can be used. The IODriver_Launch()
// function first attaches the driver to its provider, then it invokes
// IODriver_Start() and then it finally registers the driver with the IORegistry
// and optionally with devfs. The IODriver_Start() function invokes the start()
// override. This is the first time where a driver may access and program its
// hardware. It is allowed to access and program its hardware until it returns
// from its stop() override. Finally the onLaunched() method is invoked to give
// a driver a chance to finalize its launch initialization.
//
// After IODriver_Launch() has returned a driver user is free to call
// IODriver_Open() on the driver. Calling IODriver_Open() is required before any
// of the driver operations that require that the driver is open can be invoked.
// For example operations like read/write require that a driver is open.
//
// Driver operations like read and write that require that the driver is open
// when they are called must return ENODEV if the driver is not open.
//
// A driver that was never launched or whose launch failed may simply be
// released. It returns to its initial state if its launch fails and it may be
// launched again. A driver that was launched successfully must be terminated
// before its last reference is released.
//
// Once the driver user no longer needs the services of a driver, it should call
// IODriver_Close().
//
// A driver may be opened for exclusive or shared access. Each IODriver subclass
// defines whether it implements an exclusive or shared model by overriding the
// isExclusive() method and returning true (exclusive) or false (shared). The
// IODriver class itself defines an exclusive model by default.
//
// Exclusive in this context means that a driver can be opened at most once and
// at most one client can use the driver. Shared means that the driver can be
// opened more than once and thus multiple clients can share the same driver
// instance and use it at the same time.
//
//
// Opened -> Closed -> Terminate -> Terminated -> Released
//
// [XXX currently not defined whether calling IODriver_Terminate() on an open
//  driver is legal or not, and if it's legal what exactly should happen XXX]
// 
// You terminate a driver by calling IODriver_Terminate(). Note that a driver
// may either implement a synchronous or asynchronous termination model. A driver
// that implements a synchronous termination model will block the call of the
// IODriver_Terminate() function until termination has finished. A driver which
// implements an asynchronous termination model will immediately return from
// IODriver_Terminate() and the caller has to call IODriver_AwaitTermination()
// to await the termination of the driver if it needs to know when driver
// termination is done. If a driver client doesn't care when teh driver has
// finished its termination and all it wants to do is terminate the driver and
// release its strong reference to teh driver, then this pattern is the pattern
// to use:
//
// IODriver_Terminate(d);
// Object_Release(d)
//
// Where 'd' is the strong reference to the driver, owned by the driver user. This
// will either synchronously terminate the driver and then immediately release
// the strong driver reference (synchronous termination model) or it will start
// the termination of the driver and immediately release the driver user's strong
// reference to the driver. Once the driver is done with the termination and calls
// IODriver_TerminationCompleted() the driver will release its own strong reference
// to itself and finally trigger the deallocation of the driver resources.
//
// This is the pattern that a driver user should use if it needs to known when
// driver termination is done:
//
// IODriver_Terminate(d);
// IODriver_AwaitTermination(d);
// ...
// Object_Release(d);
//
// IODriver_Terminate() first invokes the onTerminating() override to give the
// driver a chance to prepare for termination. Then it propagates the termination
// request to all drivers that are using the terminating driver so that they get
// a chance to properly detach from the terminating driver before it is terminated.
// This e.g. is important if the driver that is told to terminate controls a bus:
// that way bus clients can do cleanup work while still being able to used the
// bus driver. A SCSI disk driver can tell its SCSI bus driver that it should
// execute a SCSI command to park the head of teh disk before the bus driver is
// finally terminated.
// Next IODriver_Terminate() unpublishes the driver by removing its dfs entry
// and by deregistering it from the IORegistry.
// Finally IODriver_Terminate() calls IODriver_Stop() which a driver can override
// to do final cleanup and hardware programming before it is no longer allowed
// to access its hardware. The IODriver_Stop() override returns true if the
// driver implements a synchronous termination model and false if it implements
// an asynchronous termination model.
//
// If a driver implements an asynchronous termination model then the driver is
// free to spawn (or use an already existing) vcpu in its stop() override to
// execute the actual termination steps. Once it has completed all its termination
// steps it has to call IODriver_TerminationCompleted() to signal to the driver
// framework that termination is done. This will then cause a pending
// IODriver_AwaitTermination() to return to its caller.
//
//
// A Driver's Provider
//
// A driver may itself depend on another driver to get its job done. This other
// driver is called its provider. Drivers which depend on a provider are typically
// clients of a bus. The provider driver is the driver that controls the bus
// hardware and the client driver controls a device that hangs off this bus. E.g.
// a SCSI disk driver requires a provider that manages a SCSI bus and knows how
// to create and send a SCSI command packet and how to receive the device
// response.
//
// A driver receives its provider when IODriver_Launch() is called. The driver
// stays attached to the provider until after the driver's stop() override has
// returned. Note also that once IODriver_Terminate() (synchronous termination
// model) or IODriver_AwaitTermination() (asynchronous termination model) has
// returned that the IODriver class guarantees that the driver is no longer
// attached to its provider. Thus it is then safe to reuse the same provider for
// another driver instance.
//
// All drivers which attach to a provider driver are known as the clients of
// this provider. There is a 1:N relationship here: A driver can attach to at
// most one provider while one provider can accept multiple client drivers. Thus
// related drivers form a tree and the set of all instantiated drivers in a
// system forms a forest of driver trees.
//
//
// Driver I/O Categories
//
// A driver belongs to I/O categories. It declares these categories internally
// and makes them available through the IODriver_GetCategories() call. Though it is usually
// easier to verify that a driver instance belongs to a particular I/O category by
// calling IODriver_HasCategory() with the iocat_t that you want to check.
// The IODriver_HasSomeCategories() function can be used to verify that a driver
// instance belongs to at least one of the provided I/O categories.
// 
// I/O categories are used to specify what kind of a driver a driver is. E.g.
// whether it is a disk driver and what specific kind of disk driver. 
//
//
// The I/O Platform Expert
//
// The I/O platform expert is the first driver that is instantiated at boot time.
// It is a platform-specific subclass of IOPlatformExpert. Its job is to detect
// and set up the most fundamental hardware components in the system (e.g.
// some motherboard hardware) and to create drivers for key system components
// like SCSI, IDE busses and the I/O HID system.
//
open_class(IODriver, Object,
    deque_node_t                ioreg_qe;   // dequeue is owned and managed by IORegistry
    IODriverRef _Nullable       provider;   // strong ref to the provider driver; immutable between start() and stop()
    did_t                       id;         // globally unique driver id (> 0)

    mtx_t                       mtx;        // lifecycle management lock
    const iocat_t* _Nonnull     cats;       // categories the driver conforms to.
    devfs_hnd_t                 devfs_hnd;

    int                         open_cnt;
    uint16_t                    flags;
    int16_t                     state;
);
open_class_funcs(IODriver, Object,
    
    // Invoked after the driver has been added as a child to the driver 'parent'.
    // Override: Optional; must call super
    // Default: Various management tasks
    errno_t (*attachProvider)(void* _Nonnull self, IODriverRef _Nonnull provider);

    // Invoked after the driver has been stopped, waited for stopped and right
    // before it is detached from 'parent'.
    // Override: Optional; must call super
    // Default: Various management tasks
    void (*detachProvider)(void* _Nonnull self, IODriverRef _Nonnull provider);


    // Invoked when a driver is made active. Subclasses should override this
    // method, reset the hardware and/or establish the basic hardware
    // configuration and allocate resources that will be needed whether a client
    // is actually using the driver or not.
    // Override: Recommended
    // Default: Returns EOK and does nothing
    errno_t (*start)(void* _Nonnull self);

    // Invoked when a driver is terminated. Subclassers should stop accepting
    // new I/O commands and either let the currently active command finish or
    // cancel it. This function should return true if it has stopped the driver
    // and the driver is no longer accessing its provider or hardware. It should
    // return false if the stopping process must be done asynchronously. It should
    // call IODriver_TerminationCompleted() once the stop process has finished.
    // Override: Optional
    // Default: Does nothing and returns true
    bool (*stop)(void* _Nonnull self);


    // Attaches the driver 'self' to the provider 'provider' and then starts it and
    // registers it with the I/O registry. The driver is active once this method
    // returns and ready to receive calls to Driver_Open().
    errno_t (*launch)(void* _Nonnull self, IODriverRef _Nullable provider);

    // Invoked at the end of IODriver_Launch(). Subclassers may override this
    // to kick off more initialization work/commands after the driver has been
    // started and registered. E.g. a bus driver could scan the bus for devices,
    // create drivers and launch them as needed. The driver is no longer locked
    // when this method is called.
    // Override: Optional
    // Default: Does nothing
    void (*onLaunched)(void* _Nonnull self);


    // Terminates all clients of the driver 'self' and then 'self' itself. Note that
    // the termination may run asynchronously. Thus this function may return before
    // the termination has completed. Use the IODriver_AwaitTermination() function
    // to await the completion of the termination if this matters to you.
    void (*terminate)(void* _Nonnull self);

    // Invoked at the beginning of IODriver_Terminate(). Subclassers may
    // override this to e.g. cancel queued commands.
    // Override: Optional
    // Default: Does nothing
    void (*onTerminating)(void* _Nonnull self);


    // Invoked to get a description of the devfs entry that should be created
    // for the driver. Return ENOTSUP if no devfs entry should be created for
    // the driver. A devfs entry is created after the driver has been registered
    // with the I/O registry. The returned driver name may contain a '$' character.
    // The '$' character is used as an indication where the system should insert
    // a number to make the entry unique if needed. If the name has no '$'
    // character then the number to unique the entry is appended to the end of
    // the name.
    // Override: Optional
    // Default: Returns ENOTSUP and no devfs entry is created
    errno_t (*getDFSInfo)(void* _Nonnull self, IODFSInfo* _Nonnull info);


    // Returns true if the driver can be opened at most once and false if it
    // allows more than a single open call.
    // Override: Optional and recommended
    // Default: returns true
    bool (*isExclusive)(void* _Nonnull self);

    // Opens the driver for use. You need to call this function first before
    // calling any of the driver commands. Locks the driver for lifecycle
    // management and then calls doOpen().
    // Override: Optional
    // Default: invokes doOpen()
    errno_t (*open)(void* _Nonnull self, fd_flags_t flags);

    // Closes the driver. Locks the driver for lifecycle management and then
    // invokes doClose().
    // Override: Optional
    // Default: Invokes doClose
    void (*close)(void* _Nonnull self);

    // Returns true if the driver is currently open and false otherwise.
    // Override: Optional
    // Default: Invokes doIsOpen()
    bool (*isOpen)(void* _Nonnull self);


    // Invoked by the open() function for every open, including the first one. This
    // function implements the actual open/close policy of the driver. Only override
    // it if the driver has to do something for every single open. Override
    // onFirstOpen() instead to do something when the driver goes into use, e.g. to
    // turn on the hardware or to open the provider. An override that fails after super
    // has succeeded must balance this by invoking the doClose() method of super.
    // Override: Optional; must call super
    // Default: implements exclusive or non-exclusive access based on the result
    //          of invoking isExclusive(). Invokes onFirstOpen() if this is the first
    //          open
    errno_t (*doOpen)(void* _Nonnull _Locked self, fd_flags_t flags);

    // Invoked by the close() function for every close, including the last one. Every
    // call balances a previous successful open(). Only override this function if the
    // driver has to do something for every single close, e.g. to free the resources
    // of the client. Override onLastClose() instead to do something when the driver is
    // no longer in use.
    // Override: Optional; must call super
    // Default: balances doOpen(). Invokes onLastClose() if this is the last close
    void (*doClose)(void* _Nonnull _Locked self);

    // Invoked when the driver goes from closed to open. It isn't invoked for any
    // additional open of a shared driver. The driver already counts as open at this
    // point. The open fails and the driver goes back to closed if this function
    // returns an error. onLastClose() isn't invoked in this case and thus this
    // function has to clean up after itself.
    // Override: Optional
    // Default: Does nothing and returns EOK
    errno_t (*onFirstOpen)(void* _Nonnull _Locked self, fd_flags_t flags);

    // Invoked when the driver goes from open to closed. It isn't invoked as long as
    // some other client of a shared driver still has it open. The driver already counts
    // as closed at this point. Balances a successful onFirstOpen().
    // Override: Optional
    // Default: Does nothing
    void (*onLastClose)(void* _Nonnull _Locked self);

    // Returns true if the driver is currently open and false otherwise.
    // Override: Optional
    // Default: returns true if open; false otherwise
    bool (*doIsOpen)(void* _Nonnull _Locked self);
);


// Launch a driver.
#define IODriver_Launch(__self, __provider) \
invoke_n(launch, IODriver, __self, __provider)

// Terminate a driver.
#define IODriver_Terminate(__self) \
invoke_0(terminate, IODriver, __self)


// Awaits the termination of the driver by blocking the caller until the driver
// has reached terminated state. The caller must hold its own reference to the
// driver. The driver has stopped using its provider and it is detached from its
// provider by the time this function returns. So the caller may attach a new
// driver to the same provider right away.
extern void IODriver_AwaitTermination(IODriverRef _Nonnull self);


// Opens the driver for use.
#define IODriver_Open(__self, __flags) \
invoke_n(open, IODriver, __self, __flags)

// Closes a driver.
#define IODriver_Close(__self) \
invoke_0(close, IODriver, __self)

// Returns true if the driver is currently in an opened state.
#define IODriver_IsOpen(__self) \
invoke_0(isOpen, IODriver, __self)


// Returns a reference to a read-only array of all the I/O categories the
// driver supports. This array is terminated by a IOCAT_END declaration.
#define IODriver_GetCategories(__self) \
((const iocat_t*)(((IODriverRef)(__self))->cats))

// Returns true if the driver supports the given I/O category and false otherwise.
extern bool IODriver_HasCategory(IODriverRef _Nonnull self, iocat_t cat);

// Returns true if the driver supports any of the given I/O categories and false
// otherwise.
extern bool IODriver_HasSomeCategories(IODriverRef _Nonnull self, const iocat_t* _Nonnull cats);


// Returns the globally unique driver id. The id is assigned when the driver is
// published.
#define IODriver_GetId(__self) \
((IODriverRef)__self)->id


//
// Subclassers
//

// Creates a new driver instance.
// \param pClass the concrete driver class
// \param cats the categories the driver conforms to. Note that the driver stores the provided reference. It does not copy the categories array. The array must be terminated with a IOCAT_END entry
extern errno_t IODriver_Create(Class* _Nonnull pClass, const iocat_t* _Nonnull cats, IODriverRef _Nullable * _Nonnull pOutSelf);

// Notifies the framework that the driver 'self' has completed termination. This
// call will wake up a blocked IODriver_AwaitTermination() call. Must be called
// without holding the driver lock. Calls after the first one do nothing.
extern void IODriver_TerminationCompleted(IODriverRef _Nonnull self);


// Returns the provider of the driver 'self'. A provider is another driver that
// provides services to 'self'. E.g. if 'self' is a SCSI disk driver, then the
// provider would be an IOSCSIDevice which provides functionality to issue SCSI
// commands to the bus. 
#define IODriver_GetProvider(__self) \
((void*)((IODriverRef)__self)->provider)

#define IODriver_AttachProvider(__self, __provider) \
invoke_n(attachProvider, IODriver, __self, __provider)

#define IODriver_DetachProvider(__self, __provider) \
invoke_n(detachProvider, IODriver, __self, __provider)


// Starts a driver. This function is called by the IODriver_Launch() function.
#define IODriver_Start(__self) \
invoke_0(start, IODriver, __self)

#define IODriver_Stop(__self) \
invoke_0(stop, IODriver, __self)


#define IODriver_OnLaunched(__self) \
invoke_0(onLaunched, IODriver, __self)

#define IODriver_OnTerminating(__self) \
invoke_0(onTerminating, IODriver, __self)


#define IODriver_GetDFSInfo(__self, __info) \
invoke_n(getDFSInfo, IODriver, __self, __info)

#define IODriver_GetDFSHandle(__self) \
((IODriverRef)__self)->devfs_hnd


#define IODriver_IsExclusive(__self) \
invoke_0(isExclusive, IODriver, __self)

#define IODriver_DoOpen(__self, __flags) \
invoke_n(doOpen, IODriver, __self, __flags)

#define IODriver_DoClose(__self) \
invoke_0(doClose, IODriver, __self)

#define IODriver_OnFirstOpen(__self, __flags) \
invoke_n(onFirstOpen, IODriver, __self, __flags)

#define IODriver_OnLastClose(__self) \
invoke_0(onLastClose, IODriver, __self)

// Returns true if the driver is currently in an opened state.
#define IODriver_DoIsOpen(__self) \
invoke_0(doIsOpen, IODriver, __self)


#define IODriver_Super_AttachProvider(__selfClass, __provider) \
super_n(attachProvider, IODriver, __selfClass, self, __provider)

#define IODriver_Super_DetachProvider(__selfClass, __provider) \
super_n(detachProvider, IODriver, __selfClass, self, __provider)

#define IODriver_Super_DoOpen(__selfClass, __flags) \
super_n(doOpen, IODriver, __selfClass, self, __flags)

#define IODriver_Super_DoClose(__selfClass) \
super_0(doClose, IODriver, __selfClass, self)

#define IODriver_Super_DoIsOpen(__selfClass) \
super_0(doIsOpen, IODriver, __selfClass, self)

#endif /* IODriver_h */
