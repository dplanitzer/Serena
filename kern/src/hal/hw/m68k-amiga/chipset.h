// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef _CHIPSET_H
#define _CHIPSET_H

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>


#define RTC_BASE            0xdc0000u
#define DIAGNOSTIC_ROM_BASE 0xf00000u
#define DIAGNOSTIC_ROM_SIZE 0x80000u
#define EXT_ROM_BASE        0xf80000u
#define EXT_ROM_SIZE        0x40000u
#define BOOT_ROM_BASE       0xfc0000u
#define BOOT_ROM_SIZE       0x40000u


//
// Amiga Chipset
//

#define hw_chips    ((volatile struct chipset*)0xdff000u)


struct chipset_aud {
    void*       lc;     // 0x0a0
    uint16_t    len;    // 0x0a4
    uint16_t    per;    // 0x0a6
    uint16_t    vol;    // 0x0a8
    uint16_t    dat;    // 0x0aa
};

struct chipset_spr {
    uint16_t    pos;    // 0x140
    uint16_t    ctl;    // 0x142
    uint16_t    data;   // 0x144
    uint16_t    datb;   // 0x146
};

struct chipset {
    uint16_t    bltddat;        // 0x000
    uint16_t    dmaconr;        // 0x002
    uint16_t    vposr;          // 0x004
    uint16_t    vhposr;         // 0x006
    uint16_t    dskdatr;        // 0x008
    uint16_t    joy0dat;        // 0x00a
    uint16_t    joy1dat;        // 0x00c
    uint16_t    clxdat;         // 0x00e
    uint16_t    adkconr;        // 0x010
    uint16_t    pot0dat;        // 0x012
    uint16_t    pot1dat;        // 0x014
    uint16_t    potinp;         // 0x016
    uint16_t    serdatr;        // 0x018
    uint16_t    dskbytr;        // 0x01a
    uint16_t    intenar;        // 0x01c
    uint16_t    intreqr;        // 0x01e
    void*       dskpt;          // 0x020
    uint16_t    dsklen;         // 0x024
    uint16_t    dskdat;         // 0x026
    uint16_t    refptr;         // 0x028
    uint16_t    vposw;          // 0x02a
    uint16_t    vhposw;         // 0x02c
    uint16_t    copcon;         // 0x02e
    uint16_t    serdat;         // 0x030
    uint16_t    serper;         // 0x032
    uint16_t    potgo;          // 0x034
    uint16_t    joytest;        // 0x036
    uint16_t    strequ;         // 0x038
    uint16_t    strvbl;         // 0x03a
    uint16_t    strhor;         // 0x03c
    uint16_t    strlong;        // 0x03e
    uint16_t    bltcon0;        // 0x040
    uint16_t    bltcon1;        // 0x042
    uint16_t    bltafwm;        // 0x044
    uint16_t    bltalwm;        // 0x046
    void*       bltcpt;         // 0x048
    void*       bltbpt;         // 0x04c
    void*       bltapt;         // 0x050
    void*       bltdpt;         // 0x054
    uint16_t    bltsize;        // 0x058
    uint16_t    bltcon0l;       // 0x05a
    uint16_t    bltsizv;        // 0x05c
    uint16_t    bltsizh;        // 0x05e
    uint16_t    bltcmod;        // 0x060
    uint16_t    bltbmod;        // 0x062
    uint16_t    bltamod;        // 0x064
    uint16_t    bltdmod;        // 0x066
    uint16_t    rsv0;           // 0x068
    uint16_t    rsv1;           // 0x06a
    uint16_t    rsv2;           // 0x06c
    uint16_t    rsv3;           // 0x06e
    uint16_t    bltcdat;        // 0x070
    uint16_t    bltbdat;        // 0x072
    uint16_t    bltadat;        // 0x074
    uint16_t    rsv4;           // 0x076
    uint16_t    sprhdat;        // 0x078
    uint16_t    bplhdat;        // 0x07a
    uint16_t    deniseid;       // 0x07c
    uint16_t    dsksync;        // 0x07e
    void*       cop1lc;         // 0x080
    void*       cop2lc;         // 0x084
    uint16_t    copjmp1;        // 0x088
    uint16_t    copjmp2;        // 0x08a
    uint16_t    copins;         // 0x08c
    uint16_t    diwstart;       // 0x08e
    uint16_t    diwstop;        // 0x090
    uint16_t    ddfstart;       // 0x092
    uint16_t    ddfstop;        // 0x094
    uint16_t    dmacon;         // 0x096
    uint16_t    clxcon;         // 0x098
    uint16_t    intena;         // 0x09a
    uint16_t    intreq;         // 0x09c
    uint16_t    adkcon;         // 0x09e
    struct chipset_aud  aud0;   // 0x0a0
    uint16_t    rsv5;           // 0x0ac
    uint16_t    rsv6;           // 0x0ae
    struct chipset_aud  aud1;   // 0x0b0
    uint16_t    rsv7;           // 0x0bc
    uint16_t    rsv8;           // 0x0be
    struct chipset_aud  aud2;   // 0x0c0
    uint16_t    rsv9;           // 0x0cc
    uint16_t    rsv10;          // 0x0ce
    struct chipset_aud  aud3;   // 0x0d0
    uint16_t    rsv17;          // 0x0dc
    uint16_t    rsv18;          // 0x0de
    void*       bplpt[8];       // 0x0e0
    uint16_t    bplcon0;        // 0x100
    uint16_t    bplcon1;        // 0x102
    uint16_t    bplcon2;        // 0x104
    uint16_t    bplcon3;        // 0x106
    uint16_t    bpl1mod;        // 0x108
    uint16_t    bpl2mod;        // 0x10a
    uint16_t    bplcon4;        // 0x10c
    uint16_t    clxcon2;        // 0x10e
    uint16_t    bpldat[8];      // 0x110
    void*       sprpt[8];       // 0x120
    struct chipset_spr  spr[8]; // 0x140
    uint16_t    color[32];      // 0x180
    uint16_t    htotal;         // 0x1c0
    uint16_t    hsstop;         // 0x1c2
    uint16_t    hbstrt;         // 0x1c4
    uint16_t    hbstop;         // 0x1c6
    uint16_t    vtotal;         // 0x1c8
    uint16_t    vsstop;         // 0x1ca
    uint16_t    vbstrt;         // 0x1cc
    uint16_t    vbstop;         // 0x1ce
    uint16_t    sprhstrt;       // 0x1d0
    uint16_t    sprhstop;       // 0x1d2
    uint16_t    bplhstrt;       // 0x1d4
    uint16_t    bplhstop;       // 0x1d6
    uint16_t    hhposw;         // 0x1d8
    uint16_t    hhposr;         // 0x1da
    uint16_t    beamcon0;       // 0x1dc
    uint16_t    hsstrt;         // 0x1de
    uint16_t    vsstrt;         // 0x1e0
    uint16_t    hcenter;        // 0x1e2
    uint16_t    diwhigh;        // 0x1e4
    uint16_t    bplhmod;        // 0x1e6
    void*       sprhpt;         // 0x1e8
    void*       bplhpt;         // 0x1ec
    uint16_t    rsv11;          // 0x1f0
    uint16_t    rsv12;          // 0x1f2
    uint16_t    rsv13;          // 0x1f4
    uint16_t    rsv14;          // 0x1f6
    uint16_t    rsv15;          // 0x1f8
    uint16_t    rsv16;          // 0x1fa
    uint16_t    fmode;          // 0x1fc
    uint16_t    noop;           // 0x1fe
};

// Fails if a register is missing. All registers after it would have the wrong address
__STATIC_ASSERT(sizeof(struct chipset) == 0x200, chipset_size);


#define AGNUS_8371      0x00    /* Also: 8361/8367 Agnus, 8370/8371 Fat Agnus */
#define AGNUS_8372_rev4 0x20    /* ECS */
#define AGNUS_8372_rev5 0x21    /* ECS */
#define AGNUS_8374_rev2 0x22    /* AGA */
#define AGNUS_8374_rev3 0x23    /* AGA */


// Chipset registers
#define VPOSR       0x004
#define VHPOSR      0x006
#define DSKDATR     0x008
#define JOY0DAT     0x00a
#define JOY1DAT     0x00c
#define CLXDAT      0x00e
#define ADKCONR     0x010
#define POT0DAT     0x012
#define POT1DAT     0x014
#define POTINP      0x016
#define SERDATR     0x018
#define DSKBYTR     0x01a

#define INTENAR     0x01c
#define INTREQR     0x01e

#define DSKPT       0x020
#define DSKPTH      0x020
#define DSKPTL      0x022
#define DSKLEN      0x024
#define DSKDAT      0x026

#define REFPTR      0x028
#define VPOSW       0x02a
#define VHPOSW      0x02c
#define COPCON      0x02e
#define SERDAT      0x030
#define SERPER      0x032
#define POTGO       0x034
#define JOYTEST     0x036
#define STREQU      0x038
#define STRVBL      0x03a
#define STRHOR      0x03c
#define STRLONG     0x03e

#define BLTCON0     0x040
#define BLTCON1     0x042
#define BLTAFWM     0x044
#define BLTALWM     0x046
#define BLTCPT      0x048
#define BLTCPTH     0x048
#define BLTCPL      0x04a
#define BLTBPT      0x04c
#define BLTBPTH     0x04c
#define BLTBPL      0x04e
#define BLTAPT      0x050
#define BLTAPTH     0x050
#define BLTAPL      0x052
#define BLTDPT      0x054
#define BLTDPTH     0x054
#define BLTDPL      0x056
#define BLTSIZE     0x058
#define BLTCON0L    0x05a
#define BLTSIZV     0x05c
#define BLTSIZH     0x05e
#define BLTCMOD     0x060
#define BLTBMOD     0x062
#define BLTAMOD     0x064
#define BLTDMOD     0x066
#define BLTCDAT     0x070
#define BLTBDAT     0x072
#define BLTADAT     0x074

#define SPRHDAT     0x078
#define BPLHDAT     0x07a
#define DENISEID    0x07c
#define DSKSYNC     0x07e

#define COP1LC      0x080
#define COP1LCH     0x080
#define COP1LCL     0x082
#define COP2LC      0x084
#define COP2LCH     0x084
#define COP2LCL     0x086
#define COPJMP1     0x088
#define COPJMP2     0x08A
#define COPINS      0x08c

#define DIWSTART    0x08e
#define DIWSTOP     0x090
#define DDFSTART    0x092
#define DDFSTOP     0x094
#define DMACON      0x096

#define CLXCON      0x098
#define INTENA      0x09a
#define INTREQ      0x09c

#define ADKCON      0x09e
#define AUD0LC      0x0a0
#define AUD0LCH     0x0a0
#define AUD0LCL     0x0a2
#define AUD0LEN     0x0a4
#define AUD0PER     0x0a6
#define AUD0VOL     0x0a8
#define AUD0DAT     0x0aa
#define AUD1LC      0x0b0
#define AUD1LCH     0x0b0
#define AUD1LCL     0x0b2
#define AUD1LEN     0x0b4
#define AUD1PER     0x0b6
#define AUD1VOL     0x0b8
#define AUD1DAT     0x0ba
#define AUD2LC      0x0c0
#define AUD2LCH     0x0c0
#define AUD2LCL     0x0c2
#define AUD2LEN     0x0c4
#define AUD2PER     0x0c6
#define AUD2VOL     0x0c8
#define AUD2DAT     0x0ca
#define AUD3LC      0x0d0
#define AUD3LCH     0x0d0
#define AUD3LCL     0x0d2
#define AUD3LEN     0x0d4
#define AUD3PER     0x0d6
#define AUD3VOL     0x0d8
#define AUD3DAT     0x0da

#define PLANE_COUNT 8
#define BPL_BASE    0x0e0
#define BPL1PT      0x0e0
#define BPL1PTH     0x0e0
#define BPL1PTL     0x0e2
#define BPL2PT      0x0e4
#define BPL2PTH     0x0e4
#define BPL2PTL     0x0e6
#define BPL3PT      0x0e8
#define BPL3PTH     0x0e8
#define BPL3PTL     0x0ea
#define BPL4PT      0x0ec
#define BPL4PTH     0x0ec
#define BPL4PTL     0x0ee
#define BPL5PT      0x0f0
#define BPL5PTH     0x0f0
#define BPL5PTL     0x0f2
#define BPL6PT      0x0f4
#define BPL6PTH     0x0f4
#define BPL6PTL     0x0f6
#define BPL7PT      0x0f8
#define BPL7PTH     0x0f8
#define BPL7PTL     0x0fa
#define BPL8PT      0x0fc
#define BPL8PTH     0x0fc
#define BPL8PTL     0x0fe

#define BPLCON0     0x100
#define BPLCON1     0x102
#define BPLCON2     0x104
#define BPLCON3     0x106
#define BPL1MOD     0x108
#define BPL2MOD     0x10a
#define BPLCON4     0x10c
#define CLXCON2     0x10e

#define BPL1DAT     0X110
#define BPL2DAT     0X112
#define BPL3DAT     0X114
#define BPL4DAT     0X116
#define BPL5DAT     0X118
#define BPL6DAT     0X11a
#define BPL7DAT     0X11c
#define BPL8DAT     0X11e

#define SPRITE_COUNT 8
#define SPRITE_BASE 0x120
#define SPR0PT      0x120
#define SPR0PTH     0x120
#define SPR0PTL     0x122
#define SPR1PT      0x124
#define SPR1PTH     0x124
#define SPR1PTL     0x126
#define SPR2PT      0x128
#define SPR2PTH     0x128
#define SPR2PTL     0x12a
#define SPR3PT      0x12c
#define SPR3PTH     0x12c
#define SPR3PTL     0x12e
#define SPR4PT      0x130
#define SPR4PTH     0x130
#define SPR4PTL     0x132
#define SPR5PT      0x134
#define SPR5PTH     0x134
#define SPR5PTL     0x136
#define SPR6PT      0x138
#define SPR6PTH     0x138
#define SPR6PTL     0x13a
#define SPR7PT      0x13c
#define SPR7PTH     0x13c
#define SPR7PTL     0x13e

#define SPR0POS     0x140
#define SPR0CTL     0x142
#define SPR0DATA    0x144
#define SPR0DATB    0x146
#define SPR1POS     0x148
#define SPR1CTL     0x14a
#define SPR1DATA    0x14c
#define SPR1DATB    0x14e
#define SPR2POS     0x150
#define SPR2CTL     0x152
#define SPR2DATA    0x154
#define SPR2DATB    0x156
#define SPR3POS     0x158
#define SPR3CTL     0x15a
#define SPR3DATA    0x15c
#define SPR3DATB    0x15e
#define SPR4POS     0x160
#define SPR4CTL     0x162
#define SPR4DATA    0x164
#define SPR4DATB    0x166
#define SPR5POS     0x168
#define SPR5CTL     0x16a
#define SPR5DATA    0x16c
#define SPR5DATB    0x16e
#define SPR6POS     0x170
#define SPR6CTL     0x172
#define SPR6DATA    0x174
#define SPR6DATB    0x176
#define SPR7POS     0x178
#define SPR7CTL     0x17a
#define SPR7DATA    0x17c
#define SPR7DATB    0x17e

#define COLOR_COUNT 32
#define COLOR_BASE  0x180
#define COLOR00     COLOR_BASE+0x00
#define COLOR01     COLOR_BASE+0x02
#define COLOR02     COLOR_BASE+0x04
#define COLOR03     COLOR_BASE+0x06
#define COLOR04     COLOR_BASE+0x08
#define COLOR05     COLOR_BASE+0x0A
#define COLOR06     COLOR_BASE+0x0C
#define COLOR07     COLOR_BASE+0x0E
#define COLOR08     COLOR_BASE+0x10
#define COLOR09     COLOR_BASE+0x12
#define COLOR10     COLOR_BASE+0x14
#define COLOR11     COLOR_BASE+0x16
#define COLOR12     COLOR_BASE+0x18
#define COLOR13     COLOR_BASE+0x1A
#define COLOR14     COLOR_BASE+0x1C
#define COLOR15     COLOR_BASE+0x1E
#define COLOR16     COLOR_BASE+0x20
#define COLOR17     COLOR_BASE+0x22
#define COLOR18     COLOR_BASE+0x24
#define COLOR19     COLOR_BASE+0x26
#define COLOR20     COLOR_BASE+0x28
#define COLOR21     COLOR_BASE+0x2A
#define COLOR22     COLOR_BASE+0x2C
#define COLOR23     COLOR_BASE+0x2E
#define COLOR24     COLOR_BASE+0x30
#define COLOR25     COLOR_BASE+0x32
#define COLOR26     COLOR_BASE+0x34
#define COLOR27     COLOR_BASE+0x36
#define COLOR28     COLOR_BASE+0x38
#define COLOR29     COLOR_BASE+0x3A
#define COLOR30     COLOR_BASE+0x3C
#define COLOR31     COLOR_BASE+0x3E

#define HTOTAL      0x1c0
#define HSSTOP      0x1c2
#define HBSTRT      0x1c4
#define HBSTOP      0x1c6
#define VTOTAL      0x1c8
#define VSSTOP      0x1ca
#define VBSTRT      0x1cc
#define VBSTOP      0x1ce
#define SPRHSTRT    0x1d0
#define SPRHSTOP    0x1d2
#define BPLHSTRT    0x1d4
#define BPLHSTOP    0x1d6
#define HHPOSW      0x1d8
#define HHPOSR      0x1da
#define BEAMCON0    0x1dc
#define HSSTRT      0x1de
#define VSSTRT      0x1e0
#define HCENTER     0x1e2
#define DIWHIGH     0x1e4
#define BPLHMOD     0x1e6
#define SPRHPT      0x1e8
#define SPRHPTH     0x1e8
#define SPRHPTL     0x1ea
#define BPLHPT      0x1ec
#define BPLHPTH     0x1ec
#define BPLHPTL     0x1ee
#define FMODE       0x1fc


#define ADKCONF_USE0V1      0x0001
#define ADKCONF_USE1V2      0x0002
#define ADKCONF_USE2V3      0x0004
#define ADKCONF_USE3VN      0x0008
#define ADKCONF_USE0P1      0x0010
#define ADKCONF_USE1P2      0x0020
#define ADKCONF_USE2P3      0x0040
#define ADKCONF_USE3PN      0x0080
#define ADKCONF_FAST        0x0100
#define ADKCONF_WORDSYNC    0x0200
#define ADKCONF_UARTBRK     0x0400
#define ADKCONF_MFMPREC     0x0400
#define ADKCONF_PRECOMP     0x6000      /* mask (13..14) */
#define ADKCONF_SETCLR      0x8000

#define AUDxVOLF_LEVEL      0x003f      /* mask (0..5) */
#define AUDxVOLF_FORCEMAX   0x0040

#define BEAMCON0F_HSYTRUE   0x0001
#define BEAMCON0F_VSYTRUE   0x0002
#define BEAMCON0F_CSYTRUE   0x0004
#define BEAMCON0F_BLANKEN   0x0008
#define BEAMCON0F_VARCSYEN  0x0010
#define BEAMCON0F_PAL       0x0020
#define BEAMCON0F_DUAL      0x0040
#define BEAMCON0F_VARBEAMEN 0x0080
#define BEAMCON0F_VARHSYEN  0x0100
#define BEAMCON0F_VARVSYEN  0x0200
#define BEAMCON0F_CSCBEN    0x0400
#define BEAMCON0F_LOLDIS    0x0800
#define BEAMCON0F_VARVBEN   0x1000
#define BEAMCON0F_LPENDIS   0x2000
#define BEAMCON0F_HARDDIS   0x4000

#define BLTCON0F_LF         0x00ff      /* mask (0..7) */
#define BLTCON0F_USED       0x0100
#define BLTCON0F_USEC       0x0200
#define BLTCON0F_USEB       0x0400
#define BLTCON0F_USEA       0x0800
#define BLTCON0F_ASH        0xf000      /* mask (12..15) */

#define BLTCON1F_LINE       0x0001
#define BLTCON1F_DESC       0x0002
#define BLTCON1F_FCI        0x0004
#define BLTCON1F_IFE        0x0008
#define BLTCON1F_EFE        0x0010
#define BLTCON1F_AUL        0x0004      /* line mode: always up or left */
#define BLTCON1F_SUL        0x0008      /* line mode: sometimes up or left */
#define BLTCON1F_SUD        0x0010      /* line mode: sometimes up or down */
#define BLTCON1F_SIGN       0x0040      /* line mode: the accumulator is negative */
#define BLTCON1F_BSH        0xf000      /* mask (12..15) */

#define BLTSIZE_WIDTH       0x003f      /* mask (0..5) */
#define BLTSIZE_HEIGHT      0xffc0      /* mask (6..15) */

#define BPLCON0F_ECSENA     0x0001
#define BPLCON0F_ERSY       0x0002
#define BPLCON0F_LACE       0x0004
#define BPLCON0F_LPEN       0x0008
#define BPLCON0F_BPU3       0x0010
#define BPLCON0F_BYPASS     0x0020
#define BPLCON0F_SHRES      0x0040
#define BPLCON0F_UHRES      0x0080
#define BPLCON0F_GAUD       0x0100
#define BPLCON0F_COLOR      0x0200
#define BPLCON0F_DPF        0x0400
#define BPLCON0F_HAM        0x0800
#define BPLCON0F_BPUx       0x7000      /* mask (12..14) */
#define BPLCON0F_HIRES      0x8000

#define BPLCON1F_PF1H       0x000f      /* mask (0..3) */
#define BPLCON1F_PF2H       0x00f0      /* mask (4..7) */

#define BPLCON2F_PF1P       0x0007      /* mask (0..2) */
#define BPLCON2F_PF2P       0x0038      /* mask (3..5) */
#define BPLCON2F_PF2PRI     0x0040
#define BPLCON2F_SOGEN      0x0080
#define BPLCON2F_RDRAM      0x0100
#define BPLCON2F_KILLEHB    0x0200
#define BPLCON2F_ZDCTEN     0x0400
#define BPLCON2F_ZDBPEN     0x0800
#define BPLCON2F_ZDBPSEL    0x7000      /* mask (12..14) */

#define BPLCON3F_BRDNTRAN   0x0010
#define BPLCON3F_BRDRBLNK   0x0020
#define BPLCON3_DEFAULT     0x0c00      /* value after a hardware reset */
#define BPLCON3F_SPRES      0x00c0      /* mask (6..7) AGA: sprite resolution */
#define BPLCON3F_LOCT       0x0200      /* AGA: write the lower 4 bits of the color components */
#define BPLCON3F_PF2OF      0x1c00      /* mask (10..12) AGA: color offset of playfield 2 */
#define BPLCON3F_BANK       0xe000      /* mask (13..15) AGA: color bank */

#define FMODEF_BPL32        0x0001      /* AGA: bitplane fetch: BPL32 -> 32 bits, BPL32 | BPAGEM -> 64 bits */
#define FMODEF_BPAGEM       0x0002
#define FMODEF_SPR32        0x0004      /* AGA: sprite fetch: SPR32 -> 32 bits, SPR32 | SPAGEM -> 64 bits */
#define FMODEF_SPAGEM       0x0008
#define FMODEF_BSCAN2       0x4000
#define FMODEF_SSCAN2       0x8000

#define CLXCONF_MVBP1       0x0001
#define CLXCONF_MVBP2       0x0002
#define CLXCONF_MVBP3       0x0004
#define CLXCONF_MVBP4       0x0008
#define CLXCONF_MVBP5       0x0010
#define CLXCONF_MVBP6       0x0020
#define CLXCONF_ENBP1       0x0040
#define CLXCONF_ENBP2       0x0080
#define CLXCONF_ENBP3       0x0100
#define CLXCONF_ENBP4       0x0200
#define CLXCONF_ENBP5       0x0400
#define CLXCONF_ENBP6       0x0800
#define CLXCONF_ENSP1       0x1000
#define CLXCONF_ENSP3       0x2000
#define CLXCONF_ENSP5       0x4000
#define CLXCONF_ENSP7       0x8000

#define CLXDATF_PF1PF2      0x0001
#define CLXDATF_PF1SPR0     0x0002
#define CLXDATF_PF1SPR2     0x0004
#define CLXDATF_PF1SPR4     0x0008
#define CLXDATF_PF1SPR6     0x0010
#define CLXDATF_PF2SPR0     0x0020
#define CLXDATF_PF2SPR2     0x0040
#define CLXDATF_PF2SPR4     0x0080
#define CLXDATF_PF2SPR6     0x0100
#define CLXDATF_SPR0SPR2    0x0200
#define CLXDATF_SPR0SPR4    0x0400
#define CLXDATF_SPR0SPR6    0x0800
#define CLXDATF_SPR2SPR4    0x1000
#define CLXDATF_SPR2SPR6    0x2000
#define CLXDATF_SPR4SPR6    0x4000

#define COPCONF_DANG        0x0002

#define DMACONF_AUDIOEN     0x000f       /* mask (0..3) */
#define DMACONF_AUD0EN      0x0001
#define DMACONF_AUD1EN      0x0002
#define DMACONF_AUD2EN      0x0004
#define DMACONF_AUD3EN      0x0008
#define DMACONF_DSKEN       0x0010
#define DMACONF_SPREN       0x0020
#define DMACONF_BLTEN       0x0040
#define DMACONF_COPEN       0x0080
#define DMACONF_BPLEN       0x0100
#define DMACONF_DMAEN       0x0200
#define DMACONF_BLTPRI      0x0400
#define DMACONF_BZERO       0x2000
#define DMACONF_BBUSY       0x4000
#define DMACONF_SETCLR      0x8000

#define INTENAF_TBE         0x0001
#define INTENAF_DSKBLK      0x0002
#define INTENAF_SOFT        0x0004
#define INTENAF_PORTS       0x0008
#define INTENAF_COPER       0x0010
#define INTENAF_VERTB       0x0020
#define INTENAF_BLIT        0x0040
#define INTENAF_AUD0        0x0080
#define INTENAF_AUD1        0x0100
#define INTENAF_AUD2        0x0200
#define INTENAF_AUD3        0x0400
#define INTENAF_RBF         0x0800
#define INTENAF_DSKSYN      0x1000
#define INTENAF_EXTER       0x2000
#define INTENAF_INTEN       0x4000
#define INTENAF_SETCLR      0x8000
    
#define INTREQF_TBE         0x0001
#define INTREQF_DSKBLK      0x0002
#define INTREQF_SOFT        0x0004
#define INTREQF_PORTS       0x0008
#define INTREQF_COPER       0x0010
#define INTREQF_VERTB       0x0020
#define INTREQF_BLIT        0x0040
#define INTREQF_AUD0        0x0080
#define INTREQF_AUD1        0x0100
#define INTREQF_AUD2        0x0200
#define INTREQF_AUD3        0x0400
#define INTREQF_RBF         0x0800
#define INTREQF_DSKSYN      0x1000
#define INTREQF_EXTER       0x2000
#define INTREQF_INTEN       0x4000
#define INTREQF_SETCLR      0x8000

#define POTGORF_START       0x0001
#define POTGORF_DATLX       0x0100
#define POTGORF_OUTLX       0x0200
#define POTGORF_DATLY       0x0400
#define POTGORF_OUTLY       0x0800
#define POTGORF_DATRX       0x1000
#define POTGORF_OUTRX       0x2000
#define POTGORF_DATRY       0x4000
#define POTGORF_OUTRY       0x8000

#define VPOSRF_LOL          0x0080
#define VPOSRF_AGNUSID      0x7f00      /* mask (8..14) */
#define VPOSRF_LOF          0x8000


// Amiga Hardware Reference, 3rd Edition, p59
#define DIW_NTSC_HSTART     0x81
#define DIW_NTSC_VSTART     0x2c
#define DIW_NTSC_HSTOP      0xc1
#define DIW_NTSC_VSTOP      0xf4

#define DIW_PAL_HSTART      0x81
#define DIW_PAL_VSTART      0x2c
#define DIW_PAL_HSTOP       0xc1
#define DIW_PAL_VSTOP       0x2c


// Amiga Hardware Reference, 3rd Edition, p79
#define MAX_NTSC_HEIGHT         241
#define MAX_NTSC_LACE_HEIGHT    483
#define MAX_PAL_HEIGHT          283
#define MAX_PAL_LACE_HEIGHT     567


// Amiga Hardware Reference, 3rd Edition, p80
#define MAX_LORES_WIDTH     368


#define MAX_SPRITE_WIDTH        16
#define MAX_AGA_SPRITE_WIDTH    64      /* AGA: with a 64 bit sprite fetch */

#define MIN_SPRITE_HEIGHT       0
#define MAX_SPRITE_HEIGHT       511

#define MIN_SPIRTE_VPOS         0
#define MAX_SPRITE_VPOS         511

#define MIN_SPRITE_HPOS         0
#define MAX_SPRITE_HPOS         511


// Stops all hardware timers and DMAs and stops all interrupts of the platform's
// motherboard chipset.
extern uint8_t chipset_get_agnus_version(void);
extern bool chipset_is_aga(void);
extern void chipset_wait_bof(void);
extern bool chipset_is_ntsc(void);
extern char* chipset_get_upper_dma_limit(int agnus_version);

#endif /* _CHIPSET_H */
