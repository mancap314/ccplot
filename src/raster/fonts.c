/* SPDX-License-Identifier: MIT */
#include "raster/fonts.h"

/* Defined in the build-generated fonts_data.c (tools/bin2c.c). */
extern const unsigned char cc_font_sans_regular[];
extern const size_t cc_font_sans_regular_size;
extern const unsigned char cc_font_sans_bold[];
extern const size_t cc_font_sans_bold_size;
extern const unsigned char cc_font_sans_italic[];
extern const size_t cc_font_sans_italic_size;
extern const unsigned char cc_font_sans_bold_italic[];
extern const size_t cc_font_sans_bold_italic_size;

const unsigned char *cc_font_data(cc_font_face face, size_t *size)
{
    switch (face) {
    case CC_FACE_BOLD:
        *size = cc_font_sans_bold_size;
        return cc_font_sans_bold;
    case CC_FACE_ITALIC:
        *size = cc_font_sans_italic_size;
        return cc_font_sans_italic;
    case CC_FACE_BOLD_ITALIC:
        *size = cc_font_sans_bold_italic_size;
        return cc_font_sans_bold_italic;
    case CC_FACE_PLAIN:
    default:
        *size = cc_font_sans_regular_size;
        return cc_font_sans_regular;
    }
}
