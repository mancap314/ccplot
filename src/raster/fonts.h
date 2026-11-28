/*
 * Embedded fonts (Liberation Sans, SIL OFL 1.1).
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_RASTER_FONTS_H
#define CC_RASTER_FONTS_H

#include <stddef.h>

/* Font faces, numbered like R's fontface: 1 plain, 2 bold, 3 italic,
 * 4 bold italic. */
typedef enum {
    CC_FACE_PLAIN = 1,
    CC_FACE_BOLD = 2,
    CC_FACE_ITALIC = 3,
    CC_FACE_BOLD_ITALIC = 4
} cc_font_face;

/* Returns the embedded TrueType data for a face and stores its size. Any
 * other value falls back to plain. */
const unsigned char *cc_font_data(cc_font_face face, size_t *size);

#endif /* CC_RASTER_FONTS_H */
