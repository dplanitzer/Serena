// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _KPI_IOCTL_H
#define _KPI_IOCTL_H 1

#include <stdint.h>

typedef uint16_t iocat_t;


#define _IOCAT(major, minor) ((iocat_t)((major << 8) | (minor)))

// Major driver categories. Major categories are derived from the I/O categories
// defined below.
#define IOCAT_NONE          0
#define IOCAT_END           IOCAT_NONE
#define IOCAT_HID           1
#define IOCAT_DISK          2
#define IOCAT_TAPE          3
#define IOCAT_MEMORY        4
#define IOCAT_VIDEO         5
#define IOCAT_AUDIO         6
#define IOCAT_BUS           7
#define IOCAT_COM           8
#define IOCAT_UNSPECIFIED   10

// HID Category
#define IOHID_KEYBOARD      _IOCAT(IOCAT_HID, 1)
#define IOHID_KEYPAD        _IOCAT(IOCAT_HID, 2)
#define IOHID_MOUSE         _IOCAT(IOCAT_HID, 3)
#define IOHID_TRACKBALL     _IOCAT(IOCAT_HID, 4)
#define IOHID_STYLUS        _IOCAT(IOCAT_HID, 5)
#define IOHID_LIGHTPEN      _IOCAT(IOCAT_HID, 6)
#define IOHID_ANALOG_JOYSTICK   _IOCAT(IOCAT_HID, 7)
#define IOHID_DIGITAL_JOYSTICK  _IOCAT(IOCAT_HID, 8)
#define IOHID_DISPLAY       _IOCAT(IOCAT_HID, 9)
#define IOHID_BEAM          _IOCAT(IOCAT_HID, 10)

// Disk Category
#define IODISK_FLOPPY       _IOCAT(IOCAT_DISK, 1)
#define IODISK_ZIP          _IOCAT(IOCAT_DISK, 2)
#define IODISK_HARDDISK     _IOCAT(IOCAT_DISK, 3)
#define IODISK_SSD          _IOCAT(IOCAT_DISK, 4)
#define IODISK_CDROM        _IOCAT(IOCAT_DISK, 5)
#define IODISK_DVDROM       _IOCAT(IOCAT_DISK, 6)
#define IODISK_BLUERAY      _IOCAT(IOCAT_DISK, 7)
#define IODISK_VIDEODISC    _IOCAT(IOCAT_DISK, 8)
#define IODISK_RAMDISK      _IOCAT(IOCAT_DISK, 9)
#define IODISK_ROMDISK      _IOCAT(IOCAT_DISK, 10)

// Tape Category
#define IOTAPE_LTO          _IOCAT(IOCAT_TAPE, 1)
#define IOTAPE_DLT          _IOCAT(IOCAT_TAPE, 2)
#define IOTAPE_DAT          _IOCAT(IOCAT_TAPE, 3)

// Memory Category
#define IOMEM_RAM           _IOCAT(IOCAT_MEMORY, 1)

// Video Category
#define IOVID_FB            _IOCAT(IOCAT_VIDEO, 1)
#define IOVID_BLITTER       _IOCAT(IOCAT_VIDEO, 2)
#define IOVID_GPU_2D        _IOCAT(IOCAT_VIDEO, 3)
#define IOVID_GPU_3D        _IOCAT(IOCAT_VIDEO, 4)

// Audio Category
#define IOAUD_SYNTH         _IOCAT(IOCAT_AUDIO, 1)
#define IOAUD_DA            _IOCAT(IOCAT_AUDIO, 2)
#define IOAUD_AD            _IOCAT(IOCAT_AUDIO, 3)
#define IOAUD_MIDI          _IOCAT(IOCAT_AUDIO, 4)

// Bus Category
#define IOBUS_SCSI          _IOCAT(IOCAT_BUS, 1)
#define IOBUS_ATA           _IOCAT(IOCAT_BUS, 2)
#define IOBUS_ZORRO         _IOCAT(IOCAT_BUS, 3)
#define IOBUS_PCI           _IOCAT(IOCAT_BUS, 4)
#define IOBUS_NUBUS         _IOCAT(IOCAT_BUS, 5)
#define IOBUS_ISA           _IOCAT(IOCAT_BUS, 6)
#define IOBUS_EISA          _IOCAT(IOCAT_BUS, 7)
#define IOBUS_MICROCHANNEL  _IOCAT(IOCAT_BUS, 8)
#define IOBUS_ADB           _IOCAT(IOCAT_BUS, 9)
#define IOBUS_PS2           _IOCAT(IOCAT_BUS, 10)
#define IOBUS_GP            _IOCAT(IOCAT_BUS, 11)
#define IOBUS_USB           _IOCAT(IOCAT_BUS, 12)
#define IOBUS_FIREWIRE      _IOCAT(IOCAT_BUS, 13)
#define IOBUS_VIRTUAL       _IOCAT(IOCAT_BUS, 14)
#define IOBUS_PROPRIETARY   _IOCAT(IOCAT_BUS, 15)

// Communication (Network) Category
#define IOCOM_SERIAL        _IOCAT(IOCAT_COM, 1)
#define IOCOM_CENTRONICS    _IOCAT(IOCAT_COM, 2)
#define IOCOM_ETHERNET      _IOCAT(IOCAT_COM, 3)
#define IOCOM_TOKENRING     _IOCAT(IOCAT_COM, 4)
#define IOCOM_FDDI          _IOCAT(IOCAT_COM, 5)
#define IOCOM_WIFI          _IOCAT(IOCAT_COM, 6)

// Unspecified Category
#define IOUNS_UNKNOWN       _IOCAT(IOCAT_UNSPECIFIED, 0)
#define IOUNS_PROPRIETARY   _IOCAT(IOCAT_UNSPECIFIED, 1)



// The maximum number of categories that a driver may conform to. This includes
// the terminating IOCAT_END.
#define IOCAT_MAX   16


#define IOCATS_DEF(__name, ...) \
static const iocat_t __name[] = { __VA_ARGS__, IOCAT_END }

#define IOCATS_NONE(__name) \
static const iocat_t __name[] = { IOCAT_END }


//
// Driver Commands
//

#define _IOCMD_ACC_RD   0x01
#define _IOCMD_ACC_WR   0x02
#define _IOCMD_ACC_RDWR (_IOCMD_ACC_RD | _IOCMD_ACC_WR)

// The command only returns information about the driver or its device. It neither
// changes any state nor gives access to user data. So it may also be used if the
// driver was opened with O_INFONLY.
#define _IOCMD_FLAG_INFO    0x01
#define _IOCMD_FLAG_2       0x02


#define IOCMD_MAKE(__protocol, __action, __accessmode, __flags) \
(((__protocol) << 16) | ((__action) << 4) | ((__accessmode) << 2) | (__flags))

// Returns the signed protocol number. Protocol numbers are limited to 16 bits.
// Number 0 is reserved, values > 0 are well-known protocols that may be shared
// between vendors and values < 0 are private protocols that are for use by a
// single vendor only. 
#define IOCMD_PROTOCOL(__cmd) \
((int)((__cmd) >> 16))

// Returns the unsigned action number in a protocol. A protocol defines which
// actions exist and what their semantics are. Action numbers are limited to
// 12 bits. Action 0 is reserved. 
#define IOCMD_ACTION(__cmd) \
(((__cmd) >> 4) & 0x0fff)

// Returns the access mode that is required to be able to use the action. The
// driver handler returns EBADF if the handler wasn't opened with at least one
// of the access modes specified by the access mode mask. The only exception are
// information commands, see IOCMD_IS_INFO().
#define IOCMD_ACCESSMODE(__cmd) \
(((__cmd) >> 2) & 0x3)

// Returns true if the command may also be used if the driver was opened with
// O_INFONLY.
#define IOCMD_IS_INFO(__cmd) \
(((__cmd) & _IOCMD_FLAG_INFO) != 0)


// Well-known driver protocols
#define IOPROTO_DRV     1
#define IOPROTO_HID     2
#define IOPROTO_FB      3
#define IOPROTO_TTY     4
#define IOPROTO_DISK    5


// Core protocol

// Returns the unique driver id. Note that this id is not suitable for
// persistence. The id for a driver may change from one boot cycle to the next.
// Use the driver path ('/dev/xxx') instead if you need to persist
// the name of a particular driver instance. The driver id is used to easily and
// efficiently refer to a particular driver instance with respect to the current
// boot cycle.
// get_id(void) -> id
#define IOCMD_DRV_ID \
IOCMD_MAKE(IOPROTO_DRV, 1, _IOCMD_ACC_RD, _IOCMD_FLAG_INFO)

// Returns a copy of the I/O categories to which the driver conforms. The
// categories are returned in the buffer 'cats' with byte size sizeof(iocat_t) *
// 'bufsiz'. 'bufsiz' should be IOCAT_MAX to ensure that the buffer is big
// enough to hold all categories. Returns EINVAL if 'bufsiz' is 0 and ERANGE if
// 'bufsiz' is less than the number of I/O categories stored in the driver plus
// one. The returned I/O categories string is terminated by IOCAT_END.
// get_categories(iocat_t* _Nonnull cats, size_t bufsiz)
#define IOCMD_DRV_CATEGORIES \
IOCMD_MAKE(IOPROTO_DRV, 2, _IOCMD_ACC_RD, _IOCMD_FLAG_INFO)

#endif /* _KPI_IOCTL_H */
