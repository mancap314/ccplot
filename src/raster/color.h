/*
 * Colours: parsing of R colour specifications, HCL conversion.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_RASTER_COLOR_H
#define CY_RASTER_COLOR_H

#include <stdint.h>

/* Straight-alpha colour, components in [0,1], sRGB. */
typedef struct { float r, g, b, a; } cy_rgba;

typedef struct {
    const char *name;
    uint8_t r, g, b;
} cy_named_color;

#define CY_NUM_COLOR_NAMES 657
extern const cy_named_color cy_color_names[CY_NUM_COLOR_NAMES]; /* sorted by name */

/* Colour from 8-bit components. */
static inline cy_rgba cy_rgba8(int r, int g, int b, int a)
{
    cy_rgba c = { r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f };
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
int cy_color_parse(const char *spec, cy_rgba *out);

/*
 * R's hcl(h, c, l, alpha, fixup = TRUE): a polar CIE-LUV colour (D65 white)
 * converted to sRGB. Each channel is rounded to 8 bits and clamped to
 * [0, 255] exactly as R does, so results match R's hex strings. This is the
 * basis of ggplot2's default discrete palette (scales::hue_pal()).
 */
cy_rgba cy_hcl(double h, double c, double l, double alpha);

/* Formats as "#RRGGBB", or "#RRGGBBAA" when alpha < 1. `buf` needs 10 bytes. */
void cy_color_to_hex(cy_rgba c, char buf[10]);

#endif /* CY_RASTER_COLOR_H */
