/*
 * Scales: training, expansion, breaks and mapping (ggplot2's Scale objects).
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_SCALE_SCALE_H
#define CY_SCALE_SCALE_H

#include "grammar/ldata.h"
#include "scale/format.h"

typedef enum { CY_SCALE_NONE = 0, CY_SCALE_CONT = 1, CY_SCALE_DISC = 2 } cy_scale_kind;

/* Continuous position transforms (scales::transform_*()). */
typedef enum { CY_TRANS_IDENTITY = 0, CY_TRANS_LOG10, CY_TRANS_SQRT, CY_TRANS_REVERSE } cy_trans;

/* "identity", "log10", "sqrt", "reverse"; -1 if unknown. */
int cy_trans_parse(const char *name);
double cy_trans_apply(cy_trans t, double v);
double cy_trans_inverse(cy_trans t, double v);

/* A secondary axis (sec_axis(), dup_axis()), with owned copies. Counts:
 * 0 = default, -1 = none. */
struct cy_expr;
typedef struct {
    int kind;               /* 0 none, 1 sec_axis(), 2 dup_axis() */
    struct cy_expr *expr;   /* the transformation of `.`; NULL: identity */
    char *name;             /* title; NULL: none (dup_axis: the primary's) */
    int nbreaks;            /* secondary units */
    double *breaks;
    int nlabels;
    char **labels;
    CyLabelFn label_fn;     /* its strings are owned copies */
} cy_sec_axis;

/* Copies a public secondary axis. 0, or -1 with `err` set (a transform
 * that does not parse, breaks and labels of different lengths). */
int cy_sec_axis_set(cy_sec_axis *out, const CySecAxis *in, char *err, size_t errsz);
void cy_sec_axis_free(cy_sec_axis *a);

/*
 * User settings of a position scale (scale_x_continuous(), scale_x_discrete()
 * & co). Counts: 0 = default, -1 = none (ggplot2's NULL).
 */
typedef struct {
    const char *fn;         /* the scale function, for messages (static) */
    cy_trans trans;
    double limits[2];       /* continuous, data units; NaN = from the data */
    int nbreaks;            /* continuous breaks, data units */
    double *breaks;
    int ndbreaks;           /* discrete breaks (levels) */
    char **dbreaks;
    int nlabels;            /* labels of the breaks, in order */
    char **labels;
    int ndlimits;           /* discrete limits: the levels, in order */
    char **dlimits;
    int has_expand;         /* expansion(mult, add), lower and upper side */
    double mult[2], add[2];
    /* non-position scales */
    int np_kind;            /* cy_np_kind */
    int nvalues;            /* manual: one value per level, as strings */
    char **values;
    char *na_value;         /* NULL: the aesthetic's default */
    char *name;             /* legend title; NULL: labs() or the mapping */
    int guide;              /* 0 default, 1 legend, -1 none */
    /* gradients: colours in values[], at positions gvalues[] (NULL: equal
     * steps); gradient2 rescales around the midpoint */
    int ngvalues;
    double *gvalues;
    int has_mid;
    double midpoint;
    /* brewer / fermenter: palette name and direction */
    char *palette;
    int direction;
    /* viridis_d / viridis_b: option 0..7 (-1: the palette is ColorBrewer's),
     * begin, end and alpha */
    int viridis;
    double vbegin, vend, valpha;
    /* label formatter (kind_ 0: default); its strings are owned copies */
    CyLabelFn label_fn;
    /* date scales: "5 years"-style widths and a strftime label format */
    char *date_breaks, *date_minor_breaks, *date_labels;
    /* continuous position scales: the secondary axis */
    cy_sec_axis sec;
} cy_scale_opts;

typedef enum {
    CY_NP_DEFAULT = 0, CY_NP_MANUAL, CY_NP_IDENTITY, CY_NP_GRADIENT,
    CY_NP_BREWER,  /* discrete ColorBrewer */
    CY_NP_BINNED   /* binned ColorBrewer (fermenter) */
} cy_np_kind;

/* A non-position visual value: colour, number (size, alpha, shape,
 * linewidth) or linetype, by aesthetic. */
typedef struct {
    cy_rgba col;
    double num;
    const char *lt;
} cy_np_val;



void cy_scale_opts_free(cy_scale_opts *o);

typedef struct {
    cy_aes_id aes;
    cy_scale_kind kind;
    /* range of numeric data (on a discrete scale: continuous values such as
     * bar edges, ggplot's range_c) */
    double range[2];
    int has_range;
    /* discrete levels in scale order */
    char **levels;
    int nlevels;
    int all_char;  /* only character data so far: levels kept sorted */
    char *title;   /* owned */
    cy_trans trans; /* continuous position scales: data are already transformed */
    const cy_scale_opts *opts; /* position scales: user settings, or NULL */
    int time_kind;             /* position scales: 1 dates, 2 date-times (from the data) */
    /* binned scales: the inner breaks (bin edges are range[0], bins..., range[1]) */
    int nbins;
    double bins[64];
} cy_scale;

/* ScaleBinned$get_breaks(): the inner breaks of a binned scale, widening
 * its range to whole bins when the limits come from the data. */
void cy_scale_bin(cy_scale *s);

/* Number of bins of a binned scale. */
int cy_scale_nbins(const cy_scale *s);

/* The value of level idx (-1: NA) or of rescaled t (NaN: NA) on a
 * non-position scale, by its palette or manual values. */
cy_np_val cy_scale_value_disc(const cy_scale *s, int idx);
cy_np_val cy_scale_value_cont(const cy_scale *s, double t);

/* The value of a data value v on a continuous non-position scale: rescaled
 * from its range (around the midpoint for gradient2), NA outside its
 * limits. */
cy_np_val cy_scale_value_num(const cy_scale *s, double v);

/* A value given as a string (manual values, identity data, na.value):
 * a colour, a number or a linetype. Returns -1 if a colour does not parse. */
int cy_np_parse(cy_aes_id a, const char *str, cy_np_val *out);

/* Replaces a discrete scale's levels by `levels` (limits). 0, or -1. */
int cy_scale_set_levels(cy_scale *s, char *const *levels, int n);

void cy_scale_init(cy_scale *s, cy_aes_id aes);
void cy_scale_free(cy_scale *s);

/* Training. Discrete training keeps only levels that occur (drop = TRUE),
 * combining level sets as scales::discrete_range() does. */
void cy_scale_train_num(cy_scale *s, const double *v, int n);
int cy_scale_train_disc(cy_scale *s, const cy_vec *v);

/* 0-based index of a level, or -1. */
int cy_scale_level_index(const cy_scale *s, const char *label);

/*
 * The continuous range a position scale spans after expansion (ggplot2's
 * expand_limits_scale). Continuous: limits (coord_lim if given, else the data
 * range) expanded by 5%. A zero-width range is widened by 1, and with no data
 * the range is [0, 1]. Discrete: [1, nlevels] expanded by 0.6, widened by
 * any continuous range_c. With expand = 0, no expansion is added.
 */
void cy_scale_view_range(const cy_scale *s, const double coord_lim[2], int expand, double out[2]);

/* coord_polar() view range: discrete scales widened by `disc_add` (0.5 on
 * theta, 0 on r), continuous ones not expanded, unless the scale sets its
 * own expansion. */
void cy_scale_view_range_polar(const cy_scale *s, double disc_add, double out[2]);

#define CY_MAX_BREAKS 64
#define CY_LABEL_MAX 96

typedef struct {
    int n;
    double pos[CY_MAX_BREAKS];
    char label[CY_MAX_BREAKS][CY_LABEL_MAX];
    int nminor;
    double minor[2 * CY_MAX_BREAKS];
} cy_breaks;

/* Major breaks with labels (continuous: extended breaks on `range`, labels
 * formatted like R's format(); discrete: one per level at 1..n), and minor
 * breaks (continuous only) within `range`. */
int cy_scale_breaks(const cy_scale *s, const double range[2], cy_breaks *b);

/*
 * The breaks of the secondary axis of continuous position scale `s` (which
 * has a secondary axis in its opts) over its view range `range`, as
 * ggplot2's AxisSecondary$break_info(): the range (1000 points) is mapped
 * through the transformation, the breaks are computed there with the
 * primary's transform, then mapped back by linear interpolation and
 * rounded to 0.001 of the range. Positions are in the primary's transformed
 * units, labels in secondary values. 0, or -1 with `err` set.
 */
int cy_sec_axis_breaks(const cy_scale *s, const double range[2], cy_breaks *out, char *err, size_t errsz);

/*
 * Maps a non-position aesthetic of a layer to visual values, filling the
 * matching cy_ldata array (colour_v, fill_v, size_v, alpha_v, shape_v,
 * linetype_v, linewidth_v) with ggplot2's default palettes. 0, or -1 with
 * `err` set (e.g. a continuous variable mapped to shape).
 */
int cy_scale_map(const cy_scale *s, cy_ldata *d, char *err, size_t errsz);

#endif /* CY_SCALE_SCALE_H */
