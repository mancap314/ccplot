/*
 * Legends: ggplot2's guide_legend and guide_colourbar.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_LAYOUT_LEGEND_H
#define CC_LAYOUT_LEGEND_H

#include "geom/geom.h"
#include "grammar/build.h"
#include "layout/gtable.h"

#define CC_LEGEND_MAX_KEYS 64
#define CC_LEGEND_MAX 8

typedef struct {
    int colourbar;                       /* continuous colour/fill: a bar */
    char title[CC_LABEL_MAX];
    int has[CC_NP_COUNT];                /* aesthetics this legend shows */
    int nkeys;
    char label[CC_LEGEND_MAX_KEYS][CC_LABEL_MAX];
    int level[CC_LEGEND_MAX_KEYS];       /* discrete: the scale level of each key */
    /* per-key values of the shown aesthetics */
    cc_rgba colour[CC_LEGEND_MAX_KEYS], fill[CC_LEGEND_MAX_KEYS];
    double size[CC_LEGEND_MAX_KEYS], alpha[CC_LEGEND_MAX_KEYS];
    double shape[CC_LEGEND_MAX_KEYS], linewidth[CC_LEGEND_MAX_KEYS];
    const char *linetype[CC_LEGEND_MAX_KEYS];
    /* colour bar: break positions as fractions of the bar */
    int bar_np;
    double bar_frac[CC_LEGEND_MAX_KEYS];
    int steps;                           /* coloursteps: equal blocks, one per bin */
    int reverse;                         /* colour bar drawn reversed */
    double nrow, ncol;                   /* key grid; NA: the default */
    int byrow;
    double order;                        /* guide order; NA or 0: unordered */
    int discrete;                        /* keys are levels of a discrete scale */
} cc_legend;

/*
 * Builds the legends of a built plot: one per non-position scale used by a
 * layer with show.legend not FALSE, titled by labs() or the mapping.
 * Legends with the same title and labels are merged (e.g. colour and shape
 * both mapped to one variable). Returns the number of legends.
 */
int cc_legends_build(const cc_plot_impl *p, const cc_built *b, cc_legend *out, int max);

/* Sorts legends by their guide's order (unordered ones last, stable). */
void cc_legends_order(cc_legend *lg, int n);

/* Size in px of one legend; horizontal = 1 for top/bottom legends. */
cc_size cc_legend_measure(cc_fontset *fs, const cc_theme *t, const cc_plot_impl *p,
                          const cc_built *b, const cc_legend *lg, double dpi, int horizontal);

/* Draws a legend into box (its measured size). */
void cc_legend_draw(const cc_draw_ctx *ctx, const cc_theme *t, const cc_plot_impl *p,
                    const cc_built *b, const cc_legend *lg, cc_box box, int horizontal);

#endif /* CC_LAYOUT_LEGEND_H */
