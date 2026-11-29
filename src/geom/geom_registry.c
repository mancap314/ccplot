/* SPDX-License-Identifier: MIT */
#include "geom/geom.h"

#include <string.h>

const cc_geom *cc_geom_find(const char *name)
{
    const cc_geom *all[] = { &CC_GEOM_POINT, &CC_GEOM_PATH, &CC_GEOM_LINE, &CC_GEOM_COL,
                             &CC_GEOM_BAR, &CC_GEOM_HISTOGRAM, &CC_GEOM_AREA,
                             &CC_GEOM_TEXT, &CC_GEOM_HLINE, &CC_GEOM_VLINE, &CC_GEOM_ABLINE,
                             &CC_GEOM_BOXPLOT, &CC_GEOM_DENSITY, &CC_GEOM_VIOLIN,
                             &CC_GEOM_RIBBON, &CC_GEOM_SMOOTH, &CC_GEOM_ERRORBAR,
                             &CC_GEOM_LINERANGE, &CC_GEOM_POINTRANGE, &CC_GEOM_CROSSBAR,
                             &CC_GEOM_SEGMENT, &CC_GEOM_RECT, &CC_GEOM_STEP, &CC_GEOM_FREQPOLY,
                             &CC_GEOM_TILE, &CC_GEOM_RASTER, &CC_GEOM_RUG,
                             &CC_GEOM_LABEL, &CC_GEOM_CONTOUR,
                             &CC_GEOM_DENSITY_2D, &CC_GEOM_BIN_2D, &CC_GEOM_HEX };
    for (size_t i = 0; i < sizeof all / sizeof *all; i++)
        if (name && strcmp(name, all[i]->name) == 0) return all[i];
    return NULL;
}
