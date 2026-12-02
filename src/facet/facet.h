/*
 * Facets: facet_wrap and facet_grid panel layouts (ggplot2's Facet objects).
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_FACET_FACET_H
#define CY_FACET_FACET_H

#include "grammar/vec.h"
#include "scale/scale.h"

#define CY_FACET_MAX_VARS 2
#define CY_FACET_MAX_PANELS 64

typedef enum { CY_FACET_NULL = 0, CY_FACET_WRAP, CY_FACET_GRID } cy_facet_type;

/* Facet specification stored in the plot. */
typedef struct {
    cy_facet_type type;
    /* wrap: vars in rowv; grid: rows ~ cols */
    char rowv[CY_FACET_MAX_VARS][64];
    int nrowv;
    char colv[CY_FACET_MAX_VARS][64];
    int ncolv;
    int nrow, ncol;      /* wrap: requested dimensions (0 = auto) */
    int free_x, free_y;
} cy_facet_spec;

/*
 * Parses a facet formula: "~ a", "~ a + b" (wrap), "a ~ b", ". ~ b", "a ~ ."
 * (grid; '+' allowed on both sides). Returns 0, or -1 with `err` set.
 */
int cy_facet_parse(cy_facet_spec *f, cy_facet_type type, const char *formula, char *err,
                   size_t errsz);
/* Parses scales = "fixed", "free", "free_x", "free_y". */
int cy_facet_parse_scales(cy_facet_spec *f, const char *scales, char *err, size_t errsz);

/* Panel layout computed from the data. */
typedef struct {
    int npanels, nrow, ncol;
    int row[CY_FACET_MAX_PANELS], col[CY_FACET_MAX_PANELS];
    /* wrap: strip labels per panel (one per variable) */
    char label[CY_FACET_MAX_PANELS][CY_FACET_MAX_VARS][CY_LABEL_MAX];
    int nlabels;         /* wrap: number of variables (strips per panel) */
    /* grid: column strips (top) and row strips (right) */
    char col_label[CY_FACET_MAX_PANELS][CY_FACET_MAX_VARS][CY_LABEL_MAX];
    char row_label[CY_FACET_MAX_PANELS][CY_FACET_MAX_VARS][CY_LABEL_MAX];
    int ncol_labels, nrow_labels;
    /* level sets of the facet variables (row vars first, then col vars) */
    cy_scale var[2 * CY_FACET_MAX_VARS];
    int nvar;
    /* combos: level index per variable for each panel (wrap) / row / column */
    int combo[CY_FACET_MAX_PANELS][2 * CY_FACET_MAX_VARS];
} cy_facet_layout;

/*
 * Builds the layout from the data frames that contain the facet variables
 * (frames lacking a variable are skipped). One panel for CY_FACET_NULL.
 * Returns 0, or -1 with `err` set.
 */
int cy_facet_layout_build(const cy_facet_spec *f, const CyDataFrame *const *dfs, int ndf,
                          cy_facet_layout *out, char *err, size_t errsz);
void cy_facet_layout_free(cy_facet_layout *l);

/*
 * Panel of each row of `df` (length nrow): 0..npanels-1, or -1 for rows that
 * belong to no panel (NA values). Returns 1 if the frame has the facet
 * variables, 0 if it lacks them (the layer then repeats in every panel), or
 * -1 on error.
 */
int cy_facet_assign(const cy_facet_spec *f, const cy_facet_layout *l, const CyDataFrame *df,
                    int *panel, char *err, size_t errsz);

/* ggplot2's wrap_dims(): grid dimensions for n wrapped panels. */
void cy_wrap_dims(int n, int nrow, int ncol, int *out_nrow, int *out_ncol);

#endif /* CY_FACET_FACET_H */
