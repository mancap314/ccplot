/*
 * Scales: training, expansion, breaks and mapping (ggplot2's Scale objects).
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_SCALE_SCALE_H
#define CC_SCALE_SCALE_H

#include "grammar/ldata.h"
#include "scale/format.h"

typedef enum { CC_SCALE_NONE = 0, CC_SCALE_CONT = 1, CC_SCALE_DISC = 2 } cc_scale_kind;

/* Continuous position transforms (scales::transform_*()). */
typedef enum { CC_TRANS_IDENTITY = 0, CC_TRANS_LOG10, CC_TRANS_SQRT, CC_TRANS_REVERSE } cc_trans;

/* "identity", "log10", "sqrt", "reverse"; -1 if unknown. */
int cc_trans_parse(const char *name);
double cc_trans_apply(cc_trans t, double v);
double cc_trans_inverse(cc_trans t, double v);

/*
 * User settings of a position scale (scale_x_continuous(), scale_x_discrete()
 * & co). Counts: 0 = default, -1 = none (ggplot2's NULL).
 */
typedef struct {
    cc_trans trans;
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
    int np_kind;            /* cc_np_kind */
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
    CcLabelFn label_fn;
    /* date scales: "5 years"-style widths and a strftime label format */
    char *date_breaks, *date_minor_breaks, *date_labels;
} cc_scale_opts;

typedef enum {
    CC_NP_DEFAULT = 0, CC_NP_MANUAL, CC_NP_IDENTITY, CC_NP_GRADIENT,
    CC_NP_BREWER,  /* discrete ColorBrewer */
    CC_NP_BINNED   /* binned ColorBrewer (fermenter) */
} cc_np_kind;

/* A non-position visual value: colour, number (size, alpha, shape,
 * linewidth) or linetype, by aesthetic. */
typedef struct {
    cc_rgba col;
    double num;
    const char *lt;
} cc_np_val;



void cc_scale_opts_free(cc_scale_opts *o);

typedef struct {
    cc_aes_id aes;
    cc_scale_kind kind;
    /* range of numeric data (on a discrete scale: continuous values such as
     * bar edges, ggplot's range_c) */
    double range[2];
    int has_range;
    /* discrete levels in scale order */
    char **levels;
    int nlevels;
    int all_char;  /* only character data so far: levels kept sorted */
    char *title;   /* owned */
    cc_trans trans; /* continuous position scales: data are already transformed */
    const cc_scale_opts *opts; /* position scales: user settings, or NULL */
    int time_kind;             /* position scales: 1 dates, 2 date-times (from the data) */
    /* binned scales: the inner breaks (bin edges are range[0], bins..., range[1]) */
    int nbins;
    double bins[64];
} cc_scale;

/* ScaleBinned$get_breaks(): the inner breaks of a binned scale, widening
 * its range to whole bins when the limits come from the data. */
void cc_scale_bin(cc_scale *s);

/* Number of bins of a binned scale. */
int cc_scale_nbins(const cc_scale *s);

/* The value of level idx (-1: NA) or of rescaled t (NaN: NA) on a
 * non-position scale, by its palette or manual values. */
cc_np_val cc_scale_value_disc(const cc_scale *s, int idx);
cc_np_val cc_scale_value_cont(const cc_scale *s, double t);

/* The value of a data value v on a continuous non-position scale: rescaled
 * from its range (around the midpoint for gradient2), NA outside its
 * limits. */
cc_np_val cc_scale_value_num(const cc_scale *s, double v);

/* A value given as a string (manual values, identity data, na.value):
 * a colour, a number or a linetype. Returns -1 if a colour does not parse. */
int cc_np_parse(cc_aes_id a, const char *str, cc_np_val *out);

/* Replaces a discrete scale's levels by `levels` (limits). 0, or -1. */
int cc_scale_set_levels(cc_scale *s, char *const *levels, int n);

void cc_scale_init(cc_scale *s, cc_aes_id aes);
void cc_scale_free(cc_scale *s);

/* Training. Discrete training keeps only levels that occur (drop = TRUE),
 * combining level sets as scales::discrete_range() does. */
void cc_scale_train_num(cc_scale *s, const double *v, int n);
int cc_scale_train_disc(cc_scale *s, const cc_vec *v);

/* 0-based index of a level, or -1. */
int cc_scale_level_index(const cc_scale *s, const char *label);

/*
 * The continuous range a position scale spans after expansion (ggplot2's
 * expand_limits_scale). Continuous: limits (coord_lim if given, else the data
 * range) expanded by 5%. A zero-width range is widened by 1, and with no data
 * the range is [0, 1]. Discrete: [1, nlevels] expanded by 0.6, widened by
 * any continuous range_c. With expand = 0, no expansion is added.
 */
void cc_scale_view_range(const cc_scale *s, const double coord_lim[2], int expand, double out[2]);

/* coord_polar() view range: discrete scales widened by `disc_add` (0.5 on
 * theta, 0 on r), continuous ones not expanded, unless the scale sets its
 * own expansion. */
void cc_scale_view_range_polar(const cc_scale *s, double disc_add, double out[2]);

#define CC_MAX_BREAKS 64
#define CC_LABEL_MAX 96

typedef struct {
    int n;
    double pos[CC_MAX_BREAKS];
    char label[CC_MAX_BREAKS][CC_LABEL_MAX];
    int nminor;
    double minor[2 * CC_MAX_BREAKS];
} cc_breaks;

/* Major breaks with labels (continuous: extended breaks on `range`, labels
 * formatted like R's format(); discrete: one per level at 1..n), and minor
 * breaks (continuous only) within `range`. */
int cc_scale_breaks(const cc_scale *s, const double range[2], cc_breaks *b);

/*
 * Maps a non-position aesthetic of a layer to visual values, filling the
 * matching cc_ldata array (colour_v, fill_v, size_v, alpha_v, shape_v,
 * linetype_v, linewidth_v) with ggplot2's default palettes. 0, or -1 with
 * `err` set (e.g. a continuous variable mapped to shape).
 */
int cc_scale_map(const cc_scale *s, cc_ldata *d, char *err, size_t errsz);

#endif /* CC_SCALE_SCALE_H */
