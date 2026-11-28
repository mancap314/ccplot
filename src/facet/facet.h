/*
 * Facets: facet_wrap and facet_grid panel layouts (ggplot2's Facet objects).
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_FACET_FACET_H
#define CC_FACET_FACET_H

#include "grammar/vec.h"
#include "scale/scale.h"

#define CC_FACET_MAX_VARS 2
#define CC_FACET_MAX_PANELS 64

typedef enum { CC_FACET_NULL = 0, CC_FACET_WRAP, CC_FACET_GRID } cc_facet_type;

/* Facet specification stored in the plot. */
typedef struct {
    cc_facet_type type;
    /* wrap: vars in rowv; grid: rows ~ cols */
    char rowv[CC_FACET_MAX_VARS][64];
    int nrowv;
    char colv[CC_FACET_MAX_VARS][64];
    int ncolv;
    int nrow, ncol;      /* wrap: requested dimensions (0 = auto) */
    int free_x, free_y;
} cc_facet_spec;

/*
 * Parses a facet formula: "~ a", "~ a + b" (wrap), "a ~ b", ". ~ b", "a ~ ."
 * (grid; '+' allowed on both sides). Returns 0, or -1 with `err` set.
 */
int cc_facet_parse(cc_facet_spec *f, cc_facet_type type, const char *formula, char *err,
                   size_t errsz);
/* Parses scales = "fixed", "free", "free_x", "free_y". */
int cc_facet_parse_scales(cc_facet_spec *f, const char *scales, char *err, size_t errsz);

/* Panel layout computed from the data. */
typedef struct {
    int npanels, nrow, ncol;
    int row[CC_FACET_MAX_PANELS], col[CC_FACET_MAX_PANELS];
    /* wrap: strip labels per panel (one per variable) */
    char label[CC_FACET_MAX_PANELS][CC_FACET_MAX_VARS][CC_LABEL_MAX];
    int nlabels;         /* wrap: number of variables (strips per panel) */
    /* grid: column strips (top) and row strips (right) */
    char col_label[CC_FACET_MAX_PANELS][CC_FACET_MAX_VARS][CC_LABEL_MAX];
    char row_label[CC_FACET_MAX_PANELS][CC_FACET_MAX_VARS][CC_LABEL_MAX];
    int ncol_labels, nrow_labels;
    /* level sets of the facet variables (row vars first, then col vars) */
    cc_scale var[2 * CC_FACET_MAX_VARS];
    int nvar;
    /* combos: level index per variable for each panel (wrap) / row / column */
    int combo[CC_FACET_MAX_PANELS][2 * CC_FACET_MAX_VARS];
} cc_facet_layout;

/*
 * Builds the layout from the data frames that contain the facet variables
 * (frames lacking a variable are skipped). One panel for CC_FACET_NULL.
 * Returns 0, or -1 with `err` set.
 */
int cc_facet_layout_build(const cc_facet_spec *f, const CcDataFrame *const *dfs, int ndf,
                          cc_facet_layout *out, char *err, size_t errsz);
void cc_facet_layout_free(cc_facet_layout *l);

/*
 * Panel of each row of `df` (length nrow): 0..npanels-1, or -1 for rows that
 * belong to no panel (NA values). Returns 1 if the frame has the facet
 * variables, 0 if it lacks them (the layer then repeats in every panel), or
 * -1 on error.
 */
int cc_facet_assign(const cc_facet_spec *f, const cc_facet_layout *l, const CcDataFrame *df,
                    int *panel, char *err, size_t errsz);

/* ggplot2's wrap_dims(): grid dimensions for n wrapped panels. */
void cc_wrap_dims(int n, int nrow, int ncol, int *out_nrow, int *out_ncol);

#endif /* CC_FACET_FACET_H */
