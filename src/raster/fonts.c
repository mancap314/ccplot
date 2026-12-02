/* SPDX-License-Identifier: MIT */
#include "raster/fonts.h"

/* Defined in the build-generated fonts_data.c (tools/bin2c.c). */
extern const unsigned char cy_font_sans_regular[];
extern const size_t cy_font_sans_regular_size;
extern const unsigned char cy_font_sans_bold[];
extern const size_t cy_font_sans_bold_size;
extern const unsigned char cy_font_sans_italic[];
extern const size_t cy_font_sans_italic_size;
extern const unsigned char cy_font_sans_bold_italic[];
extern const size_t cy_font_sans_bold_italic_size;

const unsigned char *cy_font_data(cy_font_face face, size_t *size)
{
    switch (face) {
    case CY_FACE_BOLD:
        *size = cy_font_sans_bold_size;
        return cy_font_sans_bold;
    case CY_FACE_ITALIC:
        *size = cy_font_sans_italic_size;
        return cy_font_sans_italic;
    case CY_FACE_BOLD_ITALIC:
        *size = cy_font_sans_bold_italic_size;
        return cy_font_sans_bold_italic;
    case CY_FACE_PLAIN:
    default:
        *size = cy_font_sans_regular_size;
        return cy_font_sans_regular;
    }
}
