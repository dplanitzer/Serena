// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "gdc_priv.h"


#define FMT(__fmt)  (1 << (__fmt))

// OCS and ECS: up to 6 planes with 320 pixels and up to 4 planes with 640 pixels
#define HIRES_FORMATS   (FMT(GD_COLOR_INDEX3) | FMT(GD_COLOR_INDEX4))
#define LORES_FORMATS   (HIRES_FORMATS | FMT(GD_COLOR_INDEX5) | FMT(GD_RGB_HAM_6) | FMT(GD_RGB_EHB_6))

// AGA: up to 8 planes, no matter how many pixels
#define AGA_FORMATS     (LORES_FORMATS | FMT(GD_COLOR_INDEX6) | FMT(GD_COLOR_INDEX7) | FMT(GD_COLOR_INDEX8) | FMT(GD_RGB_HAM_8))

#define MAX_FORMAT      15


#define NUM_VIDEO_CONFIGS   10
static const video_conf_t g_video_conf[NUM_VIDEO_CONFIGS] = {
// NTSC 320x200 60fps
{320, 200, 60,
    0,
    DIW_NTSC_HSTART, DIW_NTSC_HSTOP, DIW_NTSC_VSTART, DIW_NTSC_VSTOP,
    DIW_NTSC_HSTART, DIW_NTSC_VSTART, 0, 0,
    LORES_FORMATS, AGA_FORMATS
},
// NTSC 640x200 60fps
{640, 200, 60,
    VCFLAG_HIRES,
    DIW_NTSC_HSTART, DIW_NTSC_HSTOP, DIW_NTSC_VSTART, DIW_NTSC_VSTOP,
    DIW_NTSC_HSTART, DIW_NTSC_VSTART, 1, 0,
    HIRES_FORMATS, AGA_FORMATS
},
// NTSC 640x400 30fps (interlaced)
{640, 400, 30,
    VCFLAG_HIRES | VCFLAG_LACE,
    DIW_NTSC_HSTART, DIW_NTSC_HSTOP, DIW_NTSC_VSTART, DIW_NTSC_VSTOP,
    DIW_NTSC_HSTART, DIW_NTSC_VSTART, 1, 1,
    HIRES_FORMATS, AGA_FORMATS
},
// NTSC 1280x200 60fps (AGA only)
{1280, 200, 60,
    VCFLAG_SHRES,
    DIW_NTSC_HSTART, DIW_NTSC_HSTOP, DIW_NTSC_VSTART, DIW_NTSC_VSTOP,
    DIW_NTSC_HSTART, DIW_NTSC_VSTART, 2, 0,
    0, AGA_FORMATS
},
// NTSC 1280x400 30fps (interlaced, AGA only)
{1280, 400, 30,
    VCFLAG_SHRES | VCFLAG_LACE,
    DIW_NTSC_HSTART, DIW_NTSC_HSTOP, DIW_NTSC_VSTART, DIW_NTSC_VSTOP,
    DIW_NTSC_HSTART, DIW_NTSC_VSTART, 2, 1,
    0, AGA_FORMATS
},
// PAL 320x256 50fps
{320, 256, 50,
    0,
    DIW_PAL_HSTART, DIW_PAL_HSTOP, DIW_PAL_VSTART, DIW_PAL_VSTOP,
    DIW_PAL_HSTART, DIW_PAL_VSTART, 0, 0,
    LORES_FORMATS, AGA_FORMATS
},
// PAL 640x256 50fps
{640, 256, 50,
    VCFLAG_HIRES,
    DIW_PAL_HSTART, DIW_PAL_HSTOP, DIW_PAL_VSTART, DIW_PAL_VSTOP,
    DIW_PAL_HSTART, DIW_PAL_VSTART, 1, 0,
    HIRES_FORMATS, AGA_FORMATS
},
// PAL 640x512 25fps (interlaced)
{640, 512, 25,
    VCFLAG_HIRES | VCFLAG_LACE,
    DIW_PAL_HSTART, DIW_PAL_HSTOP, DIW_PAL_VSTART, DIW_PAL_VSTOP,
    DIW_PAL_HSTART, DIW_PAL_VSTART, 1, 1,
    HIRES_FORMATS, AGA_FORMATS
},
// PAL 1280x256 50fps (AGA only)
{1280, 256, 50,
    VCFLAG_SHRES,
    DIW_PAL_HSTART, DIW_PAL_HSTOP, DIW_PAL_VSTART, DIW_PAL_VSTOP,
    DIW_PAL_HSTART, DIW_PAL_VSTART, 2, 0,
    0, AGA_FORMATS
},
// PAL 1280x512 25fps (interlaced, AGA only)
{1280, 512, 25,
    VCFLAG_SHRES | VCFLAG_LACE,
    DIW_PAL_HSTART, DIW_PAL_HSTOP, DIW_PAL_VSTART, DIW_PAL_VSTOP,
    DIW_PAL_HSTART, DIW_PAL_VSTART, 2, 1,
    0, AGA_FORMATS
},
};


static uint16_t _get_formats(const video_conf_t* _Nonnull vc)
{
    if (g_is_aga) {
        return vc->agaFormats;
    }
    else {
        return vc->formats;
    }
}

bool _gdGetDisplayMode(int index, gd_display_mode_t* _Nonnull pOutMode)
{
    for (int i = 0; i < NUM_VIDEO_CONFIGS; i++) {
        const video_conf_t* vc = &g_video_conf[i];
        const uint16_t formats = _get_formats(vc);

        for (int f = 0; f <= MAX_FORMAT; f++) {
            if ((formats & FMT(f)) == 0) {
                continue;
            }

            if (index == 0) {
                pOutMode->width = vc->width;
                pOutMode->height = vc->height;
                pOutMode->refreshRate = vc->refreshRate;
                pOutMode->pixelFormat = f;
                return true;
            }
            index--;
        }
    }

    return false;
}

const video_conf_t* _Nullable _gdGetMatchingVideoConfig(const gd_display_mode_t* _Nonnull mode, const gd_display_params_t* _Nonnull params)
{
    if (mode->pixelFormat < 0 || mode->pixelFormat > MAX_FORMAT) {
        return NULL;
    }

    for (int i = 0; i < NUM_VIDEO_CONFIGS; i++) {
        const video_conf_t* vc = &g_video_conf[i];

        if (vc->width == mode->width
            && vc->height == mode->height
            && vc->refreshRate == mode->refreshRate
            && (_get_formats(vc) & FMT(mode->pixelFormat)) != 0) {
            return vc;
        }
    }

    return NULL;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: gd_pixfmt_t
//

int8_t _gdGetPlaneCount(gd_pixfmt_t format)
{
    switch (format) {
        case GD_RGB_SPRITE_2:
        case GD_COLOR_INDEX1:
            return 1;

        case GD_COLOR_INDEX2:
            return 2;

        case GD_COLOR_INDEX3:
            return 3;

        case GD_COLOR_INDEX4:
            return 4;

        case GD_COLOR_INDEX5:
            return 5;

        case GD_RGB_HAM_6:
        case GD_RGB_EHB_6:
        case GD_COLOR_INDEX6:
            return 6;

        case GD_COLOR_INDEX7:
            return 7;

        case GD_RGB_HAM_8:
        case GD_COLOR_INDEX8:
            return 8;
            
        default:
            return 1;
    }
}
