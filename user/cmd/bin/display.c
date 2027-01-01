// SPDX-License-Identifier: MIT
//
// Copyright (c) 2027 Dietmar Planitzer
//

#include <clap.h>
#include <errno.h>
#include <flowterm.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <gd/gd.h>
#include <gd/display.h>


static const char* action = "";

CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("display [list | default | <width>x<height>[x<format>]]"),
    CLAP_PROLOG("Prints or changes the display mode."),
    CLAP_PROLOG("Formats: 1 - 8 (number of bitplanes), ham6, ham8, ehb6"),

    CLAP_POSITIONAL_STRING(&action)
);


typedef struct format_name {
    const char* _Nullable   name;
    gd_pixfmt_t             format;
} format_name_t;

static const format_name_t g_formats[] = {
    {"1", GD_COLOR_INDEX1},
    {"2", GD_COLOR_INDEX2},
    {"3", GD_COLOR_INDEX3},
    {"4", GD_COLOR_INDEX4},
    {"5", GD_COLOR_INDEX5},
    {"6", GD_COLOR_INDEX6},
    {"7", GD_COLOR_INDEX7},
    {"8", GD_COLOR_INDEX8},
    {"ham6", GD_RGB_HAM_6},
    {"ham8", GD_RGB_HAM_8},
    {"ehb6", GD_RGB_EHB_6},
    {NULL, 0}
};

static const char* _Nonnull get_format_name(gd_pixfmt_t format)
{
    for (const format_name_t* fp = g_formats; fp->name; fp++) {
        if (fp->format == format) {
            return fp->name;
        }
    }
    return "?";
}


static int print_current_mode(gd_device_t _Nonnull dev)
{
    gd_display_mode_t mode;

    if (gdGetDisplayInfo(dev, GD_DISPLAY_MODE, &mode) != 0) {
        return -1;
    }

    printf("%dx%dx%s, %d Hz\n", mode.width, mode.height, get_format_name(mode.pixelFormat), mode.refreshRate);
    return 0;
}

// Prints one line per screen size. The modes of a size follow each other in the list of the
// driver.
static int list_modes(gd_device_t _Nonnull dev)
{
    gd_display_mode_t mode;
    int width = 0, height = 0;

    for (int i = 0; gdEnumDisplayModes(dev, i, &mode); i++) {
        if (mode.width != width || mode.height != height) {
            if (i > 0) {
                putchar('\n');
            }
            printf("%dx%d, %d Hz:", mode.width, mode.height, mode.refreshRate);
            width = mode.width;
            height = mode.height;
        }
        printf(" %s", get_format_name(mode.pixelFormat));
    }

    // errno is 0 at the end of the list
    const int err = errno;
    if (width > 0) {
        putchar('\n');
    }
    errno = err;

    return (err == 0) ? 0 : -1;
}

// Parses a display mode like 640x256x3 or 640x256. Does not change the pixel format of
// 'mode' in the latter case. Returns false if the syntax isn't correct.
static bool parse_mode(const char* _Nonnull str, gd_display_mode_t* _Nonnull mode)
{
    char* ep;

    mode->width = (int)strtol(str, &ep, 10);
    if (ep == str || *ep != 'x') {
        return false;
    }

    str = ep + 1;
    mode->height = (int)strtol(str, &ep, 10);
    if (ep == str) {
        return false;
    }
    if (*ep == '\0') {
        return true;
    }
    if (*ep != 'x') {
        return false;
    }

    for (const format_name_t* fp = g_formats; fp->name; fp++) {
        if (!strcmp(ep + 1, fp->name)) {
            mode->pixelFormat = fp->format;
            return true;
        }
    }
    return false;
}

static bool has_mode(gd_device_t _Nonnull dev, const gd_display_mode_t* _Nonnull mode)
{
    gd_display_mode_t m;

    for (int i = 0; gdEnumDisplayModes(dev, i, &m); i++) {
        if (m.width == mode->width && m.height == mode->height && m.pixelFormat == mode->pixelFormat) {
            return true;
        }
    }
    return false;
}

// Switches to the display mode 'mode', or to the one that the console has started with if
// 'mode' is NULL. The console does this because the screen belongs to it. We ask it with a
// Serena specific control sequence. See user/cmd/consoled/console_priv.h.
static int switch_mode(const char* _Nonnull proc_name, gd_device_t _Nonnull dev, const gd_display_mode_t* _Nullable mode)
{
    gd_display_mode_t cur;
    int status = -1;

    ft_init(0);
    if (ft_hascap(FT_CAP_REPORT)) {
        if (mode) {
            printf("\033[=%d;%d;%dz", mode->width, mode->height, mode->pixelFormat);
        }
        else {
            fputs("\033[=z", stdout);
        }

        // The console handles one sequence after the other. So the switch is done when it
        // answers
        status = ft_status();
    }
    ft_cleanup();

    if (status < 0) {
        clap_error(proc_name, "the display mode can only be changed on the console");
        return -1;
    }
    if (mode == NULL) {
        return 0;
    }


    // There's no answer that tells whether the switch has worked
    if (gdGetDisplayInfo(dev, GD_DISPLAY_MODE, &cur) != 0) {
        clap_error(proc_name, "%s", strerror(errno));
        return -1;
    }
    if (cur.width != mode->width || cur.height != mode->height || cur.pixelFormat != mode->pixelFormat) {
        clap_error(proc_name, "unable to change the display mode");
        return -1;
    }
    return 0;
}

static int select_mode(const char* _Nonnull proc_name, gd_device_t _Nonnull dev, const char* _Nonnull str)
{
    gd_display_mode_t mode;

    // The pixel format stays the same if there is none in 'str'
    if (gdGetDisplayInfo(dev, GD_DISPLAY_MODE, &mode) != 0) {
        clap_error(proc_name, "%s", strerror(errno));
        return -1;
    }
    if (!parse_mode(str, &mode)) {
        clap_error(proc_name, "'%s' is not a display mode. Expected e.g. 640x256x3", str);
        return -1;
    }
    if (!has_mode(dev, &mode)) {
        clap_error(proc_name, "display mode %dx%dx%s is not available", mode.width, mode.height, get_format_name(mode.pixelFormat));
        return -1;
    }

    return switch_mode(proc_name, dev, &mode);
}

int main(int argc, char* argv[])
{
    int r;

    clap_parse(0, params, argc, argv);

    gd_device_t dev = gdCreateMainDevice();
    if (dev == NULL) {
        clap_error(argv[0], "%s", strerror(errno));
        return EXIT_FAILURE;
    }

    if (*action == '\0' || !strcmp(action, "list")) {
        r = (*action == '\0') ? print_current_mode(dev) : list_modes(dev);
        if (r != 0) {
            clap_error(argv[0], "%s", strerror(errno));
        }
    }
    else if (!strcmp(action, "default")) {
        r = switch_mode(argv[0], dev, NULL);
    }
    else {
        r = select_mode(argv[0], dev, action);
    }
    gdDestroyDevice(dev);

    return (r == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
