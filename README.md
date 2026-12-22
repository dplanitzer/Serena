# About The Project

Serena OS is what you get when modern operating system design and implementation meets vintage hardware like the Amiga computers. It is based on dispatch queues rather than threads, supports multiple users, is inspired by POSIX, yet retains its own character, is strongly object-oriented in terms of design and implementation and prepared for a cross platform future.

Check out the [Wiki](https://github.com/dplanitzer/Serena/wiki) for more details on the OS, how to build it, run it and how to create apps for it.

https://github.com/user-attachments/assets/dd74f3f0-69fe-4d1f-b083-2e47a93a5004

Serena OS comes with a powerful shell which implements a formally defined shell language. You can find the shell documentation [here](user/cmd/shell/README.md).

## Features

### Kernel

* Kernel and user space separation in the sense of code privilege separation (not memory space separation)
* Dispatch queues with multiple scheduling classes and execution priorities
* Virtual processors (vcpus) with dynamic and static priorities and pervasive preemptive scheduling
* Interrupt handling with support for callbacks, posting semaphores or sending signals to wake a vcpu
* Physical memory management (no virtual memory support yet)
* In-kernel object runtime system to enable easy, efficient and less error-prone implementation of drivers and filesystems
* Hierarchical processes, process groups and user sessions with support for command line arguments, environment variables and I/O resource descriptor inheritance
* Hierarchical filesystem structure with support for mounting/unmounting multiple filesystems like in POSIX systems
* SerenaFS with permission, user and group id support and file sizes up to 129GB on 32-bit platforms
* Support for 3.5" DD, 3.5" HD and 5.25" floppy disks, ROM and RAM-based disks
* Support for aout/GemDOS executables
* Support for bi-directional pipes with POSIX semantics
* Monotonic clock and repeating timers with overflow protection
* Wait-on-address primitives to support the implementation of low-latency userspace mutexes, condition variables and semaphores
* In-kernel counting semaphores, condition variables and mutexes to fully support the pervasive preemptive nature of kernel code
* Support for Zorro II and III expansion boards
* Event driver with support for keyboard, mouse, joystick, paddles and light pens
* Explicit-mode graphics driver model with support for framebuffers, offscreen images and sprites (not taking advantage of the Blitter yet)
* VT52 and VT100 series compatible console with support for Unicode characters

### Userspace Libraries

* Serena system API with support for processes, dispatch queues, time and file I/O
* libc: C99 compatible standard library with a number of Serena specific, C11, C23 and POSIX inspired extensions
* libm: implementation of the C99 standard floating-point math library
* libclap: command line interface argument parsing library
* libdispatch: userspace dispatch queue library with serial and concurrent work queue, work item cancellation, timer and signal monitoring support
* libgd: graphics device library for userspace applications
* libflowterm: library to allow apps to easily print styled text and draw to terminals and to collect keyboard and mouse events
* libreadline: interactive line reading library with history support for terminal-based applications 

### Apps & Tools

* A powerful [shell](user/cmd/shell/README.md) with many built-in commands, flexible line editing, history and Unicode support
* A fun game known as snake
* Numerous command line tools to work with files, filesystems, disks, processes, etc

## Supported Hardware

Serena OS runs on the Amiga 1200, 3000 and 4000. See [Supported Hardware](https://github.com/dplanitzer/Serena/wiki/Supported-Hardware) in the Wiki for the full list of supported hardware and for how to configure an emulator.

## Getting Started

Follow the instructions in the [Wiki](https://github.com/dplanitzer/Serena/wiki) to set up the needed development environment to build the OS, build it and run it with the help of an Amiga emulator or on real Amiga hardware.

## Contributing

Bug reports, documentation fixes, tests and code are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md) for how to report a bug, build and test the OS and submit a pull request.

## License

Distributed under the MIT License. See [LICENSE](LICENSE) for more information, including the licenses of the third-party code that Serena OS uses.

## Contact

Dietmar Planitzer - [@linkedin](https://www.linkedin.com/in/dplanitzer)

Project link: [https://github.com/dplanitzer/Serena](https://github.com/dplanitzer/Serena)
