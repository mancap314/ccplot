/*
 * Legends: ggplot2's guide_legend and guide_colourbar.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_LAYOUT_LEGEND_H
#define CY_LAYOUT_LEGEND_H

#include "geom/geom.h"
#include "grammar/build.h"
#include "layout/gtable.h"

#define CY_LEGEND_MAX_KEYS 64
#define CY_LEGEND_MAX 8

typedef struct {
    int colourbar;                       /* continuous colour/fill: a bar */
    char title[CY_LABEL_MAX];
    int has[CY_NP_COUNT];                /* aesthetics this legend shows */
    int nkeys;
    char label[CY_LEGEND_MAX_KEYS][CY_LABEL_MAX];
    int level[CY_LEGEND_MAX_KEYS];       /* discrete: the scale level of each key */
    /* per-key values of the shown aesthetics */
    cy_rgba colour[CY_LEGEND_MAX_KEYS], fill[CY_LEGEND_MAX_KEYS];
    double size[CY_LEGEND_MAX_KEYS], alpha[CY_LEGEND_MAX_KEYS];
    double shape[CY_LEGEND_MAX_KEYS], linewidth[CY_LEGEND_MAX_KEYS];
    const char *linetype[CY_LEGEND_MAX_KEYS];
    /* colour bar: break positions as fractions of the bar */
    int bar_np;
    double bar_frac[CY_LEGEND_MAX_KEYS];
    int steps;                           /* coloursteps: equal blocks, one per bin */
    int reverse;                         /* colour bar drawn reversed */
    double nrow, ncol;                   /* key grid; NA: the default */
    int byrow;
    double order;                        /* guide order; NA or 0: unordered */
    int discrete;                        /* keys are levels of a discrete scale */
} cy_legend;

/*
 * Builds the legends of a built plot: one per non-position scale used by a
 * layer with show.legend not FALSE, titled by labs() or the mapping.
 * Legends with the same title and labels are merged (e.g. colour and shape
 * both mapped to one variable). Returns the number of legends.
 */
int cy_legends_build(const cy_plot_impl *p, const cy_built *b, cy_legend *out, int max);

/* Sorts legends by their guide's order (unordered ones last, stable). */
void cy_legends_order(cy_legend *lg, int n);

/* Size in px of one legend; horizontal = 1 for top/bottom legends. */
cy_size cy_legend_measure(cy_fontset *fs, const cy_theme *t, const cy_plot_impl *p,
                          const cy_built *b, const cy_legend *lg, double dpi, int horizontal);

/* Draws a legend into box (its measured size). */
void cy_legend_draw(const cy_draw_ctx *ctx, const cy_theme *t, const cy_plot_impl *p,
                    const cy_built *b, const cy_legend *lg, cy_box box, int horizontal);

#endif /* CY_LAYOUT_LEGEND_H */
