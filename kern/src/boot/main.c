//
//  main.c
//  kernel
//
//  Created by Dietmar Planitzer on 2/4/21.
//  Copyright © 2021 Dietmar Planitzer. All rights reserved.
//

#include <assert.h>
#include <string.h>
#include <ext/math.h>
#include <console/Console.h>
#include <diskcache/DiskCache.h>
#include <driver/IOLib.h>
#include <filemanager/FilesystemManager.h>
#include <filesystem/Filesystem.h>
#include <filesystem/kernfs/KernFS.h>
#include <hal/clock.h>
#include <hal/irq.h>
#include <hal/sched.h>
#include <kei/kei.h>
#include <kern/kernlib.h>
#include <kern/log.h>
#include <kpi/filesystem.h>
#include <process/kerneld.h>
#include <process/ProcessManager.h>
#include <sched/mtx.h>
#include <sched/sched.h>
#include <sched/vcpu_pool.h>
#include <kern/kalloc.h>
#include "BootAllocator.h"
#include "boot_screen.h"


// Size of a disk cache block in bytes
#define DISK_CACHE_BLOCK_SIZE       512

// Percentage of the motherboard RAM that the disk cache may use for block data
#define DISK_CACHE_RAM_PERCENTAGE   10

// The disk cache holds at least this many blocks, independent of the RAM size
#define DISK_CACHE_MIN_BLOCK_COUNT  64

extern char _text, _etext, _data, _edata, _bss, _ebss;

extern errno_t kerneld_init(void);
extern errno_t init_pseudo_devices(void);
extern errno_t init_console(void);
extern FileHierarchyRef _Nonnull create_root_file_hierarchy(bt_screen_t* _Nonnull bscr);
_Noreturn static void OnStartup(const sys_desc_t* _Nonnull pSysDesc);
static void OnMain(void);


static char* gInitialHeapBottom;
static char* gInitialHeapTop;

static bt_screen_t gBootScreen;


// Called from the boot services at system reset time. Only a very minimal
// environment is set up at this point. IRQs and DMAs are off, CPU vectors are
// set up and a small reset stack exists. This function should kick off the
// kernel initialization by primarily setting up the kernel data and bss segments,
// basic memory management and the virtual boot processor. Note that this
// function is expected to never return.
_Noreturn void OnBoot(sys_desc_t* _Nonnull pSysDesc)
{
    const size_t data_size = &_edata - &_data;
    const size_t bss_size = &_ebss - &_bss;

    // Copy the kernel data segment from ROM to RAM
    memcpy(&_data, &_etext, data_size);

    // Initialize the BSS segment
    memset(&_bss, 0, bss_size);


    // Initialize the kernel logging package. This has to happen before anything
    // that may call printf(), assert() or fatal(), since those depend on the
    // log formatters. It only touches static data.
    log_init();


    // Carve the kernel data and bss out from memory descriptor #0 to ensure that
    // our kernel heap is not going to try to override the data/bss region. The
    // linker script places the data and bss segments at the bottom of chip RAM,
    // which is described by memory descriptor #0. Note that we go by the end
    // address of the bss segment since there may be padding between the data
    // and the bss segment.
    mem_desc_t* md0 = &pSysDesc->motherboard_ram.desc[0];
    assert(pSysDesc->motherboard_ram.desc_count > 0);
    assert(md0->lower <= &_data && &_ebss <= md0->upper);

    gInitialHeapBottom = __Ceil_Ptr_PowerOf2(&_ebss, CPU_PAGE_SIZE);
    md0->lower = gInitialHeapBottom;


    // Store a reference to the system description in our globals
    g_sys_desc = pSysDesc;


    // Initialize the Kernel Express Interface table. It only depends on the CPU
    // type and it has to be ready before the first user process is created
    kei_init();


    // Register all classes from the __class section
    RegisterClasses();


    // Create the boot allocator
    BootAllocator boot_alloc;
    BootAllocator_Init(&boot_alloc, pSysDesc);


    // Initialize the scheduler
    sched_create(&boot_alloc, pSysDesc, (vcpu_func_t)OnStartup, pSysDesc);


    // Don't need the boot allocator anymore
    gInitialHeapTop = BootAllocator_GetLowestAllocatedAddress(&boot_alloc);
    BootAllocator_Deinit(&boot_alloc);


    // Do the first ever context switch over to the boot virtual processor
    // execution context.
    sched_switch_to_boot_vcpu();
}

// Invoked by onBoot(). The code here runs in the boot virtual processor execution
// context. Interrupts and DMAs are still turned off.
//
// Phase 1 initialization is responsible for bringing up the interrupt handling,
// basic memory management, monotonic clock and the kernel main dispatch queue.
_Noreturn static void OnStartup(const sys_desc_t* _Nonnull pSysDesc)
{
    decl_try_err();

    // We're running on the boot vcpu now, so the log package can use its lock
    log_start_locking();


    // Initialize the kernel heap
    try_bang(kalloc_init(pSysDesc, gInitialHeapBottom, gInitialHeapTop));

    
    // Initialize the monotonic clock
    clock_init_mono(g_mono_clock);

    
    // Initialize the virtual processor pool
    try_bang(vcpu_pool_create(&g_vcpu_pool));
    

    // Start the monotonic clock
    clock_start(g_mono_clock);


    // Enable interrupt processing
    irq_restore_mask(IRQ_MASK_NONE);


    // Create the process manager
    try(ProcessManager_Create(&gProcessManager));


    // Create the filesystem manager
    try(FilesystemManager_Create(&gFilesystemManager));


    // Create the disk cache
    // Divide before multiplying to avoid an overflow on machines with lots of RAM
    const size_t diskCacheBytes = sys_desc_getramsize(pSysDesc) / 100 * DISK_CACHE_RAM_PERCENTAGE;
    const size_t diskCacheBlockCount = __max(diskCacheBytes / DISK_CACHE_BLOCK_SIZE, DISK_CACHE_MIN_BLOCK_COUNT);
    try(DiskCache_Create(DISK_CACHE_BLOCK_SIZE, diskCacheBlockCount, &gDiskCache));
    

    // Create the kerneld process and publish it
    try(kerneld_init());


    // Detect hardware and initialize boot-time drivers
    try(IOInit());


    // Create pseudo devices
    try(init_pseudo_devices());

    
    // Open the boot screen and show the boot logo
    bt_open(&gBootScreen);


    // Create the root file hierarchy
    FileHierarchyRef pRootFh = create_root_file_hierarchy(&gBootScreen);

    
    // Start the filesystem management services
    try(FilesystemManager_Start(gFilesystemManager));


    // Spawn systemd
    try(kerneld_spawn_systemd(gKernelProcess, pRootFh));
    Object_Release(pRootFh);

    
    // The boot virtual processor now takes over the duties of reaping no longer
    // needed vcpus.
    vcpu_pool_reaper_main(g_vcpu_pool);

catch:
    // Note that printf() would only write to the log buffer at this point since
    // the console doesn't exist yet. fatal() halts the machine with the fatal
    // error screen and makes the message available in memory dumps.
    fatal("Error: unable to complete startup: %d", err);
    /* NOT REACHED */
}

// Invoked via system call by login. Shut down the boot screen and initialize
// the VT100 console. Only the first successful call does anything; later calls
// return EOK, so that e.g. a login that systemd restarted finds the console in
// place.
// XXX This is a temporary solution until the VT100 console has been moved to
// XXX user space.
errno_t SwitchToFullConsole(void)
{
    static mtx_t gConsoleSwitchLock;    // BSS which gives us effectively MTX_INIT
    static bool gIsFullConsole;
    decl_try_err();

    mtx_lock(&gConsoleSwitchLock);
    if (!gIsFullConsole) {
        bt_close(&gBootScreen);
        err = init_console();
        if (err == EOK) {
            log_switch_to_console();
            gIsFullConsole = true;
        }
    }
    mtx_unlock(&gConsoleSwitchLock);

    return err;
}
