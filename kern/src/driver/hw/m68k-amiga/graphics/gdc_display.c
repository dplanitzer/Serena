// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gdc_priv.h"
#include <hal/irq.h>
#include <kpi/process.h>

static vcpu_t _Nullable     g_display_change_vp;
static int                  g_display_change_signo;
gd_clut_rgb8_t              g_clut[CLUT_SIZE];
uint16_t                    g_clut_size;
static gd_display_mode_t    g_cur_display_mode;
static gd_display_params_t  g_cur_display_params;
const video_conf_t*         g_cur_video_config;     // belongs to the running Copper program
image_t*                    g_cur_front_buffer;
image_t* _Nullable          g_cur_back_buffer;


errno_t gdcGetClut(size_t idx, size_t count, gd_rgb32_t* _Nonnull entries)
{
    if (idx > g_clut_size || count > g_clut_size - idx) {
        return EINVAL;
    }


    // The colors of a command buffer belong together. Copy them to 'entries' first because
    // all of them are too big for the kernel stack
    gd_clut_rgb8_t* clut = (gd_clut_rgb8_t*)entries;
    const unsigned sim = irq_disable();
    for (size_t i = 0; i < count; i++) {
        clut[i] = g_clut[idx + i];
    }
    irq_restore(sim);


    for (size_t i = 0; i < count; i++) {
        const uint32_t hi = clut[i].hi;
        const uint32_t lo = (g_is_aga) ? clut[i].lo : 0;
        const uint32_t r = ((hi >> 4) & 0xf0) | ((lo >> 8) & 0x0f);
        const uint32_t g = (hi & 0xf0) | ((lo >> 4) & 0x0f);
        const uint32_t b = ((hi << 4) & 0xf0) | (lo & 0x0f);

        entries[i] = GD_RGB32_MAKE(r, g, b);
    }

    return EOK;
}

errno_t gdcGetClutInfo(gd_clut_info_t* _Nonnull info)
{
    info->entryCount = g_clut_size;
    info->redBits = (g_is_aga) ? 8 : 4;
    info->greenBits = info->redBits;
    info->blueBits = info->redBits;
    return EOK;
}

static bool _are_valid_params(const gd_display_params_t* _Nonnull params)
{
    return params->overlayPixelFormat == 0
        && params->panWidth == 0 && params->panHeight == 0
        && params->overscanWidth == 0 && params->overscanHeight == 0
        && (params->capabilities & ~(GD_CAP_DOUBLE_BUFFERED | GD_CAP_SPRITES | GD_CAP_CURSOR)) == 0;
}

static errno_t _create_framebuffer(const gd_display_mode_t* _Nonnull mode, image_t* _Nullable * _Nonnull pOutImage)
{
    const errno_t err = _gdcCreateImage(PID_KERNELD, mode->width, mode->height, mode->pixelFormat, pOutImage);

    if (err == EOK) {
        // The memory still holds whatever its previous owner has left behind. Clear it
        // before it becomes visible
        _gdcClearPixels(*pOutImage);
    }
    return err;
}

// A command buffer may still hold a reference to the image
static void _drop_framebuffer(image_t* _Nullable img)
{
    if (img) {
        _gdcConcealImage(img);
        _gdcReleaseImage(img);
    }
}

errno_t gdcDisplayMode(const gd_display_mode_t* _Nonnull mode, const gd_display_params_t* _Nullable params, int op)
{
    decl_try_err();
    image_t* front_buf = NULL;
    image_t* back_buf = NULL;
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
    if (vc == NULL || (params && !_are_valid_params(params))) {
        return ENOTSUP; //XXX ENOMATCH?
    }


    // We're done if this is just a check
    if (op == GD_CHECK) {
        return EOK;
    }


    // We can't free the current framebuffers while a process has one of them mapped
    if ((g_cur_front_buffer && _gdcIsImageMapped(g_cur_front_buffer))
        || (g_cur_back_buffer && _gdcIsImageMapped(g_cur_back_buffer))) {
        return EBUSY;
    }


    // Allocate the framebuffers
    try(_create_framebuffer(mode, &front_buf));
    if (params && (params->capabilities & GD_CAP_DOUBLE_BUFFERED) != 0) {
        try(_create_framebuffer(mode, &back_buf));
    }


    // Compile the Copper program(s) for the new framebuffers
    try(copper_prog_create(vc, front_buf, back_buf, &prog));


    // Switch to the new Copper program and wait until it is running. The old Copper
    // program holds references to the old framebuffers. So the old framebuffers stay
    // alive until the old program is retired.
    copper_switch_prog(prog);

    _drop_framebuffer(g_cur_front_buffer);
    _drop_framebuffer(g_cur_back_buffer);


    // A command buffer may have swapped the new buffers already. _gdcRetire() updates the
    // names in this case
    _gdcPublishImage(front_buf, GD_FRONT_BUFFER);
    if (back_buf) {
        _gdcPublishImage(back_buf, GD_BACK_BUFFER);
    }

    g_cur_display_mode = *mode;
    g_cur_display_params = (params) ? *params : (gd_display_params_t){0};
    g_cur_front_buffer = front_buf;
    g_cur_back_buffer = back_buf;
    _gdcRefreshCursor();


    if (g_display_change_vp) {
        vcpu_send_signal(g_display_change_vp, g_display_change_signo);
    }

    return EOK;

catch:
    _gdcReleaseImage(front_buf);
    _gdcReleaseImage(back_buf);
    return err;
}

void _gdcUpdateBufferNames(void)
{
    const copper_prog_t prog = g_copper_running_prog;

    if (g_cur_back_buffer && prog->buffer[prog->shown] != g_cur_front_buffer) {
        image_t* img = g_cur_front_buffer;

        g_cur_front_buffer = g_cur_back_buffer;
        g_cur_back_buffer = img;
        _gdcPublishImage(g_cur_front_buffer, GD_FRONT_BUFFER);
        _gdcPublishImage(g_cur_back_buffer, GD_BACK_BUFFER);
    }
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
    return (index >= 0 && _gdGetDisplayMode(index, pOutMode)) ? EOK : EINVAL;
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
    const copper_prog_t prog = g_copper_running_prog;

    if (prog == NULL) {
        return false;
    }

    // g_cur_front_buffer may not be up to date
    const image_t* fb = prog->buffer[prog->shown];

    // Keep blits from drawing on top of the message
    _gdcStopBlitter();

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

        // Takes effect on the next frame. The program can't be replaced while we are
        // doing this because we hold the gdc lock
        if (g_copper_running_prog) {
            copper_prog_set_lp_enabled(g_copper_running_prog, enabled);
        }
    }
}
