//
//  copper_prog.c
//  kernel
//
//  Created by Dietmar Planitzer on 8/27/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include "gdc_priv.h"
#include <assert.h>
#include <kern/kalloc.h>


errno_t copper_prog_create(size_t instr_count, copper_prog_t _Nullable * _Nonnull pOutProg)
{
    decl_try_err();
    copper_prog_t prog = NULL;

    if (instr_count == 0) {
        return EINVAL;
    }


    // Allocate a new program if we aren't able to reuse a retired program
    err = kalloc_cleared(sizeof(struct copper_prog), (void**)&prog);
    if (err != EOK) {
        return err;
    }

    err = kalloc_options(sizeof(copper_instr_t) * instr_count, KALLOC_OPTION_UNIFIED, (void**)&prog->prog);
    if (err != EOK) {
        kfree(prog);
        return err;
    }

    
    // Prepare the program state
    prog->prog_size = instr_count;
    prog->state = COP_STATE_IDLE;
    prog->odd_entry = prog->prog;
    prog->even_entry = NULL;


    *pOutProg = prog;
    return EOK;
}

void copper_prog_destroy(copper_prog_t _Nullable prog)
{
    if (prog) {
        kfree(prog->prog);
    }
    kfree(prog);
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Compilation
////////////////////////////////////////////////////////////////////////////////

// The instructions are listed in the order in which _compile_field_prog() emits
// them
size_t calc_copper_prog_instruction_count(const video_conf_t* _Nonnull vc)
{
    const int isLace = (vc->flags & VCFLAG_LACE) != 0;
    size_t len = 2                          // DIWSTART, DIWSTOP
            + 2                             // DDFSTART, DDFSTOP
            + 3                             // BPLCON0, BPLCON1, BPLCON2
            + 2                             // BPL1MOD, BPL2MOD
            + 2 * PLANE_COUNT               // BPLxPT[nplanes]
            + 2 * SPRITE_COUNT              // SPRxPT
            + COLOR_COUNT                   // CLUT
            + 1                             // DMACON
            + 1;                            // COP_END

    return (isLace) ? 2 * len : len;
}

// Compiles the Copper program for a single field. The program is made up of the
// following sections:
//
// 1. video control registers
// 2. bitplane and sprite pointers
// 3. color palette
// 4. turn the raster DMA on and wait for the end of the frame
//
// The Copper starts executing the program at the top of the vertical blank. The
// program does not wait for a specific scanline: it takes less than two scanlines
// to execute and so all registers are set up long before the sprite DMA starts to
// fetch the sprite control words and long before the display window opens.
//
// Every program sets up the complete video state. It does not rely on register
// values that were left behind by the program that ran before it.
static copper_instr_t* _Nonnull _compile_field_prog(
    copper_instr_t* _Nonnull ip, 
    copper_locs_t* _Nullable locs,
    const video_conf_t* _Nonnull vc,
    image_t* _Nullable pFrontBuffer,
    bool isOddField)
{
    const int isHires = (vc->flags & VCFLAG_HIRES) != 0;
    const int isLace = (vc->flags & VCFLAG_LACE) != 0;
    const uint16_t w = vc->width;
    copper_instr_t* orig = ip;


    //
    // 1. Video control registers
    //

    // DIWSTART / DIWSTOP
    *ip++ = COP_MOVE(DIWSTART, ((uint16_t)vc->vDwStart << 8) | vc->hDwStart);
    *ip++ = COP_MOVE(DIWSTOP, ((uint16_t)vc->vDwStop << 8) | vc->hDwStop);


    // DDFSTART / DDFSTOP
    // DDFSTART = low res:  DIWSTART / 2 - 8
    //            high res: DIWSTART / 2 - 4
    // DDFSTOP  = low res:  DDFSTART + 8*(nwords - 1)
    //            high res: DDFSTART + 4*(nwords - 2)
    const uint16_t nVisibleWords = w >> 4;
    const uint16_t ddfStart = (vc->hDwStart >> 1) - ((isHires) ?  4 : 8);
    const uint16_t ddfStop = ddfStart + ((isHires) ? (nVisibleWords - 2) << 2 : (nVisibleWords - 1) << 3);
    *ip++ = COP_MOVE(DDFSTART, ddfStart);
    *ip++ = COP_MOVE(DDFSTOP, ddfStop);


    // BPLCON0
    const uint16_t bp_cnt = (pFrontBuffer) ? pFrontBuffer->planeCount & 0x07 : 0;
    const uint16_t lpen_bit = (g_light_pen_enabled) ? BPLCON0F_LPEN : 0;
    uint16_t bplcon0 = BPLCON0F_COLOR | lpen_bit | (bp_cnt << 12);

    if (isHires) {
        bplcon0 |= BPLCON0F_HIRES;
    }
    if (isLace) {
        bplcon0 |= BPLCON0F_LACE;
    }
    if (pFrontBuffer) {
        if (_gdcGetImagePixelFormat(pFrontBuffer) == GD_RGB_HAM_6) {
            bplcon0 |= BPLCON0F_HAM;
        }
    }

    if (locs) {
        locs->bplcon0 = ip - orig;
    }
    *ip++ = COP_MOVE(BPLCON0, bplcon0);


    // BPLCONx
    *ip++ = COP_MOVE(BPLCON1, 0);
    *ip++ = COP_MOVE(BPLCON2, 0x0024);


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
        image_t* sprpbo = (g_sprite[i].image && g_sprite[i].isVisible) ? g_sprite[i].image : NULL;
        const uint32_t sprpt = (sprpbo) ? (uint32_t)_gdcGetImagePlane(sprpbo, 0) : (uint32_t)g_null_sprite_data;

        *ip++ = COP_MOVE(r + 0, (sprpt >> 16) & UINT16_MAX);
        *ip++ = COP_MOVE(r + 2, sprpt & UINT16_MAX);
    }


    //
    // 3. Color palette
    //

    if (locs) {
        locs->clut = ip - orig;
    }
    for (int i = 0, r = COLOR_BASE; i < COLOR_COUNT; i++, r += 2) {
        *ip++ = COP_MOVE(r, g_clut[i]);
    }


    //
    // 4. Turn the raster DMA on and wait for the end of the frame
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

void copper_prog_compile(copper_prog_t _Nonnull self, const video_conf_t* _Nonnull vc, image_t* _Nullable pFrontBuffer)
{
    const int isLace = (vc->flags & VCFLAG_LACE) != 0;
    copper_instr_t* ip;
    
    self->odd_entry = self->prog;
    self->even_entry = NULL;
    
    ip = self->prog;
    ip = _compile_field_prog(ip, &self->loc, vc, pFrontBuffer, true);

    if (isLace) {
        self->even_entry = ip;
        ip = _compile_field_prog(ip, NULL, vc, pFrontBuffer, false);
    }
    
    for (int i = 0; i < SPRITE_COUNT; i++) {
        image_t* sprpbo = (g_sprite[i].image && g_sprite[i].isVisible) ? g_sprite[i].image : NULL;

        self->res.spr[i] = sprpbo;
        if (sprpbo) {
            _gdcRetainImage(sprpbo);
        }
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Editing
////////////////////////////////////////////////////////////////////////////////

void copper_prog_set_lp_enabled(copper_prog_t _Nonnull self, bool isEnabled)
{
    if (isEnabled) {
        self->odd_entry[self->loc.bplcon0] |= BPLCON0F_LPEN;
        if (self->even_entry) {
            self->even_entry[self->loc.bplcon0] |= BPLCON0F_LPEN;
        }
    }
    else {
        self->odd_entry[self->loc.bplcon0] &= ~BPLCON0F_LPEN;
        if (self->even_entry) {
            self->even_entry[self->loc.bplcon0] &= ~BPLCON0F_LPEN;
        }
    }
}

void copper_prog_clut_changed(copper_prog_t _Nonnull self, size_t startIdx, size_t count)
{
    const uint16_t l = startIdx;
    const uint16_t h = startIdx + count;
    copper_instr_t* op = &self->odd_entry[self->loc.clut + l];
    copper_instr_t* ep = (self->even_entry) ? &self->even_entry[self->loc.clut + l] : NULL;
    
    for (uint16_t i = l, r = COLOR_BASE + (l << 1); i < h; i++, r += 2) {
        *op++ = COP_MOVE(r, g_clut[i]);
        if (ep) {
            *ep++ = COP_MOVE(r, g_clut[i]);
        }
    }
}

void copper_prog_sprptr_changed(copper_prog_t _Nonnull self, int spridx, image_t* _Nullable pbo)
{
    copper_instr_t* op = &self->odd_entry[self->loc.sprptr + (spridx << 1)];
    copper_instr_t* ep = (self->even_entry) ? &self->even_entry[self->loc.sprptr + (spridx << 1)] : NULL;
    const uint32_t sprptr = (pbo) ? (uint32_t)_gdcGetImagePlane(pbo, 0) : (uint32_t)g_null_sprite_data;
    const uint16_t r = SPRITE_BASE + (spridx << 2);
    const uint16_t lp = sprptr & UINT16_MAX;
    const uint16_t hp = sprptr >> 16;

    op[0] = COP_MOVE(r + 0, hp);
    op[1] = COP_MOVE(r + 2, lp);

    if (ep) {
        ep[0] = COP_MOVE(r + 0, hp);
        ep[1] = COP_MOVE(r + 2, lp);
    }

    if (self->res.spr[spridx] != pbo) {
        if (pbo) {
            _gdcRetainImage(pbo);
        }
        
        _gdcReleaseImage(self->res.spr[spridx]);
        self->res.spr[spridx] = pbo;
    }
}
