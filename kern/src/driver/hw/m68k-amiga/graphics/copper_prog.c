// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "gdc_priv.h"
#include <assert.h>
#include <kern/kalloc.h>


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Compilation
////////////////////////////////////////////////////////////////////////////////

// The instructions are listed in the order in which _compile_field_prog() emits
// them
static size_t _calc_instruction_count(const video_conf_t* _Nonnull vc)
{
    const int isLace = (vc->flags & VCFLAG_LACE) != 0;
    size_t len = ((g_is_aga) ? 2 : 0)       // FMODE, BPLCON4
            + 2                             // DIWSTART, DIWSTOP
            + 2                             // DDFSTART, DDFSTOP
            + 3                             // BPLCON0, BPLCON1, BPLCON2
            + 2                             // BPL1MOD, BPL2MOD
            + 2 * PLANE_COUNT               // BPLxPT[nplanes]
            + 2 * SPRITE_COUNT              // SPRxPT
            + 1                             // DMACON
            + 1;                            // COP_END

    return (isLace) ? 2 * len : len;
}

// Calculates when the bitplane DMA starts and when it fetches for the last time in a
// scanline. In color clocks.
static void _calc_fetch_window(const video_conf_t* _Nonnull vc, uint16_t* _Nonnull pOutStart, uint16_t* _Nonnull pOutStop)
{
    uint16_t start, stop;

    if (g_is_aga) {
        // 64 bit fetch: the DMA works in units of 64 pixels. A unit starts at a multiple
        // of its own length, minus the 8 color clocks that the data needs to get to the
        // screen. The width of the display has to be a multiple of 64 pixels.
        // 64 pixels are 32 color clocks with 320, 16 with 640 and 8 with 1280 pixels per line
        const uint16_t unit = 32 >> vc->hSprScale;

        start = (((vc->hDwStart - 1) >> 1) & ~(unit - 1)) - 8;
        stop = start + ((vc->width >> 6) - 1) * unit;
    }
    else {
        // DDFSTART = low res:  DIWSTART / 2 - 8
        //            high res: DIWSTART / 2 - 4
        // DDFSTOP  = low res:  DDFSTART + 8*(nwords - 1)
        //            high res: DDFSTART + 4*(nwords - 2)
        const int isHires = (vc->flags & VCFLAG_HIRES) != 0;
        const uint16_t nVisibleWords = vc->width >> 4;

        start = (vc->hDwStart >> 1) - ((isHires) ? 4 : 8);
        stop = start + ((isHires) ? (nVisibleWords - 2) << 2 : (nVisibleWords - 1) << 3);
    }

    *pOutStart = start;
    *pOutStop = stop;
}

// Compiles the Copper program for a single field. The program is made up of the
// following sections:
//
// 1. video control registers
// 2. bitplane and sprite pointers
// 3. turn the raster DMA on and wait for the end of the frame
//
// The Copper starts executing the program at the top of the vertical blank. The
// program does not wait for a specific scanline: it takes less than two scanlines
// to execute and so all registers are set up long before the sprite DMA starts to
// fetch the sprite control words and long before the display window opens.
//
// Every program sets up the complete video state except for the colors. It does not rely
// on register values that were left behind by the program that ran before it.
//
// The color registers keep their values. They are written by the vertical blank interrupt
// handler when a color changes. A program must not write to BPLCON3 because this register
// selects the color bank for the handler.
//
// The values for the sprite pointers and the light pen bit are filled in by
// copper_prog_sync().
static copper_instr_t* _Nonnull _compile_field_prog(
    copper_instr_t* _Nonnull ip, 
    copper_locs_t* _Nullable locs,
    const video_conf_t* _Nonnull vc,
    image_t* _Nullable pFrontBuffer,
    bool isOddField)
{
    const int isHires = (vc->flags & VCFLAG_HIRES) != 0;
    const int isShres = (vc->flags & VCFLAG_SHRES) != 0;
    const int isLace = (vc->flags & VCFLAG_LACE) != 0;
    const uint16_t w = vc->width;
    copper_instr_t* orig = ip;


    //
    // 1. Video control registers
    //

    // FMODE
    // Bitplanes are fetched with 64 bits at a time. So the DMA needs only a quarter of
    // the bus cycles. Planes and modulos have to be a multiple of 8 bytes. Sprites are
    // fetched with 64 bits too. This makes them 64 pixels wide and determines the layout
    // of the sprite images. See _gdcGetMaxSpriteWidth().
    if (g_is_aga) {
        *ip++ = COP_MOVE(FMODE, FMODEF_SPAGEM | FMODEF_SPR32 | FMODEF_BPAGEM | FMODEF_BPL32);
    }


    // DIWSTART / DIWSTOP
    *ip++ = COP_MOVE(DIWSTART, ((uint16_t)vc->vDwStart << 8) | vc->hDwStart);
    *ip++ = COP_MOVE(DIWSTOP, ((uint16_t)vc->vDwStop << 8) | vc->hDwStop);


    // DDFSTART / DDFSTOP
    uint16_t ddfStart, ddfStop;
    _calc_fetch_window(vc, &ddfStart, &ddfStop);
    *ip++ = COP_MOVE(DDFSTART, ddfStart);
    *ip++ = COP_MOVE(DDFSTOP, ddfStop);


    // BPLCON0
    // AGA: the number of planes has a 4th bit in a different place
    const uint16_t bp_cnt = (pFrontBuffer) ? pFrontBuffer->planeCount : 0;
    const gd_pixfmt_t format = (pFrontBuffer) ? _gdcGetImagePixelFormat(pFrontBuffer) : GD_COLOR_INDEX1;
    uint16_t bplcon0 = BPLCON0F_COLOR | ((bp_cnt & 0x07) << 12);

    if (bp_cnt & 0x08) {
        bplcon0 |= BPLCON0F_BPU3;
    }

    if (isHires) {
        bplcon0 |= BPLCON0F_HIRES;
    }
    if (isShres) {
        bplcon0 |= BPLCON0F_SHRES;
    }
    if (isLace) {
        bplcon0 |= BPLCON0F_LACE;
    }
    if (format == GD_RGB_HAM_6 || format == GD_RGB_HAM_8) {
        bplcon0 |= BPLCON0F_HAM;
    }

    if (locs) {
        locs->bplcon0 = ip - orig;
    }
    *ip++ = COP_MOVE(BPLCON0, bplcon0);


    // BPLCONx
    // 6 planes are extra half-bright unless this is turned off. Only AGA has this many
    // real colors.
    *ip++ = COP_MOVE(BPLCON1, 0);
    *ip++ = COP_MOVE(BPLCON2, (format == GD_COLOR_INDEX6) ? 0x0024 | BPLCON2F_KILLEHB : 0x0024);
    if (g_is_aga) {
        // Sprites use the colors 16 to 31
        *ip++ = COP_MOVE(BPLCON4, 0x0011);
    }


    // BPLxMOD
    // Calculate the modulo:
    // - the whole scanline (visible + padding bytes) if interlace mode
    // - just the padding bytes (bytes per row - visible bytes) if non-interlace mode
    const uint16_t bpr = (pFrontBuffer) ? _gdcGetImageBytesPerRow(pFrontBuffer) : w >> 3;
    const uint16_t ddfMod = (isLace) ? bpr : bpr - (w >> 3);
    *ip++ = COP_MOVE(BPL1MOD, ddfMod);
    *ip++ = COP_MOVE(BPL2MOD, ddfMod);


    //
    // 2. Bitplane and sprite pointers
    //

    // BPLxPT
    if (pFrontBuffer) {
        const uint32_t firstLineByteOffset = isOddField ? 0 : ddfMod;

        if (locs) {
            locs->bplptr = ip - orig;
        }

        for (int i = 0, r = BPL_BASE; i < pFrontBuffer->planeCount; i++, r += 4) {
            const uint32_t bplpt = (uint32_t)pFrontBuffer->plane[i] + firstLineByteOffset;
        
            *ip++ = COP_MOVE(r + 0, (bplpt >> 16) & UINT16_MAX);
            *ip++ = COP_MOVE(r + 2, bplpt & UINT16_MAX);
        }
    }


    // SPRxPT
    if (locs) {
        locs->sprptr = ip - orig;
    }
    for (int i = 0, r = SPRITE_BASE; i < SPRITE_COUNT; i++, r += 4) {
        *ip++ = COP_MOVE(r + 0, 0);
        *ip++ = COP_MOVE(r + 2, 0);
    }


    //
    // 3. Turn the raster DMA on and wait for the end of the frame
    //

    // DMACON
    // The raster DMA is off when a new program runs for the first time (see
    // copper_csw()). It is turned on last to ensure that the DMA never uses stale
    // pointers or control registers.
    const uint16_t bpl_bit = (pFrontBuffer) ? DMACONF_BPLEN : 0;
    *ip++ = COP_MOVE(DMACON, DMACONF_SETCLR | bpl_bit | DMACONF_SPREN | DMACONF_DMAEN);


    // COP_END
    // Waits for a beam position that doesn't exist. The Copper restarts at the
    // beginning of the next frame.
    *ip++ = COP_END();

    return ip;
}

static void _compile(copper_prog_t _Nonnull self, const video_conf_t* _Nonnull vc, image_t* _Nonnull pFrontBuffer)
{
    const int isLace = (vc->flags & VCFLAG_LACE) != 0;
    copper_instr_t* ip = self->prog;

    self->odd_entry = ip;
    ip = _compile_field_prog(ip, &self->loc, vc, pFrontBuffer, true);

    if (isLace) {
        self->even_entry = ip;
        ip = _compile_field_prog(ip, NULL, vc, pFrontBuffer, false);
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Lifecycle
////////////////////////////////////////////////////////////////////////////////

errno_t copper_prog_create(const video_conf_t* _Nonnull vc, image_t* _Nonnull pFrontBuffer, image_t* _Nullable pBackBuffer, copper_prog_t _Nullable * _Nonnull pOutProg)
{
    decl_try_err();
    copper_prog_t prog = NULL;

    err = kalloc_cleared(sizeof(struct copper_prog), (void**)&prog);
    if (err != EOK) {
        return err;
    }

    err = kalloc_options(sizeof(copper_instr_t) * _calc_instruction_count(vc), KALLOC_OPTION_UNIFIED, (void**)&prog->prog);
    if (err != EOK) {
        kfree(prog);
        return err;
    }


    prog->state = COP_STATE_IDLE;
    prog->video_config = vc;
    prog->buffer[0] = pFrontBuffer;
    _gdcRetainImage(pFrontBuffer);
    if (pBackBuffer) {
        prog->buffer[1] = pBackBuffer;
        _gdcRetainImage(pBackBuffer);
    }
    _compile(prog, vc, pFrontBuffer);

    *pOutProg = prog;
    return EOK;
}

void copper_prog_destroy(copper_prog_t _Nullable prog)
{
    if (prog) {
        _gdcReleaseImage(prog->buffer[0]);
        _gdcReleaseImage(prog->buffer[1]);
        kfree(prog->prog);
        kfree(prog);
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Editing
////////////////////////////////////////////////////////////////////////////////

// Replaces the value of a COP_MOVE instruction with a single 16 bit write. So the Copper
// sees either the old or the new value.
#define _set_cop_value(__ip, __val) \
(((volatile uint16_t*)(__ip))[1] = (__val))


static void _set_lp_bit(copper_instr_t* _Nonnull ip, bool isEnabled)
{
    const uint16_t bplcon0 = *ip & UINT16_MAX;

    _set_cop_value(ip, (isEnabled) ? bplcon0 | BPLCON0F_LPEN : bplcon0 & ~BPLCON0F_LPEN);
}

void copper_prog_set_lp_enabled(copper_prog_t _Nonnull self, bool isEnabled)
{
    _set_lp_bit(&self->odd_entry[self->loc.bplcon0], isEnabled);
    if (self->even_entry) {
        _set_lp_bit(&self->even_entry[self->loc.bplcon0], isEnabled);
    }
}

// Changes the pair of instructions that sets a DMA pointer
static void _set_pointer(copper_instr_t* _Nonnull ip, uint32_t ptr)
{
    _set_cop_value(&ip[0], ptr >> 16);
    _set_cop_value(&ip[1], ptr & UINT16_MAX);
}

void copper_prog_set_sprptr(copper_prog_t _Nonnull self, int spridx, uint32_t ptr)
{
    const int i = self->loc.sprptr + (spridx << 1);

    _set_pointer(&self->odd_entry[i], ptr);
    if (self->even_entry) {
        _set_pointer(&self->even_entry[i], ptr);
    }
}

bool copper_prog_swap_buffers(copper_prog_t _Nonnull self)
{
    const image_t* img = self->buffer[self->shown ^ 1];

    if (img == NULL) {
        return false;
    }
    self->shown ^= 1;


    // The even field starts with the second row. The Copper may already be executing the
    // program for this field. So change the program first and then the registers
    const uint32_t evenOffset = _gdcGetImageBytesPerRow(img);
    const bool isEvenField = self->even_entry && (hw_chips->vposr & 0x8000) == 0;

    for (int p = 0, i = self->loc.bplptr; p < img->planeCount; p++, i += 2) {
        const uint32_t ptr = (uint32_t)_gdcGetImagePlane(img, p);

        _set_pointer(&self->odd_entry[i], ptr);
        if (self->even_entry) {
            _set_pointer(&self->even_entry[i], ptr + evenOffset);
        }
        hw_chips->bplpt[p] = (void*)((isEvenField) ? ptr + evenOffset : ptr);
    }

    return true;
}

void copper_prog_sync(copper_prog_t _Nonnull self)
{
    for (int i = 0; i < SPRITE_COUNT; i++) {
        copper_prog_set_sprptr(self, i, _gdcGetSpritePointer(&g_sprite[i]));
    }
    copper_prog_set_lp_enabled(self, g_light_pen_enabled);
}
