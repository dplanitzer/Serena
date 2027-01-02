// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include <string.h>
#include <hal/cpu.h>
#include <hal/sys_desc.h>
#include <hal/hw/m68k-amiga/chipset.h>
#include <hal/hw/m68k-amiga/gary5719.h>
#include <hal/hw/m68k-amiga/kickstart.h>
#include <hal/hw/m68k-amiga/ramsey390541.h>
#include <kern/kernlib.h>


extern int8_t cpu_probe_fpu(void);


sys_desc_t* _Nonnull g_sys_desc;


#ifdef BOOT_FROM_ROM
// Writes a marker to the RAM location 'p' and returns true if 'p' is an alias
// of the RAM location 'ref'. This is the case if writing to 'p' changed the
// marker at 'ref'. 'ref' must be the first location that we tested in a region
// and it receives its marker when it is passed as 'p'. Note that the data cache
// is off while we size the RAM.
static bool mem_is_alias(uint8_t* _Nonnull p, uint8_t* _Nonnull ref)
{
    volatile uint32_t* vp = (volatile uint32_t*)p;
    volatile uint32_t* vref = (volatile uint32_t*)ref;

    *vp = (uint32_t)p;
    return (p != ref && *vref != (uint32_t)ref);
}

// Scans the address range [p0, p1) if p0 < p1 and the range [p1, p0) if
// p0 > p1. The scan starts at p0 and stops at the first 'stepSize' chunk that
// doesn't hold working RAM or that is an alias of the first chunk (incomplete
// address decoding). Adds a memory descriptor for the working RAM if there is
// any. Returns true if a descriptor was added and false otherwise.
static bool mem_size_region(void* _Nullable p0, void* _Nullable p1, size_t stepSize, int8_t type, mem_layout_t* _Nonnull pMemLayout)
{
    if (pMemLayout->desc_count >= MEM_DESC_CAPACITY) {
        return false;
    }

    mem_desc_t* pMemDesc = &pMemLayout->desc[pMemLayout->desc_count];
    bool okay = false;

    if (p0 < p1) {
        // Scan upwards. Every chunk [p, p + stepSize) is tested at p
        uint8_t* pLower = __Ceil_Ptr_PowerOf2((uint8_t*)p0, CPU_PAGE_SIZE);
        uint8_t* pUpper = __Floor_Ptr_PowerOf2((uint8_t*)p1, CPU_PAGE_SIZE);
        uint8_t* p = pLower;

        while (p < pUpper) {
            if (cpu_verify_ram_4b(p) != 0 || mem_is_alias(p, pLower)) {
                break;
            }

            p = ((size_t)(pUpper - p) > stepSize) ? p + stepSize : pUpper;
        }

        if (p > pLower) {
            pMemDesc->lower = pLower;
            pMemDesc->upper = p;
            pMemDesc->type = type;
            pMemLayout->desc_count++;
            okay = true;
        }
    }
    else if (p0 > p1) {
        // Scan downwards. Every chunk [q, p) is tested at q. The lowest chunk
        // may be smaller than 'stepSize'
        uint8_t* pLower = __Ceil_Ptr_PowerOf2((uint8_t*)p1, CPU_PAGE_SIZE);
        uint8_t* pUpper = __Floor_Ptr_PowerOf2((uint8_t*)p0, CPU_PAGE_SIZE);
        uint8_t* pFirst = NULL;
        uint8_t* p = pUpper;

        while (p > pLower) {
            uint8_t* q = ((size_t)(p - pLower) > stepSize) ? p - stepSize : pLower;

            if (pFirst == NULL) {
                pFirst = q;
            }
            if (cpu_verify_ram_4b(q) != 0 || mem_is_alias(q, pFirst)) {
                break;
            }

            p = q;
        }

        if (p < pUpper) {
            pMemDesc->lower = p;
            pMemDesc->upper = pUpper;
            pMemDesc->type = type;
            pMemLayout->desc_count++;
            okay = true;
        }
    }

    return okay;
}

// Invoked by the OnReset() function after the chipset has been reset. This
// function tests the motherboard RAM and figures out how much RAM is installed
// on the motherboard and which address ranges contain operating RAM chips.
static void mem_size_motherboard(sys_desc_t* pSysDesc, char* _Nullable pBootServicesMemoryTop)
{
    char* chip_ram_lower_p = pBootServicesMemoryTop;
    char* chip_ram_upper_p = pSysDesc->chipset_upper_dma_limit;

    // Forget the memory map set up in cpu_vectors_asm.s 'cause we'll build our own map here
    pSysDesc->motherboard_ram.desc_count = 0;
    
    
    // Memory map: http://amigadev.elowar.com/read/ADCD_2.1/Hardware_Manual_guide/node00D4.html
    
    // Scan chip RAM
    // 256KB chip memory (A1000)
    // 256KB chip memory (A500, A2000)
    // 512KB reserved if chipset limit < 1MB; otherwise 512KB chip memory (A2000)
    // 1MB reserved if chipset limit < 2MB; otherwise 1MB chip memory (A3000+)
    mem_size_region(chip_ram_lower_p, __min((char*)0x00200000, chip_ram_upper_p), SIZE_KB(256), MEM_TYPE_UNIFIED_MEMORY, &pSysDesc->motherboard_ram);
    
    
    // Scan expansion RAM (A500 / A2000 motherboard RAM)
    mem_size_region((char*)0x00c00000, (char*)0x00d80000, SIZE_KB(256), MEM_TYPE_MEMORY, &pSysDesc->motherboard_ram);
    
    
    // Scan 32bit (A3000 / A4000) motherboard RAM
    if (pSysDesc->chipset_ramsey_version > 0) {
        mem_size_region((char*)0x08000000, (char*)0x07000000, SIZE_MB(1), MEM_TYPE_MEMORY, &pSysDesc->motherboard_ram);
    }
}

static bool mem_check_page_burst_compat(const mem_desc_t* _Nonnull pMemDesc, bool isA3000)
{
#define PAT0 0x5ac35ac3
#define PAT1 0xac35ac35
#define PAT2 0xc35ac35a
#define PAT3 0x35ac35ac
    volatile uint32_t* p = (volatile uint32_t*)pMemDesc->lower;
    const uint32_t* pu = (const uint32_t*)pMemDesc->upper;

    while (p < pu) {
        ramsey_set_page_mode_enabled(isA3000);
        p[0] = PAT0;
        p[1] = PAT1;
        p[2] = PAT2;
        p[3] = PAT3;
        ramsey_set_page_mode_enabled(!isA3000);
        
        if (p[0] != PAT0 || p[1] != PAT1 || p[2] != PAT2 || p[3] != PAT3) {
            return false;
        }

        p = (uint32_t*)((uint8_t*)p + SIZE_MB(1));
    }

    return true;
}

// Configures the RAM controller (RAMSEY). We check whether the motherboard 32bit
// fast RAM is compatible with page and burst mode and we'll turn those modes on
// if the RAM can handle it.
static void ramsey_configure(const sys_desc_t* _Nonnull pSysDesc)
{
    // Original A3000 and later A3000+ / A4000 designs use different RAM chips on
    // the motherboard that require different page mode compatibility checking
    // code.
    bool isA3000 = true;
    switch (pSysDesc->chipset_version) {
        case AGNUS_8374_rev2:
        case AGNUS_8374_rev3:
            isA3000 = false;
            break;
    }


    for (int i = 0; i < pSysDesc->motherboard_ram.desc_count; i++) {
        const mem_desc_t* pMemDesc = &pSysDesc->motherboard_ram.desc[i];

        if (pMemDesc->lower >= (char*)0x07000000 && pMemDesc->upper <= (char*)0x08000000) {
            if (!mem_check_page_burst_compat(pMemDesc, isA3000)) {
                return;
            }
        }
    }

    
    ramsey_enable_page_burst_mode();
}

#else
// Returns true if the RAM region is located on an expansion board
static bool mem_is_on_board(const ks_mem_t* _Nonnull mp)
{
    for (size_t i = 0; i < g_ks_info.board_count; i++) {
        const ks_board_t* bp = &g_ks_info.board[i];
        const char* addr = (const char*)bp->addr;

        if (addr && mp->lower >= addr && (size_t)(mp->lower - addr) < bp->size) {
            return true;
        }
    }

    return false;
}

// Adds a RAM region to the memory layout. Keeps the regions sorted by address.
// Drops the region with the highest address if there are too many regions, so that
// the chip RAM never gets lost.
static void mem_add_region(mem_layout_t* _Nonnull pMemLayout, const mem_desc_t* _Nonnull md)
{
    size_t i = pMemLayout->desc_count;

    if (i == MEM_DESC_CAPACITY) {
        if (md->lower > pMemLayout->desc[i - 1].lower) {
            return;
        }
        i--;
    }
    else {
        pMemLayout->desc_count++;
    }

    while (i > 0 && pMemLayout->desc[i - 1].lower > md->lower) {
        pMemLayout->desc[i] = pMemLayout->desc[i - 1];
        i--;
    }
    pMemLayout->desc[i] = *md;
}

// Builds the memory layout from the memory regions that Kickstart has found. RAM on
// Zorro boards is left out because it is added by the Zorro bus driver later on.
static void mem_import_kickstart(sys_desc_t* _Nonnull pSysDesc, char* _Nullable pBootServicesMemoryTop)
{
    extern char _text;
    mem_layout_t* pMemLayout = &pSysDesc->motherboard_ram;

    pMemLayout->desc_count = 0;

    for (size_t i = 0; i < g_ks_info.mem_count; i++) {
        const ks_mem_t* mp = &g_ks_info.mem[i];
        const bool isChip = (mp->attributes & KICKSTART_MEMF_CHIP) != 0;
        mem_desc_t md = {0};

        if (mem_is_on_board(mp)) {
            continue;
        }

        if (isChip || (mp->lower >= SLOW_RAM_LOW && mp->lower < SLOW_RAM_HIGH) || (mp->lower >= MOTHERBOARD_RAM_LOW && mp->lower < MOTHERBOARD_RAM_HIGH)) {
            // Get the memory back that Exec has excluded for its own use
            md.lower = __Floor_Ptr_PowerOf2(mp->lower, KICKSTART_RAM_GRANULARITY);
            md.upper = __Ceil_Ptr_PowerOf2(mp->upper, KICKSTART_RAM_GRANULARITY);
        }
        else {
            // For example RAM on a CPU board
            md.lower = __Ceil_Ptr_PowerOf2(mp->lower, CPU_PAGE_SIZE);
            md.upper = __Floor_Ptr_PowerOf2(mp->upper, CPU_PAGE_SIZE);
        }
        md.type = (isChip) ? MEM_TYPE_UNIFIED_MEMORY : MEM_TYPE_MEMORY;

        // The boot services memory is at the bottom of chip RAM
        md.lower = __max(md.lower, pBootServicesMemoryTop);

        // The kernel is at the end of its region. See kickstart_asm.s
        if (&_text >= md.lower && &_text < md.upper) {
            md.upper = __Floor_Ptr_PowerOf2(&_text, CPU_PAGE_SIZE);
        }

        if (md.lower < md.upper) {
            mem_add_region(pMemLayout, &md);
        }
    }
}
#endif

static void gary_configure(void)
{
    hw_gary->coldstart &= ~GARY_REGF_BIT;
    hw_gary->timeout |= GARY_REGF_BIT;
}

// Initializes the system description which contains basic information about the
// platform. The system description is stored in low memory.
// \param pSysDesc the system description memory
// \param pBootServicesMemoryTop the end address of the memory used by the boot
//                               services. Range is [0...pBootServicesMemoryTop]
// \param cpu_family the detected CPU family 
void sys_desc_init(sys_desc_t* _Nonnull pSysDesc, char* _Nullable pBootServicesMemoryTop, int cpu_family)
{
    const int fpu = cpu_probe_fpu();

    pSysDesc->cpu_type = CPU_TYPE_68K;
    pSysDesc->cpu_subtype = _CPU_68K_DEF(cpu_family, fpu);


    // 68060: disable the store/load bypass before we size the RAM. Otherwise a
    // read right after a store to the same address may return the stored data
    // instead of the data in memory (68060 errata I14, I15)
    if (cpu_family == CPU_FAMILY_68060) {
        cpu060_set_pcr_bits(M68060_PCR_DSLBP);
    }

    pSysDesc->chipset_version = (int8_t)chipset_get_agnus_version();
    pSysDesc->chipset_ramsey_version = (int8_t)ramsey_version();
    pSysDesc->chipset_upper_dma_limit = chipset_get_upper_dma_limit(pSysDesc->chipset_version);
        

    // Initialize Gary. We assume that Gary is around if Ramsey is around
    if (pSysDesc->chipset_ramsey_version > 0) {
        gary_configure();
    }


#ifdef BOOT_FROM_ROM
    // Find the populated motherboard RAM regions
    mem_size_motherboard(pSysDesc, pBootServicesMemoryTop);


    // Enable burst mode if possible (note 68020 doesn't support this)
    if (pSysDesc->chipset_ramsey_version > 0 && cpu_family > CPU_FAMILY_68020) {
        ramsey_configure(pSysDesc);
    }
#else
    // Kickstart has already sized the RAM and configured Ramsey
    mem_import_kickstart(pSysDesc, pBootServicesMemoryTop);
#endif


    // Enable the instruction cache
    cpu_enable_instruction_cache(cpu_family);


    // Enable super scalar mode and branch caching on the 68060
    if (cpu_family == CPU_FAMILY_68060) {
        cpu060_set_pcr_bits(M68060_PCR_ESS);
        cpu_enable_branch_cache(1);
    }
}

// Returns the amount of physical RAM in the machine.
size_t sys_desc_getramsize(const sys_desc_t* _Nonnull self)
{
    size_t size = 0;

    for (size_t i = 0; i < self->motherboard_ram.desc_count; i++) {
        size += (self->motherboard_ram.desc[i].upper - self->motherboard_ram.desc[i].lower);
    }

    return size;
}
