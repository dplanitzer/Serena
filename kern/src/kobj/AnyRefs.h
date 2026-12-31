// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef AnyRefs_h
#define AnyRefs_h

#include <kobj/Class.h>

// This header works around the limitation of typedef in C99 and older where it
// isn't legal to redefine the EXACT SAME type. Just don't get me started on
// this topic...

class_ref(Any);
class_ref(Object);

class_ref(AddressSpace);
class_ref(DiskBlock);
class_ref(DiskCache);
class_ref(DiskContainer);
class_ref(DriverHandler);
class_ref(EventMonitorHandler);
class_ref(FileHierarchy);
class_ref(Filesystem);
class_ref(FilesystemManager);
class_ref(FSContainer);
class_ref(FSOperation);
class_ref(Inode);
class_ref(InodeHandler);
class_ref(IODiskDevice);
class_ref(IODiskDriver);
class_ref(IODiskHandler);
class_ref(IODriver);
class_ref(IODriverHandler);
#if __IOGPBUS__ > 0
class_ref(IOGPBus);
#endif
class_ref(IOGraphicsDriver);
class_ref(IOGraphicsHandler);
class_ref(IOHIDBeamDevice);
class_ref(IOHIDDevice);
class_ref(IOHIDDisplay);
class_ref(IOHIDHandler);
class_ref(IOHIDManager);
class_ref(IOPlatformExpert);
class_ref(IORAMDiskDevice);
class_ref(IORegistry);
class_ref(IOROMDiskDevice);
class_ref(IOSynchronousDiskDevice);
class_ref(Handler);
class_ref(KernFS);
class_ref(KfsDirectory);
class_ref(KfsNode);
class_ref(KfsSpecial);
class_ref(LogDriver);
class_ref(LogHandler);
class_ref(NullDriver);
class_ref(NullHandler);
class_ref(PipeHandler);
class_ref(Pipe);
class_ref(Process);
class_ref(ProcessManager);
class_ref(PseudoHandler);
class_ref(SerenaFS);
class_ref(SfsDirectory);
class_ref(SfsFile);
class_ref(SfsRegularFile);
class_ref(Terminal);
class_ref(TerminalControllerHandler);
class_ref(TerminalHandler);
class_ref(VirtualDiskManager);

// Amiga
class_ref(AFDBus);
class_ref(AFDDevice);
class_ref(AGADriver);
class_ref(AmiBeamDevice);
class_ref(AmiExpert);
class_ref(AmiGPBus);
class_ref(AmiHIDDisplay);
class_ref(AmiJoystick);
class_ref(AmiKeyboard);
class_ref(AmiLightPen);
class_ref(AmiMouse);
class_ref(AmiPaddle);
class_ref(ZorroBus);
class_ref(ZorroDevice);
class_ref(ZRamDriver);

#endif /* AnyRefs_h */
