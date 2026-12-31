# Disk Drivers: Design and Implementation Plan

**Status:** 2026-12-30. Steps 1 to 4 are done. Step 5 is implemented but not tested yet.

Today `DiskDriver` does everything: it validates requests, keeps the disk geometry, queues requests with `kdispatch` and is the base class of the hardware drivers. This plan splits it into a front end that all clients talk to and a device that controls the hardware. It also removes the last real user of `kdispatch` in the kernel.

A broken disk driver stops the system from booting or damages the data on a disk. The existing engine therefore stays in place until the new front end is proven, and it is replaced in a step of its own.

## Design

### Classes

```
IODriver
  IODiskDriver                  concrete, front end for the disk cache and user space
  IODiskDevice                  abstract, interface of a disk device
    IOSynchronousDiskDevice     abstract, vcpu + serial queue + blocking methods
      AFDDevice
      RamDisk
      RomDisk
```

At runtime a device is the provider of its driver:

```
disk cache, IODiskHandler, boot code
  -> IODiskDriver               /dev/fd0
    -> AFDDevice                not published
      -> AFDBus
```

Neither the disk cache nor user space ever talks to an `IODiskDevice`.

| Class | Job |
|---|---|
| `IODiskDriver` | Validates requests, translates byte offsets to sector numbers, keeps the disk geometry, the disk id and the disk state, implements the synchronous calls on top of the asynchronous ones. Doesn't queue and never asks the hardware whether the disk has changed |
| `IODiskDevice` | Defines how a driver submits a request to a device, and what a device has to tell about itself. Creates its `IODiskDriver`. Whether a device queues or uses a vcpu is up to the subclass |
| `IOSynchronousDiskDevice` | Owns a vcpu and a FIFO. Calls blocking methods of its subclass, one at a time. Implements the disk change rules below |

### Requests

A request is a structure that is owned by the client. The disk cache embeds it in its `DiskOp`, a synchronous call has it on its stack. Submitting a request therefore never allocates memory, and writing back dirty blocks can't fail because memory is low.

| Part | Set by |
|---|---|
| Type: read, write, format disk, format track, sense disk | Client |
| I/O vectors, byte offset, fill byte, completion | Client |
| First sector, number of sectors | `IODiskDriver` |
| Error, number of bytes transferred | Device |
| Queue node | Device, while it owns the request |

`IODiskDriver` puts its own completion between the device and the client. Everything that it needs for this is part of the request.

Rules:

1. The request, the I/O vectors and the buffers must stay alive until the completion is called.
2. If the submission returns an error, the completion is never called. Otherwise it is called exactly once.
3. **The completion is never called on the stack of the submitter.** It runs on the vcpu of the device. It may run before the submission call has returned, because that vcpu may preempt the submitter.
4. A completion must be short. It is called without any lock and it may submit new requests.
5. The device must not touch a request anymore once it has called the completion. The client may already have reused or freed it.
6. There is no guaranteed order between requests that are in flight at the same time. A client that needs an order waits for the first request before it submits the second one.
7. The result means the same as today: the first `rlen` bytes were transferred successfully, even if there is an error.

### Validation

`IODiskDriver` checks in this order:

1. State: `EDISKCHANGE` if a disk change is pending, `ENOMEDIUM` if there is no disk.
2. `EROFS` for a write or format if the disk or drive is read-only.
3. `EINVAL` if the offset is negative or not a multiple of the sector size. A track to format must start at the first sector of a track.
4. `EINVAL` if the length of **any** I/O vector is negative or not a multiple of the sector size. Today this is a short transfer.
5. Range. An asynchronous request that goes past the end of the disk fails with `ENXIO`. A synchronous one behaves like today: a read at the end returns 0 bytes, a write at the end returns `ENXIO`, and a request that crosses the end is shortened.
6. `EINVAL` if the request is bigger than the maximum of the device. 0 means that there is no limit, which is the case for all current devices. Splitting requests is added together with the SCSI driver.

A device can rely on these checks. It only ever sees whole sectors that exist on the disk that `IODiskDriver` knows about.

### Disk Changes

The device is the only one that detects a disk change. `IODiskDriver` learns about it in one of two ways:

* **During a request:** the device completes the request with `EDISKCHANGE` or `ENOMEDIUM`. That's all it does. `IODiskDriver` updates its state in its own completion and **then** calls the completion of the client. The client therefore already sees the new state. `EROFS` works the same way and marks the disk as read-only.
* **At any other time:** the device calls `NoteDiskChanged()`, e.g. after a poll or an interrupt. It also says whether the drive is empty now or has a new disk in it, so that clients get the right error (`ENOMEDIUM` or `EDISKCHANGE`). It must do this on its vcpu. An interrupt handler can't call this function, it has to wake up the vcpu of the device, e.g. with `sem_post()`.

`IODiskDriver` doesn't care whether a device polls or uses an interrupt.

Rules for the device:

1. **A detected change is sticky.** The device fails all requests until the next sense. Detecting a change also clears the change line of a floppy drive, so the next request in the queue would not notice anything.
2. **A sense first fails all requests that were queued before it if a change is pending.** They were meant for the previous disk. The FIFO does this by itself. A device that reorders its queue has to do it explicitly.
3. The device checks for a change before every operation that could hide it. For a floppy drive this means before every first step of a seek, not just once per request, because a request can cover several tracks.
4. State changes and completions are reported from a single vcpu and in the order in which they happened. A failed request can then never mark the next disk as changed.

A sense reports the disk that it found with `NoteSensedDisk()` before it completes. This starts a new disk id. It doesn't do this if the disk is still the same. The device then only updates the write protection with `NoteDiskReadOnly()`.

Requests don't carry a disk id. A drive has a single client, so nobody can sense a new disk behind the back of a mounted filesystem. The disk cache keeps comparing the id of its session to the current disk id. This has to be looked at again once several clients can share a disk, e.g. partitions.

### Creation, Open and Names

* `IODiskDevice` creates and launches its `IODiskDriver` in `onLaunched()` with itself as the provider. This is synchronous. So all drivers exist by the time the boot code looks for them.
* The driver has a strong reference to the device (its provider). The device has a weak pointer to the driver, which is set and cleared when the driver attaches and detaches.
* Only the driver is published in `/dev` and only the driver has `IODISK_*` categories. The boot code casts every driver with such a category to `IODiskDriver`. The device has an empty list of categories.
* The device supplies the categories for the driver, the `/dev` name and permissions, the drive info, the boot priority and the maximum request size.
* The first open of the driver opens the device and then senses the disk. The last close closes the device. The device therefore knows whether somebody is using it.
* A device doesn't sense in its `start()`, because the driver doesn't exist yet at this point. It starts out with a pending disk change and the first open does the rest.

### Locks

`IODiskDriver` gets a lock of its own for the geometry and the disk state. It can't use the lock of `IODriver`, because this one is held during an open while the device calls `NoteSensedDisk()` on its vcpu.

* Order: disk cache interlock → state lock of the driver.
* The state lock is a leaf. The driver doesn't hold it while it calls the device or a completion.
* The device doesn't hold its queue lock while it calls a method of its subclass, the driver or a completion.
* The disk cache doesn't hold its interlock while it submits a request. It doesn't know what the code behind this call does and how long it takes.

## Rules for Every Step

* Every step leaves a system that boots from a floppy disk and passes the tests below. It ends with at least one commit.
* Code that moves isn't changed in the same commit, and changed code isn't moved.
* Tests that write only use copies of disk images.
* The debug kernel is 245,676 bytes and the ROM is 262,144 bytes (build from 2026-12-27). That leaves about 16 KB while the old and the new code exist side by side. The size is checked after every step.
* The current ROM and its `kernel_mappings.txt` are kept. The hang in `disk unmount` is still unexplained and this work replaces code on its path.

## Overview

| Step | Content | Visible result | Risk |
|---|---|---|---|
| 1 | Disk cache submits without its lock | None | Medium |
| 2 | Split into `IODiskDriver` and devices, still on `kdispatch` | None | **High** |
| 3 | Disk change rules | A fast disk swap is noticed | Medium |
| 4 | vcpu and FIFO instead of `kdispatch` | None | **High** |
| 5 | Poll only if necessary | Empty drives are quiet | Low |
| 6 | Cleanup, RAM disk image | `kdispatch` is gone, smaller ROM | Low |
| 7 | Later: asynchronous flush, elevator, idle vcpus | Faster writes | Medium |

## Step 1: Disk Cache

Works with the existing `DiskDriver`.

### Changes

* `DiskCache_DoIO.c`: `_DiskCache_StartReadOp()` and `_DiskCache_StartWriteOp()` drop the interlock while they call the disk driver and take it again afterwards. All blocks of the operation are already locked and marked as busy at this point.
* `_DiskCache_AbortDiskOp()` has to broadcast the condition. Until now nobody could see the operation before it was aborted. Now a second sync of the same block can join the write while the interlock is dropped. Today's callers all unlock the block after an error, which wakes it up too, but the abort shouldn't depend on this.
* `_DiskCache_AbortDiskOp()` marks the session as read-only if a write was rejected with `EROFS`, like `_on_disk_op_done()` does.
* After an asynchronous operation was submitted successfully, neither the blocks nor the operation may be touched anymore. Check all callers of `_DiskCache_DoIO()` for this.
* The comment that says that the interlock isn't dropped anymore after the disk operation was acquired is updated.

### Tests

* Write down the times before the change, to compare them with later steps: boot, copy `ctest` to `fd1` and unmount, format a disk.
* The standard tests below. In addition `disk unmount` while the background sync is writing.

## Step 2: Split

The biggest change, but almost all of the code only moves.

### Changes

* **New `IODiskRequest`**: the structure described above.
* **New `IODiskDevice`**: submit a request, boot priority, `/dev` info, categories, drive info, maximum request size. Creates the driver in `onLaunched()`.
* **`DiskDriver` becomes `IOSynchronousDiskDevice`**: `git mv` in a commit of its own, then the changes.
    * Keeps the dispatch queue, `_do_rw()` and the methods for sectors, tracks, formatting and sensing.
    * Has its own copy of the geometry that it needs for `_do_rw()` and its own "has disk" and "change pending" state. The check when a request is executed stays. This is what makes a change sticky.
    * Everything else moves to `IODiskDriver`: opening, disk id, drive and disk info, synchronous calls, seekable size.
* **New `IODiskDriver`**: validation, state, completion, synchronous calls. `GetDiskInfo()` and `GetDriveInfo()` return the stored information and don't wait for the device anymore.
* A synchronous call submits a request from its stack and waits on a semaphore. This wait can't be aborted, because the device still uses the request and the buffer.
* **The queue item of `kdispatch` must not be part of the request yet.** `kdispatch` still accesses an item after its function has returned, but the request belongs to the client again once the completion was called. The device therefore keeps allocating an `IODiskCommand` per request until step 4.
* `RamDisk`, `RomDisk`: new base class. The geometry is reported by a sense instead of `start()`.
* `AFDDevice`: new base class. `start()` no longer resets the drive. The first sense does it, because the drive is still marked as offline.
* Clients: `DiskCache`, `DiskContainer`, `IODiskHandler`, `boot_fs.c`, `FSOperation_Filesystem.c` and `AnyRefs.h` use `IODiskDriver`.
* `_DiskCache_GetDiskError()` asks the driver with a single call instead of looking at two flags one after the other.
* `vdm.c`: only what is needed to compile. A RAM disk with an image doesn't work today either. See step 6.

### Tests

* The standard tests.
* `disk geometry` for a DD disk, a HD disk and an empty drive.
* Raw access: `type` of `/dev/fd1`, up to the end of the disk. Copy a file to the raw disk. Read with an odd length: `EINVAL`.
* Mount a disk and open it for raw access: `EBUSY`.
* Boot from a ROM disk image, if one is at hand.

## Step 3: Disk Changes

### Changes

* `AFDDevice_PrepareIO()` checks the change line before the first step of a seek. Today the seek comes first and its first step clears the change line if there already is a new disk in the drive. A swap between two polls (800 ms) followed by a request that seeks isn't noticed, and a write goes to the wrong disk. This is hard to do by hand, but not with a floppy emulator.
* `AFDDevice_FinalizeIO()` no longer calls the driver for `EDISKCHANGE`, `ENOMEDIUM` and `EROFS`. It updates the state of the device and returns the error.
* `IODiskDriver` updates its state in its completion, before it calls the completion of the client. This is the same for reads, writes and formatting.
* `NoteDiskChanged()` is only used by the disk change poll. It replaces the `NoteSensedDisk(NULL)` call that the poll uses for an empty drive today.
* Write the rules above into the header files of the classes.

### Tests

* The standard tests, with emphasis on the disk swap.
* Remove a disk while it is read, while it is written, and while the drive is idle. Do the same with a swap for another disk.
* Write-protect a mounted disk. `save` and `disk unmount` must report the error.

## Step 4: vcpu

`kdispatch` is replaced in a single place, `IOSynchronousDiskDevice`. All three devices switch at the same time.

### Changes

* `start()` acquires an I/O vcpu with the same priority as the dispatch queue today (`VCPU_QOS_URGENT`, `VCPU_PRI_NORMAL`). This is above the disk syncer, which relies on it.
* A mutex and a condition variable protect the queue. The queue node is now part of the request. `IODiskCommand.[ch]` is no longer needed.
* The main loop:

```
lock
forever:
    unlock
    deadline = doTimedWork(now)
    lock

    if stopping:
        break
    if the queue is not empty:
        remove the first request
        unlock
        execute it
        call the completion         // the request is gone after this
        lock
    else:
        wait for the condition or the deadline
unlock

complete all requests that are still queued with ENODEV
willStop()
IODriver_TerminationCompleted()     // the device may be gone after this
```

* **`doTimedWork()`** is a new method that a subclass may override. It does everything that is due and returns the next deadline. It is called before every request, so a busy queue can't delay it by more than one request. The default does nothing and returns "never".
* `AFDDevice` replaces its timers with two deadlines, "next disk change check" and "motor off". `MotorOn()` just moves the motor off deadline. All of this happens on the vcpu of the device and needs no lock.
* `stop()` tells the vcpu to stop and returns `false`, which selects the asynchronous termination that `IODriver` already supports. A submission fails with `ENODEV` from then on.
* `willStop()` is a new method that a subclass may override. `AFDDevice` turns the motor off.
* The vcpu is acquired in `start()` and not when the object is created. A device that was never launched can then simply be released.

No IOTimer is used. A disk change check may wait for the DMA of another drive and it may step the head. Both take too long for the callback of a timer.

### Tests

* The standard tests, and the times from step 1. They should not get worse.
* The motor turns off 4 seconds after the last access, also if a request arrives shortly before that.
* Two drives at the same time: copy from `fd0` to `fd1`, and use `fd1` while `fd0` has no disk.
* Remove a disk while the drive is idle. A mounted disk is reported as lost within a second.
* Let the system run for a longer time with regular syncs, mounts and unmounts.

## Step 5: Polling

### Changes

* `AFDDevice` only checks for a disk change while the drive is open **and** has a disk in it. An empty drive doesn't have to be polled, because a new disk can't be used without a sense and the sense finds it. `dkCount` and `dkCountMax` are removed.
* Opening the drive needs no extra wakeup: it always senses the disk, and `doTimedWork()` calculates a new deadline after this request. Closing doesn't need one either, because the next check notices that the drive is closed and does nothing.
* `kpi/disk.h`: update the description of `IOCMD_DISK_SENSE`. A program that keeps an empty drive open has to use this command to find a new disk. Until then it gets `ENOMEDIUM`. Today it gets `EDISKCHANGE` once a disk is inserted.

### Tests

* Empty drives are quiet after booting. A drive is also quiet after a mounted disk was removed.
* `disk mount` finds a disk that was inserted after booting, and one that was swapped while the drive was closed.
* Boot without a disk. The boot code opens the drives every 3 seconds and must find a disk that is inserted later.

## Step 6: Cleanup

### Changes

* Remove `kern/src/kdispatch` and its line in `kern/CMakeLists.txt`.
* `fatal.c`: remove the name of the dispatch queue from the panic screen.
* `vcpu.h`: remove `dispatch_worker`. The offsets and the size check in `lowmem.i` have to be changed in the same commit.
* `vdm.c`: a RAM disk gets its image directly from `vdm_create_disk()`, before it is launched. Today the image is written through the driver interface before the launch, which fails.
* Remove `IODiskCommand.[ch]` if step 4 hasn't done it.
* `CLAUDE.md`: remove `kdispatch`. Update `EventModelPlan.md`, which lists its removal as an idea.

### Tests

* The standard tests.
* Trigger a panic and check the panic screen.
* Boot from a writable ROM disk image (RAM disk) and from a read-only one.

## Step 7: Later

Not part of this work, but the design allows for it:

* **Asynchronous flush.** A session of the disk cache has a single `DiskOp` and a sync waits for every write. The queue of a drive therefore never holds more than one read or write. The cache needs several operations per session and a sync that starts them all and then waits.
* **Elevator.** Only useful after the asynchronous flush, because there is nothing to sort before that. Goes into `IOSynchronousDiskDevice` or a subclass. It has to follow rule 2 for disk changes, and it must only move in one direction at a time so that no request starves.
* **Idle vcpus.** A device gives up its vcpu after 15 to 30 seconds without work and acquires a new one for the next request. Step 5 is the requirement for this: a drive that isn't open has no deadlines. A mounted disk still needs its polls and keeps its vcpu.
* **Splitting requests** that are bigger than the maximum of a device. The parts have to run one after the other, because `rlen` only describes the beginning of a transfer. Comes with the SCSI driver.
* **`IODiskMedia`, partitions and partition schemes.** Several clients then share a disk. The exclusive open and the decision against disk ids in requests have to be revisited.
* **`disk geometry` for a mounted disk.** `disk geometry /dev/fd1` fails with `EBUSY` while the disk is mounted, because it has to open the driver and this open is exclusive. It works with a path on the mounted disk, because it then asks the filesystem. Reading the disk info shouldn't need an exclusive open.
* **Better error if a disk is removed while a program is loaded from it.** The shell reports an I/O error instead of a missing or changed disk. A likely cause: a read of a file that fails after some of the data was read returns the short count and no error, and the loader (`ldr_gemdos.c`) turns every short read into `EIO`. The loader could try to read the rest, which returns the real error.
* **`ENODEV` for calls on a driver that isn't open**, and the separation of start and publish. Part of the planned `IODriver` lifecycle redesign.

## Standard Tests

Run after every step, in the emulator with a boot disk in `fd0` and a copy of a disk in `fd1`:

1. Boot, log in, run `ctest`, log out, shut down.
2. Format the disk in `fd1`, mount it, copy `ctest` to it, unmount it. Mount it again and run the copied `ctest`.
3. Fill a disk with files, delete some of them, unmount. Mount it again and check the list and the contents.
4. Swap the disk in `fd1` for another one in the middle of a copy. The copy fails and the disk can be unmounted. Compare the second disk with its original on the host with `diskimage diff`. **They must be identical.**
5. Remove a mounted disk, insert it again: the mount stays lost, a new mount after an unmount works.

Steps 2, 4 and 5 are also tested on real hardware (A1200 or A3000), because the timing of a real drive is different.

## Main Risks

| Risk | What we do about it |
|---|---|
| A write goes to the wrong disk | The check when a request is executed exists in every step. Standard test 4 after every step |
| Lost wakeup or deadlock between cache, driver and device | The lock rules above. No lock is held across a call to another layer. Step 1 is tested on its own |
| Use of a request after its completion | Rule 5. The queue item stays separate until `kdispatch` is gone |
| System doesn't boot | Small commits. Moving and changing code is separated |
| Boot code finds a device instead of a driver | A device has no categories |
| ROM is full in the debug build | Size check after every step. Step 6 frees space |
