// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "ZorroBus.h"
#include "ZorroDevice.h"
#include <hal/cpu.h>
#include <hal/sys_desc.h>
#include <hal/hw/m68k-amiga/chipset.h>
#include <hal/hw/m68k-amiga/kickstart.h>
#include <hal/hw/m68k-amiga/ramsey390541.h>
#include <kern/kalloc.h>
#include <kern/kernlib.h>
#include <machine/amiga/zorro.h>
#include <string.h>


// Maximum number of autoconfig entries that we support. Amiga 2000 offered the
// most slots with 5 and some 3rd party bus boards extended this to 8. A single
// physical board may show up as multiple autoconfig entries (multi-function
// boards).
#define ZORRO_MAX_SLOT_COUNT    16


typedef struct zorro_bus {
    size_t          count;
    zorro_conf_t    conf[ZORRO_MAX_SLOT_COUNT];
} zorro_bus_t;


// Autoconfig data of a board. The values are not inverted
typedef struct zorro_rom {
    uint8_t     type;
    uint8_t     product;
    uint8_t     flags;
    uint16_t    manufacturer;
    uint32_t    serialNumber;
} zorro_rom_t;


#ifdef BOOT_FROM_ROM
// Maximum number of boards that we probe (configured + shut up)
#define ZORRO_MAX_PROBE_COUNT   64


// Space for Zorro II auto configuration
#define ZORRO_2_CONFIG_BASE         ((uint8_t*)0x00e80000)

// Space for Zorro III auto configuration
#define ZORRO_3_CONFIG_BASE         ((uint8_t*)0xff000000)


// Space for Zorro II memory expansion boards
#define ZORRO_2_MEMORY_LOW          ((uint8_t*)0x00200000)
#define ZORRO_2_MEMORY_HIGH         ((uint8_t*)0x00a00000)

// Space for Zorro II I/O expansion boards
#define ZORRO_2_IO_LOW              ((uint8_t*)0x00e90000)
#define ZORRO_2_IO_HIGH             ((uint8_t*)0x00f00000)

// Extra Space for Zorro II I/O expansion boards available in Zorro 3 machines
#define ZORRO_2_EXTRA_IO_LOW        ((uint8_t*)0x00a00000)
#define ZORRO_2_EXTRA_IO_HIGH       ((uint8_t*)0x00b80000)

// Space for Zorro III (memory and I/O) expansion boards
#define ZORRO_3_EXPANSION_LOW       ((uint8_t*)0x10000000)
#define ZORRO_3_EXPANSION_HIGH      ((uint8_t*)0x80000000)
#endif



final_class_ivars(ZorroBus, IODriver,
);

IOCATS_DEF(g_cats, IOBUS_ZORRO);


errno_t ZorroBus_Create(ZorroBusRef _Nullable * _Nonnull pOutSelf)
{
    return IODriver_Create(class(ZorroBus), g_cats, (IODriverRef*)pOutSelf);
}


// Returns true if 'type' is the type of an expansion board
static bool z_is_board_type(uint8_t type)
{
    const uint8_t bus = (type >> 6) & 0x03;

    return (bus == 2 || bus == 3) ? true : false;
}

// Interprets the autoconfig data of a board. 'cfg' must be cleared by the caller.
// Returns false if the data is not valid.
static bool z_decode_rom(zorro_conf_t* _Nonnull cfg, const zorro_rom_t* _Nonnull rom)
{
    const uint8_t type = rom->type;
    const uint8_t flags = rom->flags;

    if (!z_is_board_type(type)) {
        return false;
    }


    // Type
    cfg->bus = (((type >> 6) & 0x03) == 2) ? ZORRO_BUS_3 : ZORRO_BUS_2;

    if (type & (1 << 5)) {
        cfg->type = ZORRO_TYPE_RAM;
    } else {
        cfg->type = ZORRO_TYPE_IO;
    }
    if (type & (1 << 3)) {
        cfg->flags |= ZORRO_FLAG_NEXT_IS_RELATED;
    }


    // Product, manufacturer and serial number
    cfg->product = rom->product;
    cfg->manufacturer = rom->manufacturer;
    cfg->serialNumber = rom->serialNumber;
    if (cfg->manufacturer == 0) {
        return false;
    }


    // Flags
    if (flags & (1 << 7)) {
        cfg->flags |= ZORRO_FLAG_MEMSPACE;
    }
    if (flags & (1 << 6)) {
        cfg->flags |= ZORRO_FLAG_CANT_SHUTUP;
    }
    
    const bool isExtendedSize = (cfg->bus == ZORRO_BUS_3) && (flags & (1 <<5)) != 0;
    const uint8_t physsiz = type & 0x07;
    static const size_t gBoardSizes[8] = {
        SIZE_MB(8),   SIZE_KB(64), SIZE_KB(128), SIZE_KB(256),
        SIZE_KB(512), SIZE_MB(1),  SIZE_MB(2),   SIZE_MB(4)
    };
    static const size_t gExtendedBoardSizes[8] = {
        SIZE_MB(16),  SIZE_MB(32),  SIZE_MB(64), SIZE_MB(128),
        SIZE_MB(256), SIZE_MB(512), SIZE_GB(1),  0
    };
    
    cfg->physicalSize = (isExtendedSize) ? gExtendedBoardSizes[physsiz] : gBoardSizes[physsiz];
    if (cfg->physicalSize == 0) {
        return false;
    }

    static const size_t gLogicalSize[12] = {
        SIZE_KB(64), SIZE_KB(128), SIZE_KB(256), SIZE_KB(512),
        SIZE_MB(1),  SIZE_MB(2),   SIZE_MB(4),   SIZE_MB(6),
        SIZE_MB(8),  SIZE_MB(10),  SIZE_MB(12),  SIZE_MB(14)
    };
    
    const uint8_t logsiz = (cfg->bus == ZORRO_BUS_3) ? flags & 0x0f : 0;
    switch (logsiz) {
        case 0x00: cfg->logicalSize = cfg->physicalSize; // logical size is same as physical size
            break;
        case 0x01: cfg->logicalSize = 0; // automatically sized by the kernel
            break;
        default:
            if (logsiz > 13) {
                return false;
            } else {
                cfg->logicalSize = gLogicalSize[logsiz - 2];
            }
            break;
    }

    return true;
}


#ifdef BOOT_FROM_ROM
// Reads a byte value from the given Zorro auto configuration address
static uint8_t z_read(volatile uint8_t* _Nonnull addr, bool invert, bool isZorro3)
{
    const size_t offset = (isZorro3) ? 0x100 : 0x002;
    volatile uint8_t* pHigh8 = addr;
    volatile uint8_t* pLow8 = addr + offset;
    uint8_t byte = (pHigh8[0] & 0xf0) | ((pLow8[0] >> 4) & 0x0f);
    
    return (invert) ? ~byte : byte;
}

// Probes the autoconfig area 'configSpace' (ZORRO_BUS_2: $E80000, ZORRO_BUS_3:
// $FF000000) for the presence of an expansion board. Returns true if a board was
// found and false otherwise. 'cfg' must be cleared by the caller and contains
// information about the board that was found. The contents of 'cfg' is undefined
// if no board was found. Note that a Zorro III board may show up in the Zorro II
// config space. 'cfg->bus' is the type of the board and not the config space.
// NOTE: We do not check whether cards actually return 0 for auto config locations
// for which they are supposed to return 0 according to the spec because at least
// some cards do in fact return non-zero values. Eg Commodore A2091 SCSI card.
static bool z_read_config_space(zorro_conf_t* _Nonnull cfg, uint8_t configSpace)
{
    const bool isZorro3 = (configSpace == ZORRO_BUS_3);
    register uint8_t* pAutoConfigBase = (isZorro3) ? ZORRO_3_CONFIG_BASE : ZORRO_2_CONFIG_BASE;
    zorro_rom_t rom;
    
    // See: http://amigadev.elowar.com/read/ADCD_2.1/Hardware_Manual_guide/node02C7.html
    // See: http://amigadev.elowar.com/read/ADCD_2.1/Hardware_Manual_guide/node02C8.html

    // Type
    rom.type = z_read(pAutoConfigBase + 0x00, false, isZorro3);
    if (!z_is_board_type(rom.type)) {
        return false;
    }


    // Product and flags
    rom.product = z_read(pAutoConfigBase + 0x04, true, isZorro3);
    rom.flags = z_read(pAutoConfigBase + 0x08, true, isZorro3);


    // Manufacturer
    const uint8_t manuHigh = z_read(pAutoConfigBase + 0x10, true, isZorro3);
    const uint8_t manuLow = z_read(pAutoConfigBase + 0x14, true, isZorro3);
    
    rom.manufacturer = (manuHigh << 8) | manuLow;
    
    
    // Serial number
    const uint8_t sernum3 = z_read(pAutoConfigBase + 0x18, true, isZorro3);
    const uint8_t sernum2 = z_read(pAutoConfigBase + 0x1c, true, isZorro3);
    const uint8_t sernum1 = z_read(pAutoConfigBase + 0x20, true, isZorro3);
    const uint8_t sernum0 = z_read(pAutoConfigBase + 0x24, true, isZorro3);
    
    rom.serialNumber = (sernum3 << 24) | (sernum2 << 16) | (sernum1 << 8) | sernum0;
    
    
    // 0x28 & 0x2c -> optional ROM vector
    
    return z_decode_rom(cfg, &rom);
}

static void z2_shutup(void)
{
    volatile uint8_t* pNybble1 = ((uint8_t*)(ZORRO_2_CONFIG_BASE + 0x4c));
    volatile uint8_t* pNybble0 = ((uint8_t*)(ZORRO_2_CONFIG_BASE + 0x4e));
    
    pNybble0[0] = 0;
    pNybble1[0] = 0;
}

static void z3_shutup(void)
{
    volatile uint8_t* pAddr = ((uint8_t*)(ZORRO_3_CONFIG_BASE + 0x4c));
    
    pAddr[0] = 0;
}

// Tells the board which is currently visible in the auto config space
// 'configSpace' to shut up. This causes the bus to make the next board in the
// chain available for configuration. The shut up board will enter idle state
// until the next system reset.
static void z_shutup(uint8_t configSpace)
{
    if (configSpace == ZORRO_BUS_3) {
        z3_shutup();
    } else {
        z2_shutup();
    }
}

// Assigns 'addr' to the board in the Zorro II config space. This works for
// Zorro II boards and Zorro III boards that show up in the Zorro II config
// space. Nybble-wide registers take their value from the upper nybble of the
// byte that is written, byte-wide registers (Zorro III board) take the whole
// byte. The write to register 48 configures the board.
// See Amiga Hardware Reference Manual, Appendix K, registers 44 and 48.
static void z2_assign_base_address(uint8_t* _Nullable addr)
{
    const uint32_t a = (uint32_t)addr;
    const uint8_t a31_24 = (uint8_t)(a >> 24);
    const uint8_t a23_16 = (uint8_t)(a >> 16);

    *((volatile uint8_t*)(ZORRO_2_CONFIG_BASE + 0x46)) = (uint8_t)(a31_24 << 4);   // A27-A24 (nybble)
    *((volatile uint8_t*)(ZORRO_2_CONFIG_BASE + 0x44)) = a31_24;                   // A31-A28 (nybble), A31-A24 (byte)
    *((volatile uint8_t*)(ZORRO_2_CONFIG_BASE + 0x4a)) = (uint8_t)(a23_16 << 4);   // A19-A16 (nybble)
    *((volatile uint8_t*)(ZORRO_2_CONFIG_BASE + 0x48)) = a23_16;                   // A23-A20 (nybble), A23-A16 (byte)
}

static void z3_assign_base_address(uint8_t* _Nullable addr)
{
    uint16_t top16 = ((unsigned int) addr) >> 16;
    
    volatile uint8_t* pByte1 = ((uint8_t*)(ZORRO_3_CONFIG_BASE + 0x44));
    volatile uint8_t* pByte0  = ((uint8_t*)(ZORRO_3_CONFIG_BASE + 0x48));
    uint8_t byte1 = (top16 >> 8) & 0x00ff;
    uint8_t byte0  = (top16 >> 0) & 0x00ff;
    
    pByte0[0] = byte0;
    pByte1[0] = byte1;
}

// Assigns the given address as the base address to the board currently visible
// in the auto config space 'configSpace'. This moves the board to the new
// address and the next board becomes visible in auto config space.
static void z_assign_base_address(uint8_t* _Nullable addr, uint8_t configSpace)
{
    if (configSpace == ZORRO_BUS_3) {
        z3_assign_base_address(addr);
    } else {
        z2_assign_base_address(addr);
    }
}

static uint8_t* _Nonnull z2_align_board_address(uint8_t* _Nonnull base_ptr, unsigned int board_size, bool isMemorySpace)
{
    if (isMemorySpace && board_size == SIZE_MB(8)) {
        // Can fit one board
        return (base_ptr == ZORRO_2_MEMORY_LOW) ? ZORRO_2_MEMORY_LOW : ZORRO_2_MEMORY_HIGH;
    } else if (isMemorySpace && board_size == SIZE_MB(4)) {
        // Can fit up to two boards
        if (base_ptr == ZORRO_2_MEMORY_LOW) {
            return ZORRO_2_MEMORY_LOW;
        } else if (base_ptr <= ZORRO_2_MEMORY_LOW + SIZE_MB(2)) {
            return ZORRO_2_MEMORY_LOW + SIZE_MB(2);
        } else if (base_ptr <= ZORRO_2_MEMORY_LOW + SIZE_MB(4)) {
            return ZORRO_2_MEMORY_LOW + SIZE_MB(4);
        } else {
            return ZORRO_2_MEMORY_HIGH;
        }
    } else {
        return __Ceil_Ptr_PowerOf2(base_ptr, board_size);
    }
}

static uint8_t* _Nullable z_calc_base_address_for_board_in_range(const zorro_conf_t* _Nonnull cfg, const zorro_bus_t* _Nonnull bus, uint8_t* board_space_base_addr, uint8_t* board_space_top_addr)
{
    const bool isMemorySpace = (board_space_base_addr == ZORRO_2_MEMORY_LOW);
    const bool isZorro3Board = cfg->bus == ZORRO_BUS_3;
    const size_t board_size = cfg->physicalSize;
    uint8_t* proposed_addr = board_space_base_addr;

    // Find the lowest address in the range where the board fits without
    // overlapping any board that we've already placed. Boards are aligned on
    // their natural boundaries (except for the special cases of the Zorro II
    // memory space). Note that the board type (RAM vs I/O) doesn't matter here:
    // Zorro III RAM and I/O boards share the same address space and a Zorro II
    // I/O board may be placed in the Zorro II memory space.
    for (;;) {
        uint8_t* board_base_addr;

        if (isZorro3Board) {
            board_base_addr = __Ceil_Ptr_PowerOf2(proposed_addr, board_size);
        } else {
            board_base_addr = z2_align_board_address(proposed_addr, board_size, isMemorySpace);
        }

        if (board_base_addr < proposed_addr
            || board_base_addr >= board_space_top_addr
            || (size_t)(board_space_top_addr - board_base_addr) < board_size) {
            return NULL;
        }


        // Check whether the candidate range overlaps a board that we've already placed
        uint8_t* board_top_addr = board_base_addr + board_size;
        const zorro_conf_t* pOverlappingBoard = NULL;

        for (size_t i = 0; i < bus->count; i++) {
            const zorro_conf_t* cp = &bus->conf[i];

            if (cp->start < board_top_addr && cp->start + cp->physicalSize > board_base_addr) {
                pOverlappingBoard = cp;
                break;
            }
        }

        if (pOverlappingBoard == NULL) {
            return board_base_addr;
        }


        // Try again just above the overlapping board. This always moves up, so
        // the loop ends
        proposed_addr = pOverlappingBoard->start + pOverlappingBoard->physicalSize;
    }
}

static uint8_t* _Nullable z_calc_base_address_for_board(const zorro_conf_t* _Nonnull cfg, const zorro_bus_t* _Nonnull bus)
{
    uint8_t* board_base_addr = NULL;

    if (cfg->bus == ZORRO_BUS_3) {
        board_base_addr = z_calc_base_address_for_board_in_range(cfg, bus, ZORRO_3_EXPANSION_LOW, ZORRO_3_EXPANSION_HIGH);
    } else {
        // er_Flags bit 7 asks for the 8MB memory space. A board that gets linked
        // into the free memory pool goes there too. Everything else goes into
        // the I/O space if it fits and into the memory space otherwise.
        // See Amiga Hardware Reference Manual, Appendix K, register 08.
        const bool wantsMemorySpace = (cfg->flags & ZORRO_FLAG_MEMSPACE) != 0 || cfg->type == ZORRO_TYPE_RAM;

        if (!wantsMemorySpace) {
            board_base_addr = z_calc_base_address_for_board_in_range(cfg, bus, ZORRO_2_IO_LOW, ZORRO_2_IO_HIGH);
            if (board_base_addr == NULL && ramsey_version() > 0) {
                // Zorro 3 based machines support an extra Zorro 2 I/O address range
                board_base_addr = z_calc_base_address_for_board_in_range(cfg, bus, ZORRO_2_EXTRA_IO_LOW, ZORRO_2_EXTRA_IO_HIGH);
            }
        }
        if (board_base_addr == NULL) {
            board_base_addr = z_calc_base_address_for_board_in_range(cfg, bus, ZORRO_2_MEMORY_LOW, ZORRO_2_MEMORY_HIGH);
        }
    }

    return board_base_addr;
}

// Returns true if 'p' is an alias of 'ref' (the board decodes fewer address
// lines than its size suggests and the memory wraps around). 'ref' must be the
// first location that we tested and it receives its marker when it is passed
// as 'p'.
static bool z_mem_is_alias(uint8_t* _Nonnull p, uint8_t* _Nonnull ref)
{
    volatile uint32_t* vp = (volatile uint32_t*)p;
    volatile uint32_t* vref = (volatile uint32_t*)ref;

    *vp = (uint32_t)p;
    return (p != ref && *vref != (uint32_t)ref);
}

// Dynamically determines the size of the given memory expansion board. The
// memory is sized in 512K increments and grows from the base address upward.
// Memory wraps are detected.
// See Amiga Hardware Reference Manual, Appendix K, register 08.
static size_t z3_auto_size_memory_board(const zorro_conf_t* _Nonnull cfg)
{
    uint8_t* pLower = cfg->start;
    uint8_t* pUpper = cfg->start + cfg->physicalSize;
    uint8_t* p = pLower;

    while (p < pUpper) {
        if (cpu_verify_ram_4b(p) != 0 || z_mem_is_alias(p, pLower)) {
            break;
        }

        p = ((size_t)(pUpper - p) > SIZE_KB(512)) ? p + SIZE_KB(512) : pUpper;
    }

    return p - pLower;
}



static zorro_bus_t* _Nullable _auto_config_bus(void)
{
    zorro_bus_t* bus;
    const bool isZorro3 = ramsey_version() > 0;

    if (kalloc_cleared(sizeof(zorro_bus_t), (void**)&bus) != EOK) {
        return NULL;
    }


    // A board that ignores the shut up command stays visible in the config space
    // and we would find it again and again. Limit the number of probes so that
    // such a board can't hang the boot.
    for (int probe = 0; probe < ZORRO_MAX_PROBE_COUNT; probe++) {
        zorro_conf_t cfg;
        uint8_t configSpace = ZORRO_BUS_2;

        // Look for the next board in the Zorro II config space first and then
        // in the Zorro III config space. A Zorro III board may show up in either
        // and it has to be configured through the space it showed up in.
        memset(&cfg, 0, sizeof(cfg));
        if (!z_read_config_space(&cfg, ZORRO_BUS_2)) {
            if (!isZorro3) {
                break;
            }

            memset(&cfg, 0, sizeof(cfg));
            if (!z_read_config_space(&cfg, ZORRO_BUS_3)) {
                break;
            }
            configSpace = ZORRO_BUS_3;
        }

        // calculate the base address for RAM or I/O. Growing bottom to top
        uint8_t* board_base_addr = (bus->count < ZORRO_MAX_SLOT_COUNT) ? z_calc_base_address_for_board(&cfg, bus) : NULL;


        // check whether we still got enough space left to map the board and room
        // in our table. If not then shut the board up and move on to the next one.
        if (board_base_addr == NULL) {
            // Have to stop looking for more boards if we can't shut this one up
            // because this means that we can't make the next board visible in the
            // config area...
            if ((cfg.flags & ZORRO_FLAG_CANT_SHUTUP) == 0) {
                z_shutup(configSpace);
                continue;
            } else {
                break;
            }
        }


        // assign the start address to the board and update our board address vars
        z_assign_base_address(board_base_addr, configSpace);


        // update the board config
        cfg.start = board_base_addr;
        cfg.slot = (int8_t)bus->count;


        // if RAM and logical_size == 0, auto-size the board
        if (cfg.logicalSize == 0) {
            if (cfg.type == ZORRO_TYPE_RAM) {
                cfg.logicalSize = z3_auto_size_memory_board(&cfg);
            } else {
                // This is really a hardware bug. Auto sizing for I/O boards makes no
                // sense 'cause there's no safe way to read / write registers blindly.
                cfg.logicalSize = cfg.physicalSize;
            }
        }


        // add the board to our bus list
        bus->conf[bus->count++] = cfg;
    }

    return bus;
}
#else
// Returns the size of the memory on a board that wants to be sized by the system.
// Kickstart has already done this. It may have merged the memory of adjacent boards
// into a single region. Returns 0 if Kickstart didn't find memory on the board.
static size_t z_get_kickstart_memory_size(const zorro_conf_t* _Nonnull cfg)
{
    for (size_t i = 0; i < g_ks_info.mem_count; i++) {
        const ks_mem_t* mp = &g_ks_info.mem[i];
        uint8_t* lower = (uint8_t*)mp->lower;
        uint8_t* upper = __Ceil_Ptr_PowerOf2((uint8_t*)mp->upper, CPU_PAGE_SIZE);

        if (lower < cfg->start + cfg->physicalSize && upper > cfg->start) {
            return __min((size_t)(upper - cfg->start), cfg->physicalSize);
        }
    }

    return 0;
}

// Kickstart has already configured the boards
static zorro_bus_t* _Nullable _auto_config_bus(void)
{
    zorro_bus_t* bus;

    if (kalloc_cleared(sizeof(zorro_bus_t), (void**)&bus) != EOK) {
        return NULL;
    }

    for (size_t i = 0; i < g_ks_info.board_count && bus->count < ZORRO_MAX_SLOT_COUNT; i++) {
        const ks_board_t* bp = &g_ks_info.board[i];
        zorro_conf_t cfg;
        zorro_rom_t rom;

        if (bp->addr == NULL || bp->size == 0 || (bp->flags & KICKSTART_BOARDF_SHUTUP) != 0) {
            continue;
        }

        rom.type = bp->rom[0];
        rom.product = bp->rom[1];
        rom.flags = bp->rom[2];
        rom.manufacturer = (bp->rom[4] << 8) | bp->rom[5];
        rom.serialNumber = ((uint32_t)bp->rom[6] << 24) | ((uint32_t)bp->rom[7] << 16) | ((uint32_t)bp->rom[8] << 8) | (uint32_t)bp->rom[9];

        memset(&cfg, 0, sizeof(cfg));
        if (!z_decode_rom(&cfg, &rom)) {
            continue;
        }

        cfg.start = bp->addr;
        cfg.slot = (int8_t)bus->count;

        // Kickstart knows best how much address space the board occupies
        if (cfg.logicalSize == cfg.physicalSize || cfg.logicalSize > bp->size) {
            cfg.logicalSize = bp->size;
        }
        cfg.physicalSize = bp->size;

        if (cfg.type == ZORRO_TYPE_RAM && (bp->flags & KICKSTART_BOARDF_BADMEMORY) != 0) {
            // ZorroDevice doesn't use the memory in this case
            cfg.logicalSize = 0;
        }
        else if (cfg.logicalSize == 0) {
            cfg.logicalSize = (cfg.type == ZORRO_TYPE_RAM) ? z_get_kickstart_memory_size(&cfg) : cfg.physicalSize;
        }

        bus->conf[bus->count++] = cfg;
    }

    return bus;
}
#endif

static void ZorroBus_ScanBus(ZorroBusRef _Nonnull self)
{
    // Auto config the Zorro bus
    zorro_bus_t* bus = _auto_config_bus();
    if (bus == NULL) {
        return;
    }


    // Create a ZorroDevice instance for each slot and start it
    for (size_t i = 0; i < bus->count; i++) {
        const zorro_conf_t* cfg = &bus->conf[i];
        ZorroDeviceRef dp;
        
        if (ZorroDevice_Create(cfg, &dp) == EOK) {
            IODriver_Launch(dp, (IODriverRef)self);
            Object_Release(dp);
        }
    }

    kfree(bus);
}

void ZorroBus_onLaunched(ZorroBusRef _Nonnull self)
{
    // Auto-config the bus. Discover as many cards as possible and ignore anything
    // that fails.
    ZorroBus_ScanBus(self);
}


bool ZorroBus_isExclusive(ZorroBusRef _Nonnull self)
{
    return false;
}


class_func_defs(ZorroBus, IODriver,
override_func_def(onLaunched, ZorroBus, IODriver)
override_func_def(isExclusive, ZorroBus, IODriver)
);
