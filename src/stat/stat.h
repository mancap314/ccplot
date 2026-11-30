/*
 * Statistical transformations (ggplot2's Stat objects).
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_STAT_STAT_H
#define CC_STAT_STAT_H

#include "grammar/ldata.h"
#include "grammar/plot.h"

/* Information from the scales at compute time. */
typedef struct {
    double x_range[2];  /* x scale dimension (all layers), for stat_bin */
    double y_range[2];  /* y scale dimension, for stat_density_2d */
    /* panel-level helpers set by a stat's compute (stat_align) */
    const double *loc;
    int nloc;
    double adjust;
    double width; /* stat_boxplot: box width from setup_params */
    int degree;   /* stat_smooth: polynomial degree of the formula */
    int loess;    /* stat_smooth: method = "loess" */
    double z_range[2]; /* stat_contour: finite z range of the layer (all panels) */
    struct cc_pool *pool; /* the render's threads (runtime/thread.h), or NULL */
} cc_stat_ctx;

/*
 * How a stat or geom detects its orientation (ggplot2's has_flipped_aes()
 * arguments). main_orth / range_orth: CC_OR_NA, CC_OR_NO, CC_OR_YES.
 * ok = 0: the layer has no orientation (always x).
 */
enum { CC_OR_NA = 0, CC_OR_NO = 1, CC_OR_YES = 2 };
typedef struct {
    unsigned char ok;
    unsigned char main_orth;   /* main_is_orthogonal */
    unsigned char range_orth;  /* range_is_orthogonal */
    unsigned char group_equal; /* group_has_equal */
    unsigned char ambiguous;   /* only an explicit orientation flips */
    unsigned char main_cont;   /* main_is_continuous */
} cc_orient_rule;

typedef struct cc_stat {
    const char *name;
    /* Computes `out` from `in` (all groups). 0, or -1 with `err` set. */
    int (*compute)(const cc_layer *l, const cc_ldata *in, cc_ldata *out, const cc_stat_ctx *ctx,
                   char *err, size_t errsz);
    /* Optional second step over all panels of the layer, after compute
     * (ggplot2's compute_layer work that needs every panel). */
    int (*finish)(const cc_layer *l, cc_ldata *const *panels, int npanels, char *err, size_t errsz);
    /* Computed variable mapped to y by default (ggplot's after_stat()). */
    const char *default_y;
    /* Computed variable mapped to fill by default (unless fill is mapped or
     * set), e.g. after_stat(count) for stat_bin_2d. */
    const char *default_fill;
    /* Orientation detection; when ok = 0 the geom's rule applies. */
    cc_orient_rule orient;
} cc_stat;

extern const cc_stat CC_STAT_IDENTITY;
extern const cc_stat CC_STAT_COUNT;
extern const cc_stat CC_STAT_BIN;
extern const cc_stat CC_STAT_ALIGN;
extern const cc_stat CC_STAT_BOXPLOT;
extern const cc_stat CC_STAT_DENSITY;
extern const cc_stat CC_STAT_YDENSITY;
extern const cc_stat CC_STAT_SMOOTH;
extern const cc_stat CC_STAT_CONTOUR;
extern const cc_stat CC_STAT_DENSITY_2D;
extern const cc_stat CC_STAT_BIN_2D;
extern const cc_stat CC_STAT_BIN_HEX;

/* MASS::kde2d(x, y, h, n = c(nx, ny), lims = c(xlo, xhi, ylo, yhi)):
 * grid gx (nx), gy (ny) and densities z[j * nx + i]. 0, or -1 when out of
 * memory. */
int cc_kde2d(const double *x, const double *y, int n, const double h[2], int nx, int ny,
             const double lims[4], double *gx, double *gy, double *z);
/* As cc_kde2d() at SIMD level `level` (raster/simd.h), and on the threads
 * of `pool` (NULL: the caller's only): the same result. */
struct cc_pool;
int cc_kde2d_pool(struct cc_pool *pool, int level, const double *x, const double *y, int n, const double h[2],
                  int nx, int ny, const double lims[4], double *gx, double *gy, double *z);
int cc_kde2d_level(int level, const double *x, const double *y, int n, const double h[2], int nx, int ny,
                   const double lims[4], double *gx, double *gy, double *z);

/* seq(from, to, by = by) as R's seq.default computes it; returns the count
 * (0 when invalid or more than `max`). */
int cc_seq_by(double from, double to, double by, double *out, int max);

/* hexbin::hexbin() + hcell2xy() as ggplot2's hexBinSummarise() calls them
 * (sum of weights w, NULL = 1): centres and values of the non-empty cells,
 * allocated (the caller frees). Returns the count, -1 out of memory, -2
 * too many cells. */
int cc_hexbin(const double *x, const double *y, const double *w, int n, const double binwidth[2],
              double **ox, double **oy, double **value);

/* R's pretty(c(lo, hi), n): writes up to `max` equally spaced round values
 * covering [lo, hi]; returns their count. */
int cc_pretty(double lo, double hi, int n, double *out, int max);

/* ggplot2's contour_breaks(z_range, bins, binwidth, breaks) without
 * explicit breaks: NaN bins / binwidth = not given. Returns the count (at
 * most `max`). */
int cc_contour_breaks(const double z_range[2], double bins, double binwidth, double *out, int max);

/* One isoline of a grid (isoband::isolines): points in order, a closed
 * loop ending on its first point. */
typedef struct {
    double *x, *y;
    int n;
} cc_isoline;

/* Isolines at `level` of z (nx * ny, row-major by y: z[iy * nx + ix], NaN =
 * missing) on the grid xs x ys. Fills *lines (the caller frees each x, y
 * and the array); returns the count, or -1 when out of memory. */
int cc_isolines(const double *xs, int nx, const double *ys, int ny, const double *z, double level,
                cc_isoline **lines);

/* R's pt(t, df) and qt(p, df) (Student t). */
double cc_pt_dist(double t, double df);
double cc_qt_dist(double p, double df);

/* Weighted least squares fit of y ~ poly(x, degree) with predictions (and
 * their standard errors when se != NULL) at xs; returns the residual
 * degrees of freedom, or -1 (rank deficient / out of memory). */
int cc_lm_poly(const double *x, const double *y, const double *w, int n, int degree, const double *xs,
               int nout, double *fit, double *se);

/*
 * loess(y ~ x, span, degree, weights = w) as R computes it by default
 * (surface = "interpolate", statistics = "approximate"; see loess.c),
 * predicted at xs (NaN outside the data range, as predict.loess). With
 * se != NULL also the standard errors and, in *df, the residual degrees
 * of freedom one.delta^2 / two.delta for the t quantile. 0, or -1 if no
 * fit.
 */
int cc_loess(const double *x, const double *y, const double *w, int n, double span, int degree,
             const double *xs, int nout, double *fit, double *se, double *df);

/* Kernels of R's density(). */
typedef enum {
    CC_KERNEL_GAUSSIAN, CC_KERNEL_RECTANGULAR, CC_KERNEL_TRIANGULAR, CC_KERNEL_EPANECHNIKOV,
    CC_KERNEL_BIWEIGHT, CC_KERNEL_COSINE, CC_KERNEL_OPTCOSINE
} cc_kernel;

/* "gaussian", "epanechnikov", ... (or a unique prefix); NULL = gaussian.
 * 0, or -1 if unknown. */
int cc_kernel_parse(const char *name, cc_kernel *k);

/* R's bw.nrd0() and bw.nrd() (NaN for fewer than 2 values). */
double cc_bw_nrd0(const double *x, int n);
double cc_bw_nrd(const double *x, int n);

/*
 * R's stats::density(x, weights = w, bw, kernel, n = n_user, from, to):
 * linear binning onto max(n_user, 512) points over [from - 4 bw, to + 4 bw],
 * kernel convolution, then linear interpolation onto n_user points from
 * `from` to `to`. w NULL = 1 / nx each. 0, or -1 when out of memory.
 */
int cc_density(const double *x, const double *w, int nx, double bw, cc_kernel kern, int n_user,
               double from, double to, double *out_x, double *out_y);

/* R's quantile(x, p, type = 7) of sorted x[0..n-1] (n >= 1). */
double cc_quantile7(const double *x, int n, double p);

/* Looks a stat up by name ("identity", "count", "bin", "align", "boxplot",
 * "density", "ydensity", "smooth"). */
const cc_stat *cc_stat_find(const char *name);

/*
 * Runs `fn` on each group of `in` and concatenates the results into `out`,
 * as ggplot2's Stat$compute_panel does. Aesthetics that `fn` did not
 * produce are kept when they are constant within the group, else dropped.
 */
typedef int (*cc_stat_group_fn)(const cc_layer *l, const cc_ldata *g, cc_ldata *res,
                                const cc_stat_ctx *ctx, char *err, size_t errsz);
int cc_stat_by_group(const cc_layer *l, const cc_ldata *in, cc_ldata *out, const cc_stat_ctx *ctx,
                     cc_stat_group_fn fn, char *err, size_t errsz);

/* ggplot2's bin breaks: from a number of bins, or from a bin width. They
 * return the number of breaks written to `breaks` (at most maxb). */
int cc_bin_breaks_bins(const double range[2], int bins, double center, double boundary,
                       double *breaks, int maxb);
int cc_bin_breaks_width(const double range[2], double width, double center, double boundary,
                        double *breaks, int maxb);

#endif /* CC_STAT_STAT_H */
