/*
 * Embedded fonts (Liberation Sans, SIL OFL 1.1).
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_RASTER_FONTS_H
#define CY_RASTER_FONTS_H

#include <stddef.h>

/* Font faces, numbered like R's fontface: 1 plain, 2 bold, 3 italic,
 * 4 bold italic. */
typedef enum {
    CY_FACE_PLAIN = 1,
    CY_FACE_BOLD = 2,
    CY_FACE_ITALIC = 3,
    CY_FACE_BOLD_ITALIC = 4
} cy_font_face;

/* Returns the embedded TrueType data for a face and stores its size. Any
 * other value falls back to plain. */
const unsigned char *cy_font_data(cy_font_face face, size_t *size);

#endif /* CY_RASTER_FONTS_H */
