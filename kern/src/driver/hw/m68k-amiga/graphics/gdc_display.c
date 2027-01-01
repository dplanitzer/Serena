// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gdc_priv.h"
#include <kpi/process.h>

static vcpu_t _Nullable     g_display_change_vp;
static int                  g_display_change_signo;
uint16_t                    g_clut[CLUT_SIZE];
uint8_t                     g_clut_size = CLUT_SIZE;
static gd_display_mode_t    g_cur_display_mode;
static gd_display_params_t  g_cur_display_params;
const video_conf_t*         g_cur_video_config;
image_t*                    g_cur_front_buffer;


errno_t gdcClut(size_t idx, size_t count, const gd_rgb32_t* _Nonnull entries)
{
    if (idx > g_clut_size || count > g_clut_size - idx) {
        return EINVAL;
    }


    if (count > 0) {
        for (size_t i = 0; i < count; i++) {
            const gd_rgb32_t color = entries[i];
            const uint16_t r = GD_RGB32_RED(color);
            const uint16_t g = GD_RGB32_GREEN(color);
            const uint16_t b = GD_RGB32_BLUE(color);

            g_clut[idx + i] = (r >> 4 & 0x0f) << 8 | (g >> 4 & 0x0f) << 4 | (b >> 4 & 0x0f);
        }

        copper_prog_t prog = copper_get_editable_prog();

        if (prog) {
            copper_prog_clut_changed(prog, idx, count);
            copper_schedule(prog, 0);
        }
    }

    return EOK;
}

errno_t gdcGetClut(size_t idx, size_t count, gd_rgb32_t* _Nonnull entries)
{
    if (idx > g_clut_size || count > g_clut_size - idx) {
        return EINVAL;
    }


    for (size_t i = 0; i < count; i++) {
        const uint16_t color = g_clut[idx + i];
        const uint16_t r = ((color >> 8) & 0x0f) << 4;
        const uint16_t g = ((color >> 4) & 0x0f) << 4;
        const uint16_t b = (color & 0x0f) << 4;

        entries[i] = GD_RGB32_MAKE(r, g, b);
    }

    return EOK;
}

errno_t gdcGetClutInfo(gd_clut_info_t* _Nonnull info)
{
    info->entryCount = g_clut_size;
    info->redBits = 4;
    info->blueBits = 4;
    info->greenBits = 4;
    return EOK;
}

errno_t gdcDisplayMode(const gd_display_mode_t* _Nonnull mode, const gd_display_params_t* _Nullable params, int op)
{
    decl_try_err();
    image_t* front_buf;
    copper_prog_t prog = NULL;
    
    switch (op) {
        case GD_APPLY:
        case GD_CHECK:
            break;

        default:
            return EINVAL;
    }


    // Validate the display mode and parameters
    const video_conf_t* vc = _gdGetMatchingVideoConfig(mode, params);
    if (vc == NULL) {
        return ENOTSUP; //XXX ENOMATCH?
    }


    // We're done if this is just a check
    if (op == GD_CHECK) {
        return EOK;
    }


    // We can't free the current framebuffer while a process has it mapped
    if (g_cur_front_buffer && _gdcIsImageMapped(g_cur_front_buffer)) {
        return EBUSY;
    }


    // Allocate the framebuffer
    err = _gdcCreateImage(PID_KERNELD, mode->width, mode->height, mode->pixelFormat, &front_buf);
    if (err != EOK) {
        return err;
    }


    // Compile the Copper program(s) for the new framebuffer
    err = create_screen_copper_prog(vc, front_buf, &prog);
    if (err != EOK) {
        _gdcReleaseImage(front_buf);
        return err;
    }


    // Schedule the new Copper program and wait until the new program is running
    // and the previous one has been retired. It's save to deallocate the old
    // framebuffer once the old program has stopped running.
    // Note that this call automatically unschedules and retires any pending
    // Copper program.
    copper_schedule(prog, COPFLAG_WAIT_RUNNING);

    if (g_cur_front_buffer) {
        // A command buffer may still hold a reference to the image
        _gdcConcealImage(g_cur_front_buffer);
        _gdcReleaseImage(g_cur_front_buffer);
        g_cur_front_buffer = NULL;
    }
    _gdcPublishImage(front_buf, GD_FRONT_BUFFER);

    g_cur_display_mode = *mode;
    g_cur_display_params = (params) ? *params : (gd_display_params_t){0};
    g_cur_front_buffer = front_buf;
    g_cur_video_config = vc;


    if (g_display_change_vp) {
        vcpu_send_signal(g_display_change_vp, g_display_change_signo);
    }


catch:
    return err;
}

errno_t gdcGetDisplayInfo(int flavor, gd_display_info_ref _Nonnull info)
{
    switch (flavor) {
        case GD_DISPLAY_MODE: {
            gd_display_mode_t* ip = info;

            *ip = g_cur_display_mode;
            return EOK;
        }

        case GD_DISPLAY_PARAMS: {
            gd_display_params_t* ip = info;

            *ip = g_cur_display_params;
            return EOK;
        }

        default:
            return EINVAL;
    }
}

errno_t gdcEnumDisplayModes(int index, gd_display_mode_t* _Nonnull pOutMode)
{
    if (index < 0 || index >= NUM_VIDEO_CONFIGS) {
        return EINVAL;
    }

    const video_conf_t* vc = &g_video_conf[index];
    pOutMode->width = vc->width;
    pOutMode->height = vc->height;
    pOutMode->refreshRate = vc->refreshRate;
    pOutMode->pixelFormat = vc->pixelFormat;

    return EOK;
}

// Converts a video beam position to a position on the screen. The result is outside
// of the screen if the beam position is outside of the display window. 'isLongFrame'
// tells which field the beam was drawing. Matters only if the display mode is
// interlaced.
// May be called from the interrupt context. Thus it does not require that the gdc
// lock is held. The video configurations are constant.
void gdcConvertBeamToScreen(int16_t* _Nonnull x, int16_t* _Nonnull y, bool isLongFrame)
{
    const video_conf_t* vc = g_cur_video_config;

    if (vc == NULL) {
        return;
    }

    // Reverses what _calc_sprite_ctl() does. Note that the position may be negative
    *x = (*x - vc->hSprOrigin) * (1 << vc->hSprScale);
    *y = (*y - vc->vSprOrigin) * (1 << vc->vSprScale);

    if ((vc->flags & VCFLAG_LACE) != 0 && isLongFrame) {
        // long frame (odd field) is offset in Y by one
        *y += 1;
    }
}

bool gdcGetFrontBuffer(gd_image_data_t* _Nonnull pOutData, int* _Nonnull pOutWidth, int* _Nonnull pOutHeight)
{
    const image_t* fb = g_cur_front_buffer;

    if (fb == NULL) {
        return false;
    }

    _gdcGetImageData(fb, pOutData);
    *pOutWidth = _gdcGetImageWidth(fb);
    *pOutHeight = _gdcGetImageHeight(fb);
    return true;
}

void gdcSetDisplayChangeSignal(vcpu_t _Nullable vp, int signo)
{
    g_display_change_vp = vp;
    g_display_change_signo = signo;
}

void gdcSetLightPenEnabled(bool enabled)
{
    if (g_light_pen_enabled != enabled) {
        g_light_pen_enabled = enabled;

        copper_prog_t prog = copper_get_editable_prog();
        if (prog) {
            copper_prog_set_lp_enabled(prog, enabled);
            copper_schedule(prog, 0);
        }
    }
}
