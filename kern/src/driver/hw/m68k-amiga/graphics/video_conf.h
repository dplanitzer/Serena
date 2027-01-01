// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _VIDEO_CONF_H
#define _VIDEO_CONF_H

#include <stdbool.h>
#include <stdint.h>
#include <kpi/gd_core.h>

#define VCFLAG_HIRES   1
#define VCFLAG_LACE    2
#define VCFLAG_SHRES   4   // 1280 pixels. Not combined with VCFLAG_HIRES

// A display geometry and the pixel formats that it supports
typedef struct video_conf {
    int16_t     width;
    int16_t     height;
    int8_t      refreshRate;
    uint8_t     flags;
    uint8_t     hDwStart;
    uint8_t     hDwStop;
    uint8_t     vDwStart;
    uint8_t     vDwStop;
    uint8_t     hSprOrigin;
    uint8_t     vSprOrigin;
    uint8_t     hSprScale;      // log2(display pixels per 320 pixel). See _gdcGetSpriteXShift()
    uint8_t     vSprScale;      // log2(display lines per sprite line)
    uint16_t    formats;        // OCS/ECS: bit N is set if the gd_pixfmt_t N is supported. 0 -> AGA only
    uint16_t    agaFormats;     // same for AGA
} video_conf_t;


// Returns the display mode with the index 'index'. Returns false if it doesn't exist.
extern bool _gdGetDisplayMode(int index, gd_display_mode_t* _Nonnull pOutMode);

// Looks up the video configuration that corresponds to the given screen
// configuration. Returns NULL if the machine doesn't support it.
extern const video_conf_t* _Nullable _gdGetMatchingVideoConfig(const gd_display_mode_t* _Nonnull mode, const gd_display_params_t* _Nonnull params);


// Returns how many planes are needed to store a pixel in the given pixel format.
// Returns 1 if the pixel format is a direct pixel format.
extern int8_t _gdGetPlaneCount(gd_pixfmt_t format);

#endif /* _VIDEO_CONF_H */
