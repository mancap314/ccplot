/*
 * ColorBrewer palettes (RColorBrewer::brewer.pal() as scales::pal_brewer()
 * uses it).
 * SPDX-License-Identifier: MIT
 */
#include "scale/palettes.h"

#include <stdlib.h>
#include <string.h>

#include "scale/brewer_table.inc"

#define NBREWER ((int)(sizeof BREWER / sizeof *BREWER))

/* scales::pal_name(): a palette name, or a 1-based index within the type
 * ("seq", "div", "qual"). NULL if unknown. */
const char *cy_brewer_name(const char *palette, const char *type)
{
    if (!type) type = "seq";
    if (!palette) palette = "1";
    char *end;
    long idx = strtol(palette, &end, 10);
    if (end != palette && *end == '\0') {
        const char *last = NULL;
        long k = 0;
        for (int i = 0; i < NBREWER; i++) {
            if (strcmp(BREWER[i].type, type) != 0) continue;
            if (last && strcmp(last, BREWER[i].name) == 0) continue;
            last = BREWER[i].name;
            if (++k == idx) return last;
        }
        return NULL;
    }
    for (int i = 0; i < NBREWER; i++)
        if (strcmp(BREWER[i].name, palette) == 0) return BREWER[i].name;
    return NULL;
}

/* The colours of brewer.pal(n, name)[seq_len(n)], reversed when direction
 * is -1: fewer than 3 take the first of the 3-colour palette, more than the
 * maximum are NA (alpha 0, returned as na). Returns n, or 0 if unknown. */
int cy_brewer_colours(const char *name, int n, int direction, cy_rgba na, cy_rgba *out)
{
    int best = -1, maxn = 0;
    for (int i = 0; i < NBREWER; i++) {
        if (strcmp(BREWER[i].name, name) != 0) continue;
        if (BREWER[i].n > maxn) maxn = BREWER[i].n;
        if (BREWER[i].n == (n < 3 ? 3 : n)) best = i;
    }
    if (maxn == 0) return 0;
    if (best < 0) /* more than the palette has: its largest list */
        for (int i = 0; i < NBREWER; i++)
            if (strcmp(BREWER[i].name, name) == 0 && BREWER[i].n == maxn) best = i;
    for (int k = 0; k < n; k++) {
        cy_rgba c = na;
        if (k < BREWER[best].n) {
            char hex[8];
            memcpy(hex, BREWER[best].hex + 7 * k, 7);
            hex[7] = '\0';
            cy_color_parse(hex, &c);
        }
        out[direction == -1 ? n - 1 - k : k] = c;
    }
    return n;
}
