/* SPDX-License-Identifier: MIT */
#include "geom/geom.h"

#include <string.h>

const cy_geom *cy_geom_find(const char *name)
{
    const cy_geom *all[] = { &CY_GEOM_POINT, &CY_GEOM_PATH, &CY_GEOM_LINE, &CY_GEOM_COL,
                             &CY_GEOM_BAR, &CY_GEOM_HISTOGRAM, &CY_GEOM_AREA,
                             &CY_GEOM_TEXT, &CY_GEOM_HLINE, &CY_GEOM_VLINE, &CY_GEOM_ABLINE,
                             &CY_GEOM_BOXPLOT, &CY_GEOM_DENSITY, &CY_GEOM_VIOLIN,
                             &CY_GEOM_RIBBON, &CY_GEOM_SMOOTH, &CY_GEOM_ERRORBAR,
                             &CY_GEOM_LINERANGE, &CY_GEOM_POINTRANGE, &CY_GEOM_CROSSBAR,
                             &CY_GEOM_SEGMENT, &CY_GEOM_RECT, &CY_GEOM_STEP, &CY_GEOM_FREQPOLY,
                             &CY_GEOM_TILE, &CY_GEOM_RASTER, &CY_GEOM_RUG,
                             &CY_GEOM_LABEL, &CY_GEOM_CONTOUR,
                             &CY_GEOM_DENSITY_2D, &CY_GEOM_BIN_2D, &CY_GEOM_HEX,
                             &CY_GEOM_POLYGON, &CY_GEOM_SURFACE };
    for (size_t i = 0; i < sizeof all / sizeof *all; i++)
        if (name && strcmp(name, all[i]->name) == 0) return all[i];
    return NULL;
}
