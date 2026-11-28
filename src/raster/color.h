/*
 * Colours: parsing of R colour specifications, HCL conversion.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_RASTER_COLOR_H
#define CC_RASTER_COLOR_H

#include <stdint.h>

/* Straight-alpha colour, components in [0,1], sRGB. */
typedef struct { float r, g, b, a; } cc_rgba;

typedef struct {
    const char *name;
    uint8_t r, g, b;
} cc_named_color;

#define CC_NUM_COLOR_NAMES 657
extern const cc_named_color cc_color_names[CC_NUM_COLOR_NAMES]; /* sorted by name */

/* Colour from 8-bit components. */
static inline cc_rgba cc_rgba8(int r, int g, int b, int a)
{
    cc_rgba c = { r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f };
    return c;
}

/*
 * Parses an R colour specification, as col2rgb() does:
 *   - any of R's 657 colour names, case-insensitive with spaces ignored
 *     ("red", "Dark Green", "grey50");
 *   - "transparent" or "NA": fully transparent white;
 *   - "#RGB", "#RGBA", "#RRGGBB", "#RRGGBBAA".
 * Returns 0 on success, or -1 if invalid (then *out is opaque black).
 */
int cc_color_parse(const char *spec, cc_rgba *out);

/*
 * R's hcl(h, c, l, alpha, fixup = TRUE): a polar CIE-LUV colour (D65 white)
 * converted to sRGB. Each channel is rounded to 8 bits and clamped to
 * [0, 255] exactly as R does, so results match R's hex strings. This is the
 * basis of ggplot2's default discrete palette (scales::hue_pal()).
 */
cc_rgba cc_hcl(double h, double c, double l, double alpha);

/* Formats as "#RRGGBB", or "#RRGGBBAA" when alpha < 1. `buf` needs 10 bytes. */
void cc_color_to_hex(cc_rgba c, char buf[10]);

#endif /* CC_RASTER_COLOR_H */
