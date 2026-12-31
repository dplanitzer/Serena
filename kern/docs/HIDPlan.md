# HID Input: Design and Implementation Plan

**Status:** 2026-12-31. All steps are done and tested. The paddle and light pen still need a final test on real hardware. `ctest speed` on an A1200 is about 3.5% faster than before step 1.

Today the vcpu of the `IOHIDManager` wakes up on every vertical blank (VBL) and asks every input device for a report, even if nobody has touched anything. This plan turns this around: a device tells the manager that it has a new report, and the manager sleeps until then. The mouse, joystick, paddle and light pen drivers sample their hardware in a VBL interrupt handler of their own.

HRM is the *Amiga Hardware Reference Manual*, 3rd edition.

## What is wrong today

| Problem | Where |
|---|---|
| Two context switches per VBL without any input | `_vbl_handler()` |
| Everyone who waits for a HID event is woken up on every VBL too. `_collect_pointing_device_reports()` and `_collect_gamepad_reports()` return true if a device exists, not if there is an event, and then `_events_available()` is called | `_reports_collector_loop()` |
| The paddle and light pen are read whenever the vcpu gets to run, which isn't synchronized to the VBL | `AmiPaddle`, `AmiLightPen` |
| The averaging skips every fifth frame: the call that calculates the average doesn't take a sample. A new average takes 5 frames and is reported one frame later | `AmiPaddle`, `AmiLightPen` |
| With a paddle in both ports, the second one always reads a position near 0. The START bit resets the counters of **both** ports, and the first paddle sets it before the second one has read its counters | `AmiPaddle_getReport()` |
| A light pen can't be selected at all. The `case` for port 0 has no `break` and falls into `return EINVAL` | `IOGPBus_SetPortDevice_Locked()` |
| Reading the light pen busy-waits for the next scanline. This is too long for an interrupt handler | `AmiBeamDevice_getBeamPosition()` |

## Design

### Overview

```
VBL IRQ -> handler of the device: sample, compare with the last state
             no change: done
             change:    store the new state, IOHIDDevice_Signal()
                          -> IOHIDManager_Signal(): mark the device, wake up the vcpu

vcpu    -> for every marked device: clear the mark, getReport(), post events
```

The keyboard works the same way, but it starts with the keyboard interrupt instead of the VBL.

### Signaling

```c
// IOHIDManager.h
extern void IOHIDManager_Signal(IOHIDManagerRef _Nonnull self, did_t driverId);

// IOHIDDevice.h
extern void IOHIDDevice_Signal(IOHIDDeviceRef _Nonnull self);
```

Both may be called from an interrupt handler and from a vcpu. `IOHIDDevice_Signal()` calls the manager with its own driver id. `IOInit()` creates and starts the manager before the platform expert, so it exists before the first input device.

`IOHIDManager_Signal()` looks for the id in the keyboard, pointing device and gamepad slots. There are 5 slots at most, so this is a short loop, and it only runs if something has changed. It marks the slot and sends `SIGRPT` (replaces `SIGVBL`) to the vcpu. An unknown id is ignored: the device isn't connected yet or not anymore.

`IOHIDDevice.setReportTarget()` is removed. Nobody calls or implements it, and the new functions replace it.

### Manager

All input devices use the same slot:

```c
typedef struct hid_slot {
    IOHIDDeviceRef _Nullable    drv;
    did_t                       id;         // 0 -> slot is free
    volatile bool               isPending;  // irq state: a report is available
} hid_slot_t;
```

Rules:

1. The mark is cleared **before** `getReport()` is called. A change that comes in during the call marks the device again, so nothing is lost.
2. `id` and `isPending` are shared with interrupt handlers. A slot is filled in and cleared with interrupts disabled.
3. A device is marked right after it was connected. This picks up its current state, e.g. a button that is already pressed, and covers signals that came in before the connection.
4. A disconnect clears the slot first and then closes the driver.
5. `_events_available()` is only called if an event was really added to the queue.

The logical mouse needs one more change. Its button state is the combination of all pointing devices, and today all of them are asked every time. In the future only the marked ones are asked, so every pointing device slot remembers its own buttons. A disconnect wakes up the vcpu, so that a button that was held down on the removed device is released.

A welcome side effect: a light pen and a mouse can be used together. Today the light pen overwrites the mouse position on every VBL.

The key repeat doesn't depend on the VBL. A blocked reader waits until the next repeat is due, and event monitors use `evqRepeatTimer`. But the wakeups on every VBL could have hidden a bug there, so it has its own test.

### Interrupt handlers of the devices

* `start()` sets up the hardware, takes a first sample, adds the handler and calls `irq_enable_src(IRQ_ID_VBLANK)`. The handler is added last, so a `start()` that fails never leaves one behind. The interrupt source is shared and never turned off again.
* `stop()` removes the handler first. The handler can't run anymore once `irq_remove_handler()` returns, because it changes the list with interrupts disabled. `IODriver_Terminate()` disconnects the manager before it calls `stop()`.
* The handler gets a small structure inside of the driver object as its argument. So the assembly code doesn't have to know the layout of `IODriver`.

Order of the VBL handlers:

| Priority | Handler |
|---|---|
| `IRQ_PRI_HIGHEST + 4` | Copper and sprites (exists) |
| `IRQ_PRI_HIGHEST + 8` | Input devices |
| `IRQ_PRI_HIGHEST + 12` | Start of the pot counters |

### Mouse and joystick

Both read the same three registers, so they can share one assembly handler (new files `AmiPort.[ch]` and `AmiPort_asm.s`). It packs everything into one long word, and a single comparison finds any change:

```
bits 31-16   JOYxDAT
bits 15-8    POTINP     right and middle button
bits 7-0     CIAAPRA    left/fire button
```

```
_AmiPort_OnVerticalBlank:
    move.l  4(sp), a0                   ; ami_port_t*
    move.l  ap_joydat(a0), a1
    move.w  (a1), d0
    swap    d0
    move.w  CUSTOM_BASE + POTGOR, d0
    move.b  CIAAPRA, d0
    and.l   ap_mask(a0), d0             ; only the bits of this device
    cmp.l   ap_state(a0), d0
    beq.s   .done
    move.l  d0, ap_state(a0)
    move.l  ap_device(a0), -(sp)
    jsr     _IOHIDDevice_Signal
    addq.l  #4, sp
.done:
    rts
```

The drivers only differ in the mask (`$FFFF` for the counters of the mouse, `$0303` for the switches of the joystick) and in `getReport()`, which decodes `ap_state` on the vcpu. No lock is needed because the state is read with one `move.l`.

The mouse calculates its movement in `getReport()`, as the difference to the counters of its previous report. The limit is the same as today: at most 127 counts between two reports.

### Paddle

HRM p. 234-236: read the counters in the vertical blank, then start them again. The result is valid one frame later. Several readings have to be averaged because all potentiometers jitter.

**Starting the counters** moves from the driver to `AmiPotgo`, because it affects both ports. `AmiPotgo` installs its own VBL handler while at least one paddle is active. It runs after all input devices, so both paddles have read their counters by then.

**Position.** The handler adds up 2 frames and compares the average with the last reported position. The first frame after `start()` is dropped because no measurement was running yet.

**Jitter.** Averaging alone isn't enough. A paddle that sits between two values would still wake up the manager all the time. The new position is therefore only reported if it differs by more than 1 count (of 256) from the last one, or if it reaches 0 or 255. So the end positions are always exact.

**Buttons** are bits 1 and 9 of `JOYxDAT`. They aren't averaged and a change is signaled right away.

The handler is written in assembly.

### Light pen

HRM p. 238-239: the pen freezes the beam counters. They stay frozen until line 20, so a VBL handler can simply read the position. The counters hold a value of at least `$10500` if the pen didn't trigger.

* `getBeamPosition()` reads `VPOSR` as a long word twice in a row, without waiting for a scanline. Two different values mean that the counters are running, because the handler was more than 20 lines late. The sample then counts as "not triggered". The horizontal counter advances every 280 ns, so two reads can't return the same value by accident.
* It returns a screen position. Today it returns the raw beam position, which is off by the origin and the scale of the display window. The conversion uses the same numbers as the sprites.
* The function is documented as callable from an interrupt handler.
* The handler averages 4 frames. As today, there is a position if the pen has triggered in at least half of them.
* It signals if the average position has changed, if the pen starts or stops to see the beam, or if a button has changed.
* This handler is written in C because it calls another driver, `IOHIDBeamDevice`. It only runs while a light pen is selected.

Two fixes in the same step:

* **Ports.** Add the missing `break`, and allow both ports. According to HRM p. 238 the light pen is on the first port only on the A1000. On the A500, A2000 and A3000 it is on the **second** port by default, and a jumper selects the first one.
* **Buttons.** The switch in the tip of the pen (pin 5) is reported as the middle button today and pin 9 as the right one. There is no left button. Proposal: the tip becomes button 0 (left), pin 9 stays button 1 (right).

To check on real hardware: `$10500` is line 261, the end of an NTSC frame. A PAL frame has 312 lines, so the lower part of a PAL screen may be treated as "not triggered". The book only describes NTSC.

### Keyboard

`AmiKeyboard_OnKeyboardInterrupt()` calls `IOHIDDevice_Signal()` after it has queued the key, also if the queue was full. Nothing else changes. Key presses no longer wait for the next VBL.

## Steps

Every step leaves a working system and is built, tested and committed on its own. The VBL handler of the manager stays until step 5 and marks those devices that haven't been converted yet.

### Step 1: Signaling and keyboard

* Slots, marks, `IOHIDManager_Signal()`, `IOHIDDevice_Signal()`, and `_events_available()` only for real events.
* The keyboard signals.
* `IOInit()` creates and starts the manager. Before this, it was created after the drivers.
* `ctest hid` gets keys to select the device type of the second port. No program can do this today, so the joystick, paddle and light pen can't be tested without it.

### Step 2: Mouse and joystick

* `AmiPort_asm.s`, `start()` and `stop()` of both drivers.

### Step 3: Paddle

* VBL handler in `AmiPotgo`, new `AmiPaddle`.

### Step 4: Light pen

* `AmiBeamDevice` without the wait, new `AmiLightPen`, the fixes for the ports and buttons.

### Step 5: Cleanup

* Remove the VBL handler of the manager and `setReportTarget()`. The manager is now completely passive.
* Update the comments in `IOHIDDevice.h`, which describe how a driver delivers its reports.

## Tests

After every step:

1. Boot, log in, type, hold down a key in the shell and in `snake`.
2. `ctest hid`: move the mouse, press all buttons, hide and show the cursor. `ctest evm_hid` and `ctest hid_last`.
3. Hold down a mouse button and switch the port to another device: a mouse-up event has to arrive.
4. Switch the port between all device types many times while the mouse is moving.

| Step | Additional tests |
|---|---|
| 1 | Type fast and hold down several keys: no key is lost or stuck |
| 2 | Joystick: all 8 directions and both buttons. No events while nothing is touched |
| 3 | A paddle that isn't touched sends no events. Both end positions are reached. Paddles in both ports at the same time |
| 4 | The pen follows the screen position. Moving it away from the screen leaves the cursor where it is |
| 5 | `ctest speed` compared with the numbers from before step 1 |

The paddle and light pen need real hardware for a final test. An emulator doesn't reproduce the jitter.

## Observations

* Paddle selected but none connected (WinUAE, PAL): moving a mouse in the other port created motion events with the positions -20480 and -20224. Nothing stops the counters in this case. They count the 304 lines after the 8 reset lines of a PAL frame, wrap past 255 and end at 48. The mouse shifted the time of the read by a line. Fixed by step 3, because the counters are now read at the same time in every frame.
* The same wrap can happen to a real paddle on a PAL machine if its resistance is so high that it needs more than 255 lines. It can't on NTSC (262 lines per frame). The hardware doesn't tell us, so we can't detect it.

## Main Risks

| Risk | What we do about it |
|---|---|
| Lost wakeup: a change is only reported with the next one, e.g. a button stays pressed | Rules 1 and 3 of the manager |
| Something relied on the wakeups on every VBL | Key repeat and event monitor tests in step 1, where these wakeups end for the readers |
| A handler runs after its driver is gone | `stop()` removes the handler first |
| Too much time in the interrupt | One comparison per VBL for the mouse and joystick, no busy-waiting, decoding on the vcpu |
| ROM is full in the debug build | Size check after every step |

## Decisions

These are my proposals where the request left room or where the code needs more than was asked for:

1. The mouse and joystick share one handler.
2. The paddle averages 2 frames and ignores changes of 1 count. The light pen averages 4 frames.
3. The light pen is allowed on both ports, and its tip becomes the left button.
4. The names are `IOHIDManager_Signal()` and `IOHIDDevice_Signal()`.
