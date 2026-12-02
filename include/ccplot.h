/*
 * ccplot — a ggplot2-style grammar-of-graphics plotting library in pure C11.
 * SPDX-License-Identifier: MIT
 */
#ifndef CCPLOT_H
#define CCPLOT_H

#include <math.h>
#include <stdint.h>
/* Included before the short names below: labs() (ggplot2's) shares its name
 * with C's long labs(long), so <stdlib.h> must be processed before the labs
 * macro exists. To call C's labs(), #undef labs or use CCPLOT_NO_SHORT_NAMES. */
#include <stdlib.h>

/*
 * Argument defaults. Optional arguments are compound literals in which the
 * library's defaults are initialised first and the caller's designators
 * come after:  (CcLayerArgs){ .hjust = CC_NA, ..., ._cc = 0, __VA_ARGS__ }.
 * This is how ".hjust = 0" or ".shape = 0" is told apart from "not given".
 * Overriding an initializer is valid C, but gcc (-Woverride-init, part of
 * -Wextra) and clang (-Winitializer-overrides) warn about it, so this header
 * disables those two warnings for the rest of the including file. They only
 * flag this exact pattern. Define CCPLOT_KEEP_OVERRIDE_WARNINGS to opt out.
 */
#ifndef CCPLOT_KEEP_OVERRIDE_WARNINGS
#if defined(__clang__)
#pragma clang diagnostic ignored "-Winitializer-overrides"
#elif defined(__GNUC__)
#pragma GCC diagnostic ignored "-Woverride-init"
#endif
#endif

/* "Not given" for optional numeric arguments (NaN). */
#define CC_NA NAN

/*
 * Deprecated names (docs/compatibility.md) keep working until the next
 * major version. Functions and macros warn when compiled (gcc, clang,
 * MSVC): their expansion takes the size of a type declared with
 * CC_DEPRECATED_TYPE, a use every compiler reports wherever it appears.
 * Define CCPLOT_NO_DEPRECATION_WARNINGS to silence them. Deprecated
 * arguments cannot warn portably and are marked in the reference.
 */
#if defined(CCPLOT_NO_DEPRECATION_WARNINGS)
#define CC_DEPRECATED_TYPE(name, msg) typedef int name
#elif defined(__GNUC__) || defined(__clang__)
#define CC_DEPRECATED_TYPE(name, msg) typedef int name __attribute__((deprecated(msg)))
#elif defined(_MSC_VER)
#define CC_DEPRECATED_TYPE(name, msg) typedef __declspec(deprecated(msg)) int name
#else
#define CC_DEPRECATED_TYPE(name, msg) typedef int name
#endif

#define CCPLOT_VERSION_MAJOR 0
#define CCPLOT_VERSION_MINOR 2
#define CCPLOT_VERSION_PATCH 0
#define CCPLOT_VERSION_STRING "0.2.0"

#ifdef __cplusplus
extern "C" {
#endif

/* Library version as "MAJOR.MINOR.PATCH". */
const char *ccplot_version(void);

/* ------------------------------------------------------------------------ */
/* Fluent-object runtime                                                     */
/* ------------------------------------------------------------------------ */

/*
 * Every chainable object (plot, data frame, ...) starts with this header.
 * Its fields are private. Methods are function pointers that take no `self`.
 * They act on the type's *current* object, which is tracked per thread.
 */
struct cc_type;
typedef struct CcObj {
    unsigned int magic_;       /* type tag, 0 once destroyed */
    int refs_;                 /* 0 = ephemeral (owned by the chain) */
    int failed_;               /* sticky error flag */
    int on_stack_;             /* currently in its type's self stack */
    struct CcObj *prev_self_;  /* next object down the self stack */
    const struct cc_type *type_;
} CcObj;

/*
 * $(obj)   re-binds a stored object as its type's current object, so that a
 *          chain can continue on it:  $(p)->labs(.title = "...").
 * ->$$     keeps the object produced by a chain (adds a reference):
 *          Plot *p = ccplot(...)->geom_point()->$$;   ...   ccplot_free(p);
 *
 * cc_bind(obj) and ->keep() are equivalents without '$'. '$' in identifiers
 * is accepted by gcc, clang and MSVC; clang -Wpedantic warns about it
 * (-Wno-dollar-in-identifier-extension). Define CCPLOT_NO_DOLLAR to omit $.
 */
#define cc_bind(obj) ((obj)->bind(obj))

/*
 * Optional and named arguments. Each method or function that takes options
 * has an argument struct whose first member is `int _cc;`, and a macro that
 * wraps its arguments in a compound literal:
 *
 *   #define geom_point(...) geom_point_(CC_ARGS(CcGeomPointArgs, __VA_ARGS__))
 *
 * so all of these work, much like R's arguments:
 *   ->geom_point()                         all defaults (zero means "default")
 *   ->geom_point(.size = 3, .alpha = 0.5)  named
 *   aes("wt", "mpg", .colour = "cyl")      positional first, then named
 * After the `._cc = 0` designator, positional values fill the members that
 * follow `_cc`, in order. The leading designator keeps the initializer list
 * non-empty, so an empty call is valid C11.
 */
#define CC_ARGS(Type, ...) ((Type){ ._cc = 0, __VA_ARGS__ })

/* Declares one method pointer from an X-macro method list entry
 * M(return type, name, (parameters), trap return value). */
#define CC_METHOD_MEMBER(ret, name, params, trapret) ret(*name) params;

/*
 * Errors are sticky. A chain cannot stop halfway, so a failing method marks
 * its object as failed and records a message. Later methods on that object do
 * nothing, and functions producing a result (render, ...) return NULL. The
 * message is per thread. The first error is kept until cleared, so it names
 * the original cause.
 */
const char *ccplot_last_error(void);   /* "" if no error */
void ccplot_clear_error(void);
int ccplot_failed(const void *obj);    /* 1 if a fluent object has failed */
#ifndef CCPLOT_NO_DOLLAR
#define $(obj) ((obj)->bind(obj))
#define $$ keep()
#endif

/* ------------------------------------------------------------------------ */
/* Images                                                                    */
/* ------------------------------------------------------------------------ */

/*
 * An RGBA8 raster: 4 bytes per pixel in R,G,B,A byte order, sRGB, straight
 * (non-premultiplied) alpha. Rows are `stride` bytes apart. With SDL3, use
 * SDL_PIXELFORMAT_RGBA32. With OpenGL, use GL_RGBA + GL_UNSIGNED_BYTE.
 */
typedef struct CcImage {
    int width;
    int height;
    int stride;       /* bytes per row (>= width * 4) */
    uint8_t *pixels;
} CcImage;

/* New image filled with transparent black. Returns NULL on failure. */
CcImage *cc_image_new(int width, int height);

/* Frees the image and its pixels. NULL is allowed. */
void cc_image_free(CcImage *img);

/* Writes the image as a PNG file. Returns 0 on success, -1 on failure. */
int cc_image_save_png(const CcImage *img, const char *path);
/* As cc_image_save_png(), recording `dpi` in the file (pHYs) so that it
 * prints at its physical size. */
int cc_image_save_png_dpi(const CcImage *img, const char *path, double dpi);
/* As cc_image_save_png_dpi() (dpi <= 0: none recorded), at zlib
 * compression `level`: 0 stores, 1 is the fastest, 9 the smallest; -1 is
 * the default, 6. */
int cc_image_save_png_level(const CcImage *img, const char *path, double dpi, int level);

/*
 * Pixel layouts for renderers that do not take RGBA directly. Combine one
 * byte order with CC_PREMULTIPLIED if needed:
 *   Cairo CAIRO_FORMAT_ARGB32 (little-endian): CC_FMT_BGRA | CC_PREMULTIPLIED
 *   Win32 32-bit DIB (BI_RGB):                 CC_FMT_BGRA
 *   SDL3 SDL_PIXELFORMAT_RGBA32, OpenGL RGBA:   no conversion needed
 */
enum {
    CC_FMT_RGBA = 0,          /* bytes R, G, B, A (the native layout) */
    CC_FMT_BGRA = 1,          /* bytes B, G, R, A */
    CC_FMT_ARGB = 2,          /* bytes A, R, G, B */
    CC_FMT_ABGR = 3,          /* bytes A, B, G, R */
    CC_PREMULTIPLIED = 0x100  /* colour channels multiplied by alpha */
};

/* A new image with the pixels of `src` (RGBA, straight alpha, as rendered)
 * converted to `format`. Only the byte layout differs; do not pass the
 * result to cc_image_save_png(). NULL on failure or an unknown format. */
CcImage *cc_image_convert(const CcImage *src, int format);

/* ------------------------------------------------------------------------ */
/* Data frames                                                               */
/* ------------------------------------------------------------------------ */

typedef struct CcDataFrame CcDataFrame;

/* Builder arguments (see the methods below). */
typedef struct { int _cc; const char *name; const double *values; int n; } CcColNumArgs;
typedef struct { int _cc; const char *name; const int *values; int n; } CcColIntArgs;
typedef struct { int _cc; const char *name; const char *const *values; int n; } CcColStrArgs;
typedef struct {
    int _cc;
    const char *name;
    const char *const *values;
    int n;
    const char *const *levels; /* optional; default: sorted unique values */
    int nlevels;
} CcColFactorArgs;
typedef struct { int _cc; const char *const *names; int n; } CcRownamesArgs;

/*
 * Data frame methods (fluent; they act on the current data frame):
 *   ->col_d(name, values, n)   numeric column from doubles (NaN = NA)
 *   ->col_i(name, values, n)   numeric column from ints (CC_NA_INT = NA)
 *   ->col_s(name, values, n)   string column (NULL = NA), strings copied
 *   ->col_f(name, values, n [, .levels = ..., .nlevels = k])   factor column
 *   ->rownames(names, n)       row names
 *   ->$$ / ->keep()            keep the data frame after the chain
 * A column with an existing name replaces it. All columns must have the same
 * length.
 */
#define CC_DATAFRAME_METHODS(M)                                                \
    M(CcDataFrame *, keep, (void), CC_DF_SINK)                                 \
    M(CcDataFrame *, col_d_, (CcColNumArgs a), CC_DF_SINK)                     \
    M(CcDataFrame *, col_i_, (CcColIntArgs a), CC_DF_SINK)                     \
    M(CcDataFrame *, col_s_, (CcColStrArgs a), CC_DF_SINK)                     \
    M(CcDataFrame *, col_date_, (CcColStrArgs a), CC_DF_SINK)                  \
    M(CcDataFrame *, col_datetime_, (CcColStrArgs a), CC_DF_SINK)              \
    M(CcDataFrame *, col_f_, (CcColFactorArgs a), CC_DF_SINK)                  \
    M(CcDataFrame *, rownames_, (CcRownamesArgs a), CC_DF_SINK)

/* A data frame: a fluent object with typed columns of equal length. */
struct CcDataFrame {
    CcObj obj;
    CcDataFrame *(*bind)(CcDataFrame *self);
    CC_DATAFRAME_METHODS(CC_METHOD_MEMBER)
    struct cc_df_impl *impl_; /* private */
};

/* A new, empty data frame (ephemeral; becomes the current data frame). */
CcDataFrame *cc_df_new(void);

typedef enum {
    CC_COL_NUM = 1,    /* double; NA is NaN (cc_is_na)            */
    CC_COL_STR = 2,    /* UTF-8 strings; NA is NULL               */
    CC_COL_FACTOR = 3, /* level codes 0..nlevels-1; NA is -1      */
    CC_COL_DATE = 4,   /* days since 1970-01-01 (double); NA NaN   */
    CC_COL_DATETIME = 5 /* seconds since 1970-01-01 UTC; NA NaN    */
} CcColType;

/* Integer NA, as in R (for int input columns). */
#define CC_NA_INT (-2147483647 - 1)

/* 1 if a numeric value is NA (NaN). */
int cc_is_na(double v);

/* Shape and column access. Column indices are 0-based. Accessors return
 * NULL or -1 when the index or type does not match. Returned data is owned
 * by the data frame. */
int cc_df_nrow(const CcDataFrame *df);
int cc_df_ncol(const CcDataFrame *df);
int cc_df_find(const CcDataFrame *df, const char *name); /* index or -1 */
const char *cc_df_name(const CcDataFrame *df, int col);
CcColType cc_df_type(const CcDataFrame *df, int col);   /* 0 if invalid */
const double *cc_df_num(const CcDataFrame *df, int col);
const char *const *cc_df_str(const CcDataFrame *df, int col);
const int *cc_df_codes(const CcDataFrame *df, int col);
int cc_df_nlevels(const CcDataFrame *df, int col);
const char *cc_df_level(const CcDataFrame *df, int col, int level);
const char *cc_df_rowname(const CcDataFrame *df, int row); /* NULL if none */

/* Releases a data frame (also fine for one that was never kept). */
void cc_df_free(CcDataFrame *df);

/*
 * Reads CSV data, like R's read.csv(), into a new (ephemeral) data frame:
 *   read_csv("cars.csv")
 *   read_csv(.text = "x,y\n1,2\n", .sep = ';', .na = (const char *[]){ "-", NULL })
 * A column is numeric if every non-NA field parses as a number; otherwise it
 * is a string column (a factor with .strings_as_factors = 1). "NA" is always
 * NA. Empty fields are NA in numeric columns and "" in string columns.
 * Quoted fields may contain separators, newlines and doubled quotes. If the
 * header has one field fewer than the data rows, the first column becomes
 * the row names. On error the returned data frame is failed (see
 * ccplot_last_error()); it is never NULL.
 */
typedef struct {
    int _cc;
    const char *path;            /* file to read ...                       */
    const char *text;            /* ... or CSV content in memory           */
    char sep;                    /* field separator, default ','           */
    int no_header;               /* 1: no header line; columns V1, V2, ... */
    const char *const *na;       /* extra NA strings, NULL-terminated      */
    int strings_as_factors;      /* 1: string columns become factors       */
} CcCsvArgs;
CcDataFrame *cc_read_csv_(CcCsvArgs a);
#define cc_read_csv(...) cc_read_csv_(CC_ARGS(CcCsvArgs, __VA_ARGS__))

/*
 * Built-in datasets, as in R: each call returns a new (ephemeral) copy.
 *   "mtcars"  32 x 11, numeric; car names as row names
 *   "iris"    150 x 5; Species is a factor (setosa, versicolor, virginica)
 *   "mpg"     234 x 11 (ggplot2); character and numeric columns
 *   "economics" 574 x 6 (ggplot2); a date column and numeric columns
 * Unknown names give a failed data frame. Short names: mtcars, iris, mpg,
 * economics.
 */
CcDataFrame *cc_dataset(const char *name);

/* ------------------------------------------------------------------------ */
/* Plots                                                                     */
/* ------------------------------------------------------------------------ */

/*
 * Aesthetic mappings: each field names a data column or is an R-style
 * expression on the columns ("displ * 2", "factor(cyl)", "hwy > 25",
 * "cut_width(displ, 1)", "after_stat(count / max(count))", "'label'"; see
 * docs/reference.md). Like ggplot2's aes(x, y, ...), x and y may be given
 * positionally:
 *   aes("wt", "mpg", .colour = "factor(cyl)")
 */
typedef struct {
    int _cc;
    const char *x, *y;
    const char *colour, *color, *fill, *size, *shape, *alpha;
    const char *linetype, *linewidth, *group, *label, *weight;
    const char *xmin, *xmax, *ymin, *ymax, *xend, *yend;
    const char *xintercept, *yintercept, *intercept, *slope;
    const char *lower, *middle, *upper; /* geom_boxplot(.stat = "identity") */
    const char *z;          /* geom_contour: height on an x/y grid     */
} CcAes;

typedef struct CcPlot CcPlot;

/*
 * A vector of numbers, R's c(...), for parameters such as breaks:
 *   geom_contour(.breaks = cc_c(0.002, 0.004, 0.006))
 * { NULL, 0 } (the zero default) means "not given".
 */
typedef struct {
    const double *v;
    int n;
} CcDoubles;

#define cc_c(...)                                                             \
    ((CcDoubles){ (const double[]){ __VA_ARGS__ },                            \
                  (int)(sizeof((double[]){ __VA_ARGS__ }) / sizeof(double)) })

/* A vector of strings, R's c("a", "b"): cc_s("a", "b"). */
typedef struct {
    const char *const *v;
    int n;
} CcStrings;

#define cc_s(...)                                                              \
    ((CcStrings){ (const char *const[]){ __VA_ARGS__ },                        \
                  (int)(sizeof((const char *[]){ __VA_ARGS__ }) / sizeof(const char *)) })

/* ccplot(data, mapping): both optional, both positional. */
typedef struct {
    int _cc;
    CcDataFrame *data;
    CcAes mapping;
} CcPlotArgs;

/*
 * Arguments shared by all geom_*() layer functions, like ggplot2's layer
 * arguments. Numeric fields left out are CC_NA (ggplot's default applies).
 * mapping and data may be given positionally:
 *   geom_point(aes(.colour = "cyl"), .size = 3, .alpha = 0.5)
 */
typedef struct {
    /* aesthetic constants (ggplot's "set" parameters) */
    double alpha, size, linewidth, stroke, shape;
    double hjust, vjust, angle, lineheight;
    /* geom / stat / position parameters */
    double width, bins, binwidth, boundary, center;
    double height;          /* geom_jitter: vertical jitter            */
    double xintercept, yintercept, intercept, slope;
    double nudge_x, nudge_y;
    /* geom_boxplot / stat_boxplot */
    double coef;            /* whisker length in IQRs (1.5) */
    double notchwidth;      /* notch width relative to the box (0.5) */
    double fatten;          /* median line width factor (2) */
    double outlier_shape, outlier_size, outlier_stroke, outlier_alpha;
    /* stat_density (geom_density) */
    double bw;              /* bandwidth; NA: the bw_rule ("nrd0")      */
    double adjust;          /* bandwidth multiplier (1)                */
    double n;               /* number of points (512)                  */
    double bounds[2];       /* support, reflected at; NA = unbounded   */
    /* geom_violin (ggplot2 4.0): quantiles of the data, drawn as lines
     * when quantile_linetype is set; draw_quantiles (the older argument,
     * e.g. { 0.25, 0.5, 0.75 }, ending at the first value that is NA or not
     * in (0, 1]) sets the quantiles and draws them solid */
    double draw_quantiles[8];
    double quantile_linewidth; /* default: the violin's linewidth */
    /* geom_boxplot (ggplot2 4.0): part styles (default: the box's) and the
     * staples' width as a fraction of the box width (0: none) */
    double whisker_linewidth, staple_linewidth, median_linewidth, box_linewidth, staplewidth;
    /* stat_smooth (geom_smooth) */
    double level;           /* confidence level of the band (0.95)     */
    double span;            /* loess span (0.75)                       */
    int _cc;
    CcAes mapping;          /* layer mapping, combined with the plot's */
    CcDataFrame *data;      /* layer data (default: the plot's data)  */
    const char *stat;       /* override the geom's default stat        */
    const char *position;   /* "dodge" or position_dodge(...) etc.     */
    const char *colour, *color, *fill, *linetype, *label;
    const char *fontface;   /* "plain", "bold", "italic", "bold.italic" */
    const char *closed;     /* stat_bin: "right" (default) or "left"     */
    const char *outlier_colour, *outlier_color, *outlier_fill; /* NULL: box's */
    int notch, varwidth;    /* geom_boxplot flags (default 0)          */
    int outliers;           /* geom_boxplot: draw outliers (default 1) */
    const char *kernel;     /* stat_density: "gaussian", "epanechnikov", ... */
    const char *bw_rule;    /* stat_density: "nrd0" (default) or "nrd" */
    int trim;               /* density: data range only (default: 0 for
                             * stat_density, 1 for violins)            */
    const char *scale;      /* stat_ydensity: "area", "count", "width" */
    const char *outline_type; /* ribbon/area/density: "both", "upper",
                               * "lower" or "full"                     */
    const char *method;     /* stat_smooth: "lm" or "loess"; NULL: auto */
    const char *formula;    /* stat_smooth: "y ~ x", "y ~ poly(x, k)"   */
    int se;                 /* stat_smooth: confidence band (default 1) */
    int fullrange;          /* stat_smooth: predict over the x scale    */
    const char *direction;  /* geom_step: "hv" (default), "vh", "mid"  */
    const char *sides;      /* geom_rug: any of "trbl" (default "bl")  */
    /* geom_label (ggplot2's label.padding / label.r in "lines" of the
     * label's font size, label.size in mm) */
    double label_padding;   /* space around the text (0.25)            */
    double label_r;         /* corner radius (0.15)                    */
    double label_size;      /* border width (0.25; 0 = no border)      */
    CcDoubles breaks;       /* stat_contour: levels (default: pretty)  */
    CcDoubles quantiles;    /* stat_ydensity: probabilities (0.25, 0.5, 0.75) */
    const char *quantile_colour, *quantile_color, *quantile_linetype; /* geom_violin */
    const char *whisker_colour, *whisker_color, *whisker_linetype;    /* geom_boxplot */
    const char *staple_colour, *staple_color, *staple_linetype;
    const char *median_colour, *median_color, *median_linetype;
    const char *box_colour, *box_color, *box_linetype;
    const char *border_colour, *border_color, *text_colour, *text_color; /* geom_label */
    CcDoubles h;            /* stat_density_2d: bandwidths (x, y); one
                             * value for both. Default: bandwidth.nrd */
    int contour;            /* stat_density_2d: contour lines (default 1) */
    const char *contour_var; /* "density" (default), "ndensity", "count" */
    const char *orientation; /* "x" or "y" (horizontal); NULL: detected */
    int pad;                /* stat_bin: empty bin at each end (default:
                             * on for geom_freqpoly only)              */
    int inherit_aes;        /* default 1 */
    int na_rm;
    int show_legend;        /* -1 = default (NA) */
} CcLayerArgs;

#define CC_LAYER_ARGS(...)                                                     \
    ((CcLayerArgs){ .alpha = CC_NA, .size = CC_NA, .linewidth = CC_NA,         \
                    .stroke = CC_NA, .shape = CC_NA, .hjust = CC_NA,           \
                    .vjust = CC_NA, .angle = CC_NA, .lineheight = CC_NA,       \
                    .width = CC_NA, .bins = CC_NA, .binwidth = CC_NA,          \
                    .height = CC_NA,                                           \
                    .boundary = CC_NA, .center = CC_NA, .xintercept = CC_NA,   \
                    .yintercept = CC_NA, .intercept = CC_NA, .slope = CC_NA,   \
                    .nudge_x = CC_NA, .nudge_y = CC_NA, .coef = CC_NA,         \
                    .notchwidth = CC_NA, .fatten = CC_NA,                      \
                    .outlier_shape = CC_NA, .outlier_size = CC_NA,             \
                    .outlier_stroke = CC_NA, .outlier_alpha = CC_NA,           \
                    .bw = CC_NA, .adjust = CC_NA, .n = CC_NA,                  \
                    .bounds = { CC_NA, CC_NA }, .draw_quantiles = { CC_NA },   \
                    .trim = -1, .level = CC_NA, .span = CC_NA, .se = 1,        \
                    .pad = -1, .label_padding = CC_NA, .label_r = CC_NA,       \
                    .label_size = CC_NA, .contour = 1,                                       \
                    .quantile_linewidth = CC_NA, .whisker_linewidth = CC_NA,   \
                    .staple_linewidth = CC_NA, .median_linewidth = CC_NA,      \
                    .box_linewidth = CC_NA, .staplewidth = CC_NA,              \
                    .inherit_aes = 1, .outliers = 1, .show_legend = -1,        \
                    ._cc = 0, __VA_ARGS__ })

/*
 * Annotations (ggplot2's annotate()): a layer from values instead of data,
 * not inheriting the plot mapping and not in the legend.
 *   ->annotate("text", .x = 4, .y = 25, .label = "Note")
 *   ->annotate("rect", .xmin = 3, .xmax = 4.2, .ymin = -INFINITY, .ymax = INFINITY,
 *              .alpha = 0.2, .fill = "blue")
 *   ->annotate("segment", .x = 2.5, .xend = 4, .y = 15, .yend = 25, .colour = "red")
 *   ->annotate("point", .xs = cc_c(2, 4), .ys = cc_c(20, 30), .size = 4)
 * Positions are single values (.x) or vectors (.xs = cc_c(...)); .labels =
 * cc_s(...) for several labels. Vectors of length 1 are recycled. Infinite
 * positions sit on the panel edges. The other fields are constants, as in
 * geom_*().
 */
typedef struct {
    double x, y, xmin, xmax, ymin, ymax, xend, yend;
    double alpha, size, linewidth, stroke, shape, hjust, vjust, angle, lineheight;
    double label_padding, label_r, label_size;
    int _cc;
    const char *geom;
    const char *label, *colour, *color, *fill, *linetype, *fontface;
    CcDoubles xs, ys, xmins, xmaxs, ymins, ymaxs, xends, yends;
    CcStrings labels;
    int na_rm;
} CcAnnotateArgs;
#define CC_ANNOTATE_ARGS(...)                                                  \
    ((CcAnnotateArgs){ .x = CC_NA, .y = CC_NA, .xmin = CC_NA, .xmax = CC_NA,   \
                       .ymin = CC_NA, .ymax = CC_NA, .xend = CC_NA,             \
                       .yend = CC_NA, .alpha = CC_NA, .size = CC_NA,            \
                       .linewidth = CC_NA, .stroke = CC_NA, .shape = CC_NA,     \
                       .hjust = CC_NA, .vjust = CC_NA, .angle = CC_NA,          \
                       .lineheight = CC_NA, .label_padding = CC_NA,             \
                       .label_r = CC_NA, .label_size = CC_NA, ._cc = 0,         \
                       __VA_ARGS__ })

/*
 * Position adjustments with parameters (ggplot2's position_*() functions).
 * They return a spec string for a layer's .position, which also accepts
 * a plain name ("identity", "stack", "fill", "dodge", "dodge2", "jitter",
 * "nudge"):
 *   geom_bar(.position = "dodge")
 *   geom_bar(.position = position_dodge(.preserve = "single"))
 *   geom_point(.position = position_dodge(0.75))       width is positional
 *   geom_boxplot(.position = position_dodge2(.padding = 0.2, .reverse = 1))
 *   geom_point(.position = position_jitter(0.2, 0, .seed = 42))
 * position_dodge(width, preserve = "total"|"single", reverse)
 * position_dodge2(width, preserve, padding = 0.1, reverse)
 * position_stack(.vjust = 1, .reverse) and position_fill(.vjust, .reverse)
 * position_jitter(width, height, seed): offsets from R's runif() after
 *     set.seed(seed), as ggplot2; without a seed ccplot uses seed 1
 *     (ggplot2 picks a random one)
 * position_nudge(.x, .y)
 * The string stays valid for the rest of the expression that creates it.
 */
typedef struct {
    int _cc;
    double width, height;
    double padding, vjust, x, y, seed;
    const char *preserve;
    int reverse;
} CcPositionArgs;
#define CC_POSITION_ARGS(...)                                                      ((CcPositionArgs){ .width = CC_NA, .height = CC_NA, .padding = CC_NA,                             .vjust = CC_NA, .x = CC_NA, .y = CC_NA, .seed = CC_NA,                         ._cc = 0, __VA_ARGS__ })
const char *cc_position_(const char *name, CcPositionArgs a);
#define cc_position_dodge(...) cc_position_("dodge", CC_POSITION_ARGS(__VA_ARGS__))
#define cc_position_dodge2(...) cc_position_("dodge2", CC_POSITION_ARGS(__VA_ARGS__))
#define cc_position_identity() "identity"
#define cc_position_stack(...) cc_position_("stack", CC_POSITION_ARGS(__VA_ARGS__))
#define cc_position_fill(...) cc_position_("fill", CC_POSITION_ARGS(__VA_ARGS__))
#define cc_position_jitter(...) cc_position_("jitter", CC_POSITION_ARGS(__VA_ARGS__))
#define cc_position_nudge(...) cc_position_("nudge", CC_POSITION_ARGS(__VA_ARGS__))

/*
 * Labels (ggplot2's labs(), xlab(), ylab(), ggtitle()). Fields left out keep
 * their current value; an empty string "" removes that title.
 *   labs(.title = "Fuel economy", .x = "Weight", .colour = "Cylinders")
 *   xlab("Weight (1000 lbs)")      ggtitle("Title", "Subtitle")
 */
typedef struct {
    int _cc;
    const char *title, *subtitle, *caption;
    const char *x, *y, *colour, *color, *fill, *size, *shape, *alpha, *linetype, *linewidth;
} CcLabsArgs;
typedef struct { int _cc; const char *label; } CcLabelArg;

/*
 * Continuous position scales (ggplot2's scale_x_continuous() & co):
 *   ->scale_x_continuous(.name = "Weight", .transform = "log10")
 *   ->scale_y_log10()   ->scale_x_sqrt()   ->scale_y_reverse()
 * .transform: "identity", "log10", "sqrt" or "reverse" (.trans: the older
 * name). Data are transformed before stats; breaks come from the transform
 * and are labelled with the original values. .name replaces the axis title
 * (it wins over labs()).
 */

/*
 * Label formatters (the scales package's label_*() functions), for the
 * .label_fn of continuous scales:
 *   ->scale_y_continuous(.label_fn = label_percent(.accuracy = 1))
 *   ->scale_x_continuous(.label_fn = label_dollar())
 * .accuracy: round to this (CC_NA: from the breaks), .scale: multiply first,
 * .prefix / .suffix, .big_mark (thousands), .decimal_mark; label_scientific
 * takes .digits. label_dollar shows cents only for fractional values below
 * .largest_with_cents.
 */
enum { CC_LABEL_DEFAULT = 0, CC_LABEL_NUMBER, CC_LABEL_COMMA, CC_LABEL_PERCENT, CC_LABEL_DOLLAR, CC_LABEL_SCIENTIFIC };
typedef struct {
    int kind_;
    double accuracy, scale;
    const char *prefix, *suffix, *big_mark, *decimal_mark;
    int digits;
    double largest_with_cents;
} CcLabelFn;

#define cc_label_number(...)                                                   \
    ((CcLabelFn){ .kind_ = CC_LABEL_NUMBER, .accuracy = CC_NA, .scale = 1, .big_mark = " ", __VA_ARGS__ })
#define cc_label_comma(...)                                                    \
    ((CcLabelFn){ .kind_ = CC_LABEL_COMMA, .accuracy = CC_NA, .scale = 1, .big_mark = ",", __VA_ARGS__ })
#define cc_label_percent(...)                                                  \
    ((CcLabelFn){ .kind_ = CC_LABEL_PERCENT, .accuracy = CC_NA, .scale = 100, .suffix = "%",  \
                  .big_mark = " ", __VA_ARGS__ })
#define cc_label_dollar(...)                                                   \
    ((CcLabelFn){ .kind_ = CC_LABEL_DOLLAR, .accuracy = CC_NA, .scale = 1, .prefix = "$",     \
                  .big_mark = ",", .largest_with_cents = 1e5, __VA_ARGS__ })
#define cc_label_scientific(...)                                               \
    ((CcLabelFn){ .kind_ = CC_LABEL_SCIENTIFIC, .scale = 1, .digits = 3, __VA_ARGS__ })

/* breaks = NULL / labels = NULL: none at all. */
#define CC_NO_BREAKS ((CcDoubles){ NULL, -1 })
#define CC_NO_LABELS ((CcStrings){ NULL, -1 })

/* expansion(mult, add): each a {lower, upper} pair, e.g.
 *   .expand = expansion(.mult = { 0, 0.05 })   .expand = expansion()  (none) */
typedef struct {
    int set_;
    double mult[2], add[2];
} CcExpansion;
#define cc_expansion(...) ((CcExpansion){ .set_ = 1, __VA_ARGS__ })

typedef struct {
    int _cc;
    const char *name;
    const char *transform, *trans;
    double limits[2];       /* data units; CC_NA = from the data */
    CcDoubles breaks;       /* data units; CC_NO_BREAKS for none */
    CcStrings labels;       /* one per break; CC_NO_LABELS for none */
    CcExpansion expand;     /* default: expansion(mult = 0.05) */
    CcLabelFn label_fn;     /* label formatter (default: plain numbers) */
} CcScaleContinuousArgs;

#define CC_SCALE_CONTINUOUS_ARGS(...)                                          \
    ((CcScaleContinuousArgs){ ._cc = 0, .limits = { CC_NA, CC_NA }, __VA_ARGS__ })

/*
 * Manual and identity scales for colour, fill, size, shape, linetype, alpha
 * and linewidth (ggplot2's scale_*_manual(), scale_*_identity()):
 *   ->scale_colour_manual(.values = cc_s("red", "blue", "darkgreen"))
 *   ->scale_shape_manual(.values = cc_s("16", "17", "15"), .name = "Cylinders")
 *   ->scale_fill_identity()       (the data are colours; no legend)
 * .values: one per level in order (numbers as strings for size, shape,
 * alpha, linewidth). .limits: the levels, in order (others become
 * .na_value); .breaks: the levels shown in the legend; .labels: one per
 * break. .guide: "legend" or "none" (identity scales: "none" by default).
 */
typedef struct {
    int _cc;
    const char *name;
    CcStrings values, limits, breaks, labels;
    const char *na_value;
    const char *guide;
} CcScaleManualArgs;

/*
 * Continuous colour scales (ggplot2's scale_colour_gradient() & co):
 *   ->scale_colour_gradient(.low = "white", .high = "darkred")
 *   ->scale_fill_gradient2(.midpoint = 20)            (red - white - blue)
 *   ->scale_fill_gradientn(.colours = cc_s("navy", "white", "orange"),
 *                          .values = cc_c(0, 0.3, 1))
 * Colours are interpolated in CIE Lab. .limits (CC_NA sides from the data;
 * values outside become .na_value), .breaks / .labels for the colour bar,
 * .guide: "colourbar" (default), "legend" or "none".
 */
typedef struct {
    int _cc;
    const char *name;
    const char *low, *mid, *high;
    double midpoint;
    CcStrings colours, colors;
    CcDoubles values;
    double limits[2];
    CcDoubles breaks;
    CcStrings labels;
    const char *na_value;
    const char *guide;
    CcLabelFn label_fn;     /* label formatter (default: plain numbers) */
} CcScaleGradientArgs;

#define CC_SCALE_GRADIENT_ARGS(...)                                            \
    ((CcScaleGradientArgs){ ._cc = 0, .limits = { CC_NA, CC_NA }, __VA_ARGS__ })

/*
 * ColorBrewer scales (ggplot2's scale_colour_brewer(), _distiller(),
 * _fermenter()):
 *   ->scale_fill_brewer(.palette = "Set1")                   discrete
 *   ->scale_colour_distiller(.palette = "Spectral")         continuous
 *   ->scale_fill_fermenter(.palette = "Greens", .direction = 1)  binned
 * .palette: a name, or an index within .type ("seq" default, "div",
 * "qual") as a string ("2"). .direction: 1 or -1 (default 1 for brewer, -1
 * for distiller and fermenter). Brewer takes discrete .limits / .breaks /
 * .labels; distiller and fermenter continuous ones.
 */
typedef struct {
    int _cc;
    const char *name;
    const char *type, *palette;
    int direction;
    CcStrings limits, breaks, labels;
    const char *na_value;
    const char *guide;
} CcScaleBrewerArgs;

typedef struct {
    int _cc;
    const char *name;
    const char *type, *palette;
    int direction;
    CcDoubles values;
    double limits[2];
    CcDoubles breaks;
    CcStrings labels;
    const char *na_value;
    const char *guide;
    CcLabelFn label_fn;     /* label formatter (default: plain numbers) */
} CcScaleDistillerArgs;

#define CC_SCALE_DISTILLER_ARGS(...)                                           \
    ((CcScaleDistillerArgs){ ._cc = 0, .limits = { CC_NA, CC_NA }, __VA_ARGS__ })

/*
 * Viridis scales (ggplot2's scale_colour_viridis_d(), _c(), _b()):
 *   ->scale_fill_viridis_d(.option = "magma")
 *   ->scale_colour_viridis_c(.begin = 0.1, .end = 0.9, .direction = -1)
 * .option: "A".."H" or "magma", "inferno", "plasma", "viridis" (default),
 * "cividis", "rocket", "mako", "turbo". _d takes discrete limits / breaks /
 * labels, _c and _b continuous ones (_b bins the data).
 */
typedef struct {
    int _cc;
    const char *name;
    double alpha, begin, end;
    int direction;
    const char *option;
    CcStrings limits, breaks, labels;
    const char *na_value;
    const char *guide;
} CcScaleViridisDArgs;

typedef struct {
    int _cc;
    const char *name;
    double alpha, begin, end;
    int direction;
    const char *option;
    CcDoubles values;
    double limits[2];
    CcDoubles breaks;
    CcStrings labels;
    const char *na_value;
    const char *guide;
    CcLabelFn label_fn;     /* label formatter (default: plain numbers) */
} CcScaleViridisCArgs;

#define CC_SCALE_VIRIDIS_D_ARGS(...)                                           \
    ((CcScaleViridisDArgs){ ._cc = 0, .alpha = 1, .end = 1, __VA_ARGS__ })
#define CC_SCALE_VIRIDIS_C_ARGS(...)                                           \
    ((CcScaleViridisCArgs){ ._cc = 0, .alpha = 1, .end = 1, .limits = { CC_NA, CC_NA }, __VA_ARGS__ })

/*
 * Date and date-time position scales (scale_x_date(), scale_x_datetime()).
 * Date columns get them by default; these set their options:
 *   ->scale_x_date(.date_breaks = "5 years", .date_labels = "%Y")
 *   ->scale_x_datetime(.limits = cc_s("2024-03-01", "2024-03-02 12:00"))
 * .date_breaks / .date_minor_breaks: "N secs|mins|hours|days|weeks|months|years";
 * .date_labels: a strftime format (%Y %y %m %d %e %b %B %a %A %j %H %I %p %M
 * %S %F %T); .breaks / .limits: ISO dates or date-times as strings (CC_NA
 * or NULL ends of limits come from the data); .labels: one per break.
 */
typedef struct {
    int _cc;
    const char *name;
    const char *date_breaks, *date_minor_breaks, *date_labels;
    CcStrings limits, breaks, labels;
    CcExpansion expand;
} CcScaleDateArgs;

/*
 * Discrete position scales (scale_x_discrete()):
 *   ->scale_x_discrete(.limits = cc_s("r", "f", "4"), .labels = cc_s("rear", "front", "4wd"))
 * .limits: the levels shown, in order (others are dropped); .breaks: the
 * levels that get a tick; .labels: one per break (default: every level).
 */
typedef struct {
    int _cc;
    const char *name;
    CcStrings limits, breaks, labels;
    CcExpansion expand;     /* default: expansion(add = 0.6) */
} CcScaleDiscreteArgs;
typedef struct { int _cc; const char *label, *subtitle; } CcTitleArgs; /* ggtitle(label, subtitle) */

/*
 * coord_cartesian(.xlim = {lo, hi}, .ylim = {lo, hi}, .expand = 0): zooms
 * without dropping data (stats see every row); limits left out follow the
 * data. expand = 0 removes the default expansion.
 * coord_flip(...) draws x vertically; coord_fixed(.ratio = r, ...) (or
 * coord_equal()) makes one y unit as long as r x units on screen, the
 * panels keeping that shape and the plot centred in the image.
 * coord_transform(.x = "log10", .y = "sqrt", ...) transforms positions
 * after the statistics: breaks stay those of the untransformed scale and
 * straight lines bend. coord_trans() is its deprecated name (ggplot2 4.0
 * renamed it).
 * coord_polar(.theta = "x", .start = 0, .direction = 1): the theta
 * position runs clockwise from 12 o'clock, the other is the radius; bars
 * become wedges (a pie with .theta = "y" and geom_bar(.width = 1)).
 * coord_radial(.theta, .start, .end, .inner_radius, .expand, .reverse,
 * .r_axis_inside, .thetalim, .rlim) is ggplot2's newer polar system:
 * scales expand as usual, the theta axis has ticks outside the circle,
 * partial arcs and donuts are possible, and nothing is clipped.
 */
typedef struct {
    double xlim[2], ylim[2];
    int expand;
    int _cc;
    double ratio;   /* coord_fixed(): y units per x unit on screen (1) */
    const char *x, *y; /* coord_transform(): "identity", "log10", "sqrt", "reverse" */
    const char *theta; /* coord_polar(): "x" (default) or "y" */
    double start;      /* coord_polar(): offset of the start from 12 o'clock, radians */
    double direction;  /* coord_polar(): 1 clockwise, -1 anticlockwise */
    /* coord_radial(): end angle (NA: start + 2 pi), inner radius (0 to 1 of
     * the outer one), r axis inside the panel (NA: when the arc is not a
     * full circle), reverse "none", "theta", "r" or "thetar", and limits */
    double end, inner_radius, r_axis_inside;
    const char *reverse;
    double thetalim[2], rlim[2];
    int deprecated_; /* private: set by deprecated names (CC_COORD_ARGS_DEPRECATED_) */
} CcCoordArgs;
#define CC_COORD_ARGS(...)                                                     \
    ((CcCoordArgs){ .xlim = { CC_NA, CC_NA }, .ylim = { CC_NA, CC_NA },        \
                    .thetalim = { CC_NA, CC_NA }, .rlim = { CC_NA, CC_NA },     \
                    .expand = 1, ._cc = 0, __VA_ARGS__ })
/* the same for a deprecated name: `dep` is a CC_DEPRECATED_TYPE, whose size
 * (non-zero) goes in deprecated_ so that the compiler warns and errors name
 * the old function (set before ._cc: positional arguments keep their places) */
#define CC_COORD_ARGS_DEPRECATED_(dep, ...)                                     \
    ((CcCoordArgs){ .xlim = { CC_NA, CC_NA }, .ylim = { CC_NA, CC_NA },        \
                    .thetalim = { CC_NA, CC_NA }, .rlim = { CC_NA, CC_NA },     \
                    .expand = 1, .deprecated_ = (int)sizeof(dep), ._cc = 0, __VA_ARGS__ })
CC_DEPRECATED_TYPE(cc_deprecated_coord_trans_, "coord_trans() is deprecated: use coord_transform()");

/*
 * Axis guides (ggplot2's guide_axis()), set with guides():
 *   ->guides(.x = guide_axis(.angle = 45))
 *   ->guides(.x = guide_axis(.n_dodge = 2), .y = guide_axis(.check_overlap = 1))
 * angle: rotates the labels and picks their justification so that they end
 *        at the tick (ggplot2's label_angle_heuristic).
 * n_dodge: spreads labels over that many rows (columns for y).
 * check_overlap: drops labels that would overlap, keeping the first, the
 *        last and then labels in between, in ggplot2's priority order.
 */
typedef struct {
    double angle, n_dodge;
    int check_overlap;
    int set_; /* private: marks a given guide */
    int _cc;
} CcGuideAxis;
#define guide_axis(...)                                                        \
    ((CcGuideAxis){ .angle = CC_NA, .n_dodge = CC_NA, .set_ = 1, ._cc = 0, __VA_ARGS__ })
/*
 * Legend guides (ggplot2's guide_legend(), guide_colourbar(),
 * guide_coloursteps(), guide_none()), set with guides() per aesthetic:
 *   ->guides(.colour = guide_legend(.ncol = 2, .reverse = 1, .title = "Class"))
 *   ->guides(.fill = guide_colourbar(.reverse = 1), .size = guide_none())
 *   ->guides(.shape = guide_legend(.order = 1), .colour = guide_legend(.order = 2))
 * title: replaces the legend title (it wins over labs() and the scale name).
 * nrow, ncol: the key grid (default: one column, or rows of 5 when
 *        horizontal). Keys fill columns first; theme(.legend_byrow = 1)
 *        fills rows first (ggplot2 3.5 moved byrow from the guide to the
 *        theme).
 * reverse: keys (or the bar) in reverse order.
 * order: legends with order 1, 2, ... come first, in that order.
 * guide_legend() on a continuous colour scale shows keys instead of a bar.
 * guides() wins over a scale's .guide.
 */
typedef struct {
    const char *type_; /* private: set by the guide_*() macros */
    const char *title;
    double nrow, ncol, order;
    int reverse;
    int _cc;
} CcGuide;
#define guide_legend(...)                                                      \
    ((CcGuide){ .type_ = "legend", .nrow = CC_NA, .ncol = CC_NA, .order = CC_NA, \
                ._cc = 0, __VA_ARGS__ })
#define guide_colourbar(...)                                                   \
    ((CcGuide){ .type_ = "colourbar", .nrow = CC_NA, .ncol = CC_NA,            \
                .order = CC_NA, ._cc = 0, __VA_ARGS__ })
#define guide_colorbar(...) guide_colourbar(__VA_ARGS__)
#define guide_coloursteps(...)                                                 \
    ((CcGuide){ .type_ = "coloursteps", .nrow = CC_NA, .ncol = CC_NA,          \
                .order = CC_NA, ._cc = 0, __VA_ARGS__ })
#define guide_colorsteps(...) guide_coloursteps(__VA_ARGS__)
#define guide_none()                                                           \
    ((CcGuide){ .type_ = "none", .nrow = CC_NA, .ncol = CC_NA, .order = CC_NA })

typedef struct {
    int _cc;
    CcGuideAxis x, y;
    CcGuide colour, color, fill, size, shape, alpha, linetype, linewidth;
} CcGuidesArgs;

/*
 * Complete themes (ggplot2 3.5): theme_grey(), theme_bw(), theme_minimal(),
 * theme_classic(), theme_light(), theme_dark(), theme_void(). They replace
 * the whole theme. base_size may be given positionally:
 *   ->theme_bw(14)   ->theme_minimal(.base_size = 12, .base_line_size = 0.4)
 */
typedef struct {
    int _cc;
    double base_size, base_line_size, base_rect_size;
    /* ggplot2 4.0: the foreground ("black"), background ("white") and
     * accent ("#3366FF") colours that theme elements and geom defaults are
     * mixed from, e.g. theme_grey(.ink = "white", .paper = "grey20") */
    const char *ink, *paper, *accent;
} CcThemeBaseArgs;
#define CC_THEME_BASE_ARGS(...)                                                \
    ((CcThemeBaseArgs){ .base_size = CC_NA, .base_line_size = CC_NA,           \
                        .base_rect_size = CC_NA, ._cc = 0, __VA_ARGS__ })

/*
 * Theme elements for theme() (ggplot2's element_text(), element_line(),
 * element_rect(), element_blank(), rel()):
 *   element_text(.size = rel(1.2), .face = "bold", .colour = "grey20",
 *                .angle = 45, .hjust = 1, .margin = { 5, 0, 0, 0 })
 *   element_line(.colour = "grey80", .linewidth = 0.3, .linetype = "dashed")
 *   element_rect(.fill = "white", .colour = "black")
 * Fields left out are inherited. Sizes are points, line widths are ggplot
 * linewidth units (mm), margins are top, right, bottom, left in points.
 * rel(x) makes a size or line width relative to the parent element.
 */
typedef struct {
    double size, linewidth, hjust, vjust, angle, lineheight;
    double margin[4];
    int kind_;          /* private: 0 not given, 1 text, 2 line, 3 rect, 4 blank */
    int inherit_blank;
    const char *colour, *color, *fill, *linetype, *face, *lineend;
    int _cc;
} CcElement;
#define CC_ELEMENT_(k, ...)                                                    \
    ((CcElement){ .size = CC_NA, .linewidth = CC_NA, .hjust = CC_NA,           \
                  .vjust = CC_NA, .angle = CC_NA, .lineheight = CC_NA,         \
                  .margin = { CC_NA, CC_NA, CC_NA, CC_NA }, .kind_ = k,        \
                  ._cc = 0, __VA_ARGS__ })
#define cc_element_text(...) CC_ELEMENT_(1, __VA_ARGS__)
#define cc_element_line(...) CC_ELEMENT_(2, __VA_ARGS__)
#define cc_element_rect(...) CC_ELEMENT_(3, __VA_ARGS__)
#define cc_element_blank() ((CcElement){ .kind_ = 4 })
/* relative size: encoded as a negative value (real sizes are never negative) */
#define cc_rel(x) (-(double)(x))

/*
 * theme(): modifies the current theme, as `+ theme(...)` does in ggplot2.
 * Element fields use ggplot2's names with '.' written '_':
 *   ->theme(.axis_text_x = element_text(.angle = 45, .hjust = 1),
 *           .panel_grid_minor = element_blank(), .legend_position = "bottom")
 * Given elements are merged into the current ones; settings left out keep
 * their value.
 */
typedef struct {
    int _cc;
    /* elements, in the order of the theme tree */
    CcElement line, rect, text, title;
    CcElement axis_line, axis_line_x, axis_line_y;
    CcElement axis_text, axis_text_x, axis_text_y;
    CcElement axis_ticks, axis_ticks_x, axis_ticks_y;
    CcElement axis_title, axis_title_x, axis_title_y;
    CcElement legend_background, legend_key, legend_text, legend_title;
    CcElement panel_background, panel_border;
    CcElement panel_grid, panel_grid_major, panel_grid_minor;
    CcElement panel_grid_major_x, panel_grid_major_y, panel_grid_minor_x, panel_grid_minor_y;
    CcElement plot_background, plot_title, plot_subtitle, plot_caption;
    CcElement strip_background, strip_text, strip_text_x, strip_text_y;
    /* settings */
    const char *legend_position;      /* "right", "left", "top", "bottom", "none", "inside" */
    double legend_position_inside[2]; /* npc; implies legend_position = "inside" */
    const char *legend_direction;     /* "vertical", "horizontal" */
    int legend_byrow;                 /* 1: legend keys fill rows first; 0: columns (the default) */
    const char *plot_title_position;  /* title and subtitle across "panel" (the
                                       * panels) or "plot" (the whole plot) */
    const char *plot_caption_position; /* the caption: "panel" or "plot" */
    double legend_key_size, legend_spacing, legend_box_spacing, axis_ticks_length; /* pt */
    double plot_margin[4], legend_margin[4];                                     /* pt */
} CcThemeArgs;
#define CC_THEME_ARGS(...)                                                     \
    ((CcThemeArgs){ .legend_position_inside = { CC_NA, CC_NA }, .legend_byrow = -1, \
                    .legend_key_size = CC_NA, .legend_spacing = CC_NA,         \
                    .legend_box_spacing = CC_NA, .axis_ticks_length = CC_NA,   \
                    .plot_margin = { CC_NA, CC_NA, CC_NA, CC_NA },             \
                    .legend_margin = { CC_NA, CC_NA, CC_NA, CC_NA },           \
                    ._cc = 0, __VA_ARGS__ })

/*
 * Facets (ggplot2's facet_wrap(), facet_grid()). The formula is positional:
 *   ->facet_wrap("~ class")   ->facet_wrap("~ cyl + drv", .ncol = 3)
 *   ->facet_grid("drv ~ cyl") ->facet_grid(". ~ year", .scales = "free_x")
 * scales: "fixed" (default), "free", "free_x", "free_y".
 */
typedef struct {
    int _cc;
    const char *facets;
    int nrow, ncol;      /* 0 = automatic */
    const char *scales;
} CcFacetWrapArgs;
typedef struct {
    int _cc;
    const char *rows;    /* the formula "rows ~ cols" */
    const char *scales;
} CcFacetGridArgs;

/*
 * SVG output: the same drawing as render(), as an SVG 1.1 document with
 * native paths, clip paths, selectable text (Liberation Sans, laid out with
 * ccplot's metrics) and geom_raster as an embedded PNG.
 *   ->save_svg("plot.svg", 800, 600)              0 on success
 *   char *svg = ...->render_svg(800, 600);       free with cc_string_free()
 * width and height are in pixels at .dpi (96); .text_as_paths = 1 writes
 * glyph outlines instead of text (exact, not selectable).
 */
typedef struct {
    int _cc;
    const char *path;
    int width, height;
    double dpi;
    int text_as_paths;
} CcSvgSaveArgs;
typedef struct {
    int _cc;
    int width, height;
    double dpi;
    int text_as_paths;
} CcSvgArgs;
#define CC_SVG_SAVE_ARGS(...) ((CcSvgSaveArgs){ .dpi = 96, ._cc = 0, __VA_ARGS__ })
#define CC_SVG_ARGS(...) ((CcSvgArgs){ .dpi = 96, ._cc = 0, __VA_ARGS__ })

/*
 * PDF output (PDF 1.4, one page): the same drawing as render(), with
 * vector paths, transparency, selectable text in the embedded Liberation
 * Sans faces (subsets) and geom_raster as an image.
 *   ->save_pdf("plot.pdf", 800, 600)     0 on success
 * width and height are in pixels at .dpi (96); the page is that size in
 * points (800 x 600 px at 96 dpi: 600 x 450 pt).
 */
typedef struct {
    int _cc;
    const char *path;
    int width, height;
    double dpi;
} CcPdfSaveArgs;
#define CC_PDF_SAVE_ARGS(...) ((CcPdfSaveArgs){ .dpi = 96, ._cc = 0, __VA_ARGS__ })

/*
 * ggsave(): writes the plot at a physical size, the format from the file
 * extension (.png, .svg, .pdf) or .device:
 *   ->ggsave("fig1.pdf", 6, 4)                        6 x 4 in
 *   ->ggsave("fig1.png", 15, 10, .units = "cm", .dpi = 600)
 *   ->ggsave("web.svg", 800, 600, .units = "px", .dpi = 96)
 * units: "in" (default), "cm", "mm" or "px" (pixels at dpi); dpi: 300 by
 * default. Text and line sizes are in points whatever the size and dpi: a
 * PNG gets width * dpi pixels (and records its dpi), a PDF page and an SVG
 * document get the physical size. width and height default to 7 in.
 */
typedef struct {
    int _cc;
    const char *filename;
    double width, height;
    const char *units;
    double dpi;
    const char *device; /* "png", "svg", "pdf"; NULL: the extension */
    int text_as_paths;  /* SVG only */
    int compression;    /* PNG only: zlib level 0..9; -1 (default): 6 */
} CcGgsaveArgs;
#define CC_GGSAVE_ARGS(...)                                                    \
    ((CcGgsaveArgs){ .width = CC_NA, .height = CC_NA, .dpi = 300,              \
                     .compression = -1, ._cc = 0, __VA_ARGS__ })

/* Frees a string returned by ccplot (render_svg()). NULL is ignored. */
void cc_string_free(char *s);

/*
 * Plot methods (fluent; they act on the current plot). See the short names
 * below for the ggplot2-style spellings.
 */
#define CC_PLOT_METHODS(M)                                                     \
    M(CcPlot *, keep, (void), CC_PLOT_SINK)                                    \
    M(CcPlot *, threads, (int n), CC_PLOT_SINK)                                \
    M(CcPlot *, geom_point_, (CcLayerArgs a), CC_PLOT_SINK)                    \
    M(CcPlot *, geom_line_, (CcLayerArgs a), CC_PLOT_SINK)                     \
    M(CcPlot *, geom_path_, (CcLayerArgs a), CC_PLOT_SINK)                     \
    M(CcPlot *, geom_col_, (CcLayerArgs a), CC_PLOT_SINK)                      \
    M(CcPlot *, geom_bar_, (CcLayerArgs a), CC_PLOT_SINK)                      \
    M(CcPlot *, geom_histogram_, (CcLayerArgs a), CC_PLOT_SINK)                \
    M(CcPlot *, geom_area_, (CcLayerArgs a), CC_PLOT_SINK)                     \
    M(CcPlot *, geom_text_, (CcLayerArgs a), CC_PLOT_SINK)                     \
    M(CcPlot *, geom_label_, (CcLayerArgs a), CC_PLOT_SINK)                    \
    M(CcPlot *, geom_hline_, (CcLayerArgs a), CC_PLOT_SINK)                    \
    M(CcPlot *, geom_vline_, (CcLayerArgs a), CC_PLOT_SINK)                    \
    M(CcPlot *, geom_abline_, (CcLayerArgs a), CC_PLOT_SINK)                   \
    M(CcPlot *, geom_boxplot_, (CcLayerArgs a), CC_PLOT_SINK)                  \
    M(CcPlot *, geom_density_, (CcLayerArgs a), CC_PLOT_SINK)                  \
    M(CcPlot *, geom_violin_, (CcLayerArgs a), CC_PLOT_SINK)                   \
    M(CcPlot *, geom_ribbon_, (CcLayerArgs a), CC_PLOT_SINK)                   \
    M(CcPlot *, geom_smooth_, (CcLayerArgs a), CC_PLOT_SINK)                   \
    M(CcPlot *, geom_errorbar_, (CcLayerArgs a), CC_PLOT_SINK)                 \
    M(CcPlot *, geom_linerange_, (CcLayerArgs a), CC_PLOT_SINK)                \
    M(CcPlot *, geom_pointrange_, (CcLayerArgs a), CC_PLOT_SINK)               \
    M(CcPlot *, geom_crossbar_, (CcLayerArgs a), CC_PLOT_SINK)                 \
    M(CcPlot *, geom_segment_, (CcLayerArgs a), CC_PLOT_SINK)                  \
    M(CcPlot *, geom_rect_, (CcLayerArgs a), CC_PLOT_SINK)                     \
    M(CcPlot *, geom_step_, (CcLayerArgs a), CC_PLOT_SINK)                     \
    M(CcPlot *, geom_freqpoly_, (CcLayerArgs a), CC_PLOT_SINK)                 \
    M(CcPlot *, geom_jitter_, (CcLayerArgs a), CC_PLOT_SINK)                   \
    M(CcPlot *, geom_tile_, (CcLayerArgs a), CC_PLOT_SINK)                     \
    M(CcPlot *, geom_raster_, (CcLayerArgs a), CC_PLOT_SINK)                   \
    M(CcPlot *, geom_rug_, (CcLayerArgs a), CC_PLOT_SINK)                      \
    M(CcPlot *, geom_contour_, (CcLayerArgs a), CC_PLOT_SINK)                  \
    M(CcPlot *, geom_density_2d_, (CcLayerArgs a), CC_PLOT_SINK)               \
    M(CcPlot *, geom_bin_2d_, (CcLayerArgs a), CC_PLOT_SINK)                   \
    M(CcPlot *, geom_hex_, (CcLayerArgs a), CC_PLOT_SINK)                      \
    M(CcPlot *, labs_, (CcLabsArgs a), CC_PLOT_SINK)                           \
    M(CcPlot *, xlab_, (CcLabelArg a), CC_PLOT_SINK)                           \
    M(CcPlot *, scale_x_continuous_, (CcScaleContinuousArgs a), CC_PLOT_SINK)  \
    M(CcPlot *, scale_y_continuous_, (CcScaleContinuousArgs a), CC_PLOT_SINK)  \
    M(CcPlot *, scale_x_log10_, (CcScaleContinuousArgs a), CC_PLOT_SINK)       \
    M(CcPlot *, scale_y_log10_, (CcScaleContinuousArgs a), CC_PLOT_SINK)       \
    M(CcPlot *, scale_x_sqrt_, (CcScaleContinuousArgs a), CC_PLOT_SINK)        \
    M(CcPlot *, scale_y_sqrt_, (CcScaleContinuousArgs a), CC_PLOT_SINK)        \
    M(CcPlot *, scale_x_reverse_, (CcScaleContinuousArgs a), CC_PLOT_SINK)     \
    M(CcPlot *, scale_y_reverse_, (CcScaleContinuousArgs a), CC_PLOT_SINK)     \
    M(CcPlot *, scale_x_discrete_, (CcScaleDiscreteArgs a), CC_PLOT_SINK)      \
    M(CcPlot *, scale_y_discrete_, (CcScaleDiscreteArgs a), CC_PLOT_SINK)      \
    M(CcPlot *, scale_x_date_, (CcScaleDateArgs a), CC_PLOT_SINK)              \
    M(CcPlot *, scale_y_date_, (CcScaleDateArgs a), CC_PLOT_SINK)              \
    M(CcPlot *, scale_x_datetime_, (CcScaleDateArgs a), CC_PLOT_SINK)          \
    M(CcPlot *, scale_y_datetime_, (CcScaleDateArgs a), CC_PLOT_SINK)          \
    M(CcPlot *, scale_colour_viridis_d_, (CcScaleViridisDArgs a), CC_PLOT_SINK)                         \
    M(CcPlot *, scale_fill_viridis_d_, (CcScaleViridisDArgs a), CC_PLOT_SINK)                           \
    M(CcPlot *, scale_colour_viridis_c_, (CcScaleViridisCArgs a), CC_PLOT_SINK)                         \
    M(CcPlot *, scale_fill_viridis_c_, (CcScaleViridisCArgs a), CC_PLOT_SINK)                           \
    M(CcPlot *, scale_colour_viridis_b_, (CcScaleViridisCArgs a), CC_PLOT_SINK)                         \
    M(CcPlot *, scale_fill_viridis_b_, (CcScaleViridisCArgs a), CC_PLOT_SINK)                           \
    M(CcPlot *, scale_colour_brewer_, (CcScaleBrewerArgs a), CC_PLOT_SINK)           \
    M(CcPlot *, scale_fill_brewer_, (CcScaleBrewerArgs a), CC_PLOT_SINK)             \
    M(CcPlot *, scale_colour_distiller_, (CcScaleDistillerArgs a), CC_PLOT_SINK)     \
    M(CcPlot *, scale_fill_distiller_, (CcScaleDistillerArgs a), CC_PLOT_SINK)       \
    M(CcPlot *, scale_colour_fermenter_, (CcScaleDistillerArgs a), CC_PLOT_SINK)     \
    M(CcPlot *, scale_fill_fermenter_, (CcScaleDistillerArgs a), CC_PLOT_SINK)       \
    M(CcPlot *, scale_colour_gradient_, (CcScaleGradientArgs a), CC_PLOT_SINK)         \
    M(CcPlot *, scale_fill_gradient_, (CcScaleGradientArgs a), CC_PLOT_SINK)           \
    M(CcPlot *, scale_colour_gradient2_, (CcScaleGradientArgs a), CC_PLOT_SINK)        \
    M(CcPlot *, scale_fill_gradient2_, (CcScaleGradientArgs a), CC_PLOT_SINK)          \
    M(CcPlot *, scale_colour_gradientn_, (CcScaleGradientArgs a), CC_PLOT_SINK)        \
    M(CcPlot *, scale_fill_gradientn_, (CcScaleGradientArgs a), CC_PLOT_SINK)          \
    M(CcPlot *, scale_colour_continuous_, (CcScaleGradientArgs a), CC_PLOT_SINK)       \
    M(CcPlot *, scale_fill_continuous_, (CcScaleGradientArgs a), CC_PLOT_SINK)         \
    M(CcPlot *, scale_colour_manual_, (CcScaleManualArgs a), CC_PLOT_SINK)          \
    M(CcPlot *, scale_fill_manual_, (CcScaleManualArgs a), CC_PLOT_SINK)            \
    M(CcPlot *, scale_size_manual_, (CcScaleManualArgs a), CC_PLOT_SINK)            \
    M(CcPlot *, scale_shape_manual_, (CcScaleManualArgs a), CC_PLOT_SINK)           \
    M(CcPlot *, scale_linetype_manual_, (CcScaleManualArgs a), CC_PLOT_SINK)        \
    M(CcPlot *, scale_alpha_manual_, (CcScaleManualArgs a), CC_PLOT_SINK)           \
    M(CcPlot *, scale_linewidth_manual_, (CcScaleManualArgs a), CC_PLOT_SINK)       \
    M(CcPlot *, scale_colour_identity_, (CcScaleManualArgs a), CC_PLOT_SINK)        \
    M(CcPlot *, scale_fill_identity_, (CcScaleManualArgs a), CC_PLOT_SINK)          \
    M(CcPlot *, scale_size_identity_, (CcScaleManualArgs a), CC_PLOT_SINK)          \
    M(CcPlot *, scale_shape_identity_, (CcScaleManualArgs a), CC_PLOT_SINK)         \
    M(CcPlot *, scale_linetype_identity_, (CcScaleManualArgs a), CC_PLOT_SINK)      \
    M(CcPlot *, scale_alpha_identity_, (CcScaleManualArgs a), CC_PLOT_SINK)         \
    M(CcPlot *, scale_linewidth_identity_, (CcScaleManualArgs a), CC_PLOT_SINK)     \
    M(CcPlot *, ylab_, (CcLabelArg a), CC_PLOT_SINK)                           \
    M(CcPlot *, ggtitle_, (CcTitleArgs a), CC_PLOT_SINK)                       \
    M(CcPlot *, annotate_, (CcAnnotateArgs a), CC_PLOT_SINK)                   \
    M(CcPlot *, coord_cartesian_, (CcCoordArgs a), CC_PLOT_SINK)               \
    M(CcPlot *, coord_flip_, (CcCoordArgs a), CC_PLOT_SINK)                    \
    M(CcPlot *, coord_fixed_, (CcCoordArgs a), CC_PLOT_SINK)                   \
    M(CcPlot *, coord_transform_, (CcCoordArgs a), CC_PLOT_SINK)               \
    M(CcPlot *, coord_polar_, (CcCoordArgs a), CC_PLOT_SINK)                   \
    M(CcPlot *, coord_radial_, (CcCoordArgs a), CC_PLOT_SINK)                  \
    M(CcPlot *, guides_, (CcGuidesArgs a), CC_PLOT_SINK)                       \
    M(CcPlot *, theme_grey_, (CcThemeBaseArgs a), CC_PLOT_SINK)                \
    M(CcPlot *, theme_, (CcThemeArgs a), CC_PLOT_SINK)                         \
    M(CcPlot *, theme_bw_, (CcThemeBaseArgs a), CC_PLOT_SINK)                  \
    M(CcPlot *, theme_minimal_, (CcThemeBaseArgs a), CC_PLOT_SINK)             \
    M(CcPlot *, theme_classic_, (CcThemeBaseArgs a), CC_PLOT_SINK)             \
    M(CcPlot *, theme_light_, (CcThemeBaseArgs a), CC_PLOT_SINK)               \
    M(CcPlot *, theme_dark_, (CcThemeBaseArgs a), CC_PLOT_SINK)                \
    M(CcPlot *, theme_void_, (CcThemeBaseArgs a), CC_PLOT_SINK)                \
    M(CcPlot *, facet_wrap_, (CcFacetWrapArgs a), CC_PLOT_SINK)                \
    M(CcPlot *, facet_grid_, (CcFacetGridArgs a), CC_PLOT_SINK)                \
    M(CcImage *, render, (int width, int height), NULL)                        \
    M(CcImage *, render_dpi, (int width, int height, double dpi), NULL)        \
    M(int, save_png, (const char *path, int width, int height), -1)            \
    M(char *, render_svg_, (CcSvgArgs a), NULL)                                \
    M(int, save_svg_, (CcSvgSaveArgs a), -1)                                   \
    M(int, save_pdf_, (CcPdfSaveArgs a), -1)                                   \
    M(int, ggsave_, (CcGgsaveArgs a), -1)

/*
 * ->render(width, height) draws the plot at 96 dpi and returns a new image
 * (free it with cc_image_free), or NULL on error (see ccplot_last_error()).
 * ->render_dpi(width, height, dpi) scales text, points and lines with dpi.
 * A plot that was not kept (no ->$$) is freed by render, so a one-shot
 * chain needs no cleanup:
 *   Image *img = ccplot(mtcars, aes("wt", "mpg"))->geom_point()->render(800, 600);
 */

struct CcPlot {
    CcObj obj;
    CcPlot *(*bind)(CcPlot *self);
    CC_PLOT_METHODS(CC_METHOD_MEMBER)
    struct cc_plot_impl *impl_; /* private */
};

/* Creates a plot (ephemeral; becomes the current plot). Takes ownership of
 * an ephemeral data frame, and shares a kept one. */
CcPlot *cc_ccplot_(CcPlotArgs a);
#define cc_ccplot(...) cc_ccplot_(CC_ARGS(CcPlotArgs, __VA_ARGS__))

/* Releases a plot (also fine for one that was never kept). */
void ccplot_free(CcPlot *p);

/* ------------------------------------------------------------------------ */
/* Short names (define CCPLOT_NO_SHORT_NAMES to disable)                     */
/* ------------------------------------------------------------------------ */
#ifndef CCPLOT_NO_SHORT_NAMES
typedef CcImage Image;
#define image_new      cc_image_new
#define image_free     cc_image_free
#define image_save_png cc_image_save_png
#define image_convert cc_image_convert

typedef CcDataFrame DataFrame;
#define df_new cc_df_new
#define df_free cc_df_free
#define col_d(...) col_d_(CC_ARGS(CcColNumArgs, __VA_ARGS__))
#define col_i(...) col_i_(CC_ARGS(CcColIntArgs, __VA_ARGS__))
#define col_s(...) col_s_(CC_ARGS(CcColStrArgs, __VA_ARGS__))
#define col_date(...) col_date_(CC_ARGS(CcColStrArgs, __VA_ARGS__))
#define col_datetime(...) col_datetime_(CC_ARGS(CcColStrArgs, __VA_ARGS__))
#define col_f(...) col_f_(CC_ARGS(CcColFactorArgs, __VA_ARGS__))
#define rownames(...) rownames_(CC_ARGS(CcRownamesArgs, __VA_ARGS__))
#define read_csv(...) cc_read_csv(__VA_ARGS__)
#define df_from_csv(...) cc_read_csv(__VA_ARGS__)

typedef CcPlot Plot;
#define ccplot(...) cc_ccplot(__VA_ARGS__)
#define aes(...) CC_ARGS(CcAes, __VA_ARGS__)
#define geom_point(...) geom_point_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_line(...) geom_line_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_path(...) geom_path_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_col(...) geom_col_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_bar(...) geom_bar_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_histogram(...) geom_histogram_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_area(...) geom_area_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_text(...) geom_text_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_label(...) geom_label_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_hline(...) geom_hline_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_vline(...) geom_vline_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_abline(...) geom_abline_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_boxplot(...) geom_boxplot_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_density(...) geom_density_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_violin(...) geom_violin_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_ribbon(...) geom_ribbon_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_smooth(...) geom_smooth_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_errorbar(...) geom_errorbar_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_linerange(...) geom_linerange_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_pointrange(...) geom_pointrange_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_crossbar(...) geom_crossbar_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_segment(...) geom_segment_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_rect(...) geom_rect_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_step(...) geom_step_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_freqpoly(...) geom_freqpoly_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_jitter(...) geom_jitter_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_tile(...) geom_tile_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_raster(...) geom_raster_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_rug(...) geom_rug_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_contour(...) geom_contour_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_density_2d(...) geom_density_2d_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_bin_2d(...) geom_bin_2d_(CC_LAYER_ARGS(__VA_ARGS__))
#define geom_hex(...) geom_hex_(CC_LAYER_ARGS(__VA_ARGS__))
#define labs(...) labs_(CC_ARGS(CcLabsArgs, __VA_ARGS__))
#define xlab(...) xlab_(CC_ARGS(CcLabelArg, __VA_ARGS__))
#define scale_x_continuous(...) scale_x_continuous_(CC_SCALE_CONTINUOUS_ARGS(__VA_ARGS__))
#define scale_y_continuous(...) scale_y_continuous_(CC_SCALE_CONTINUOUS_ARGS(__VA_ARGS__))
#define scale_x_log10(...) scale_x_log10_(CC_SCALE_CONTINUOUS_ARGS(__VA_ARGS__))
#define scale_y_log10(...) scale_y_log10_(CC_SCALE_CONTINUOUS_ARGS(__VA_ARGS__))
#define scale_x_sqrt(...) scale_x_sqrt_(CC_SCALE_CONTINUOUS_ARGS(__VA_ARGS__))
#define scale_y_sqrt(...) scale_y_sqrt_(CC_SCALE_CONTINUOUS_ARGS(__VA_ARGS__))
#define scale_x_reverse(...) scale_x_reverse_(CC_SCALE_CONTINUOUS_ARGS(__VA_ARGS__))
#define scale_y_reverse(...) scale_y_reverse_(CC_SCALE_CONTINUOUS_ARGS(__VA_ARGS__))
#define scale_x_discrete(...) scale_x_discrete_(CC_ARGS(CcScaleDiscreteArgs, __VA_ARGS__))
#define scale_y_discrete(...) scale_y_discrete_(CC_ARGS(CcScaleDiscreteArgs, __VA_ARGS__))
#define expansion(...) cc_expansion(__VA_ARGS__)
#define scale_x_date(...) scale_x_date_(CC_ARGS(CcScaleDateArgs, __VA_ARGS__))
#define scale_y_date(...) scale_y_date_(CC_ARGS(CcScaleDateArgs, __VA_ARGS__))
#define scale_x_datetime(...) scale_x_datetime_(CC_ARGS(CcScaleDateArgs, __VA_ARGS__))
#define scale_y_datetime(...) scale_y_datetime_(CC_ARGS(CcScaleDateArgs, __VA_ARGS__))
#define label_number(...) cc_label_number(__VA_ARGS__)
#define label_comma(...) cc_label_comma(__VA_ARGS__)
#define label_percent(...) cc_label_percent(__VA_ARGS__)
#define label_dollar(...) cc_label_dollar(__VA_ARGS__)
#define label_scientific(...) cc_label_scientific(__VA_ARGS__)
#define scale_colour_viridis_d(...) scale_colour_viridis_d_(CC_SCALE_VIRIDIS_D_ARGS(__VA_ARGS__))
#define scale_fill_viridis_d(...) scale_fill_viridis_d_(CC_SCALE_VIRIDIS_D_ARGS(__VA_ARGS__))
#define scale_colour_viridis_c(...) scale_colour_viridis_c_(CC_SCALE_VIRIDIS_C_ARGS(__VA_ARGS__))
#define scale_fill_viridis_c(...) scale_fill_viridis_c_(CC_SCALE_VIRIDIS_C_ARGS(__VA_ARGS__))
#define scale_colour_viridis_b(...) scale_colour_viridis_b_(CC_SCALE_VIRIDIS_C_ARGS(__VA_ARGS__))
#define scale_fill_viridis_b(...) scale_fill_viridis_b_(CC_SCALE_VIRIDIS_C_ARGS(__VA_ARGS__))
#define scale_color_viridis_d(...) scale_colour_viridis_d(__VA_ARGS__)
#define scale_color_viridis_c(...) scale_colour_viridis_c(__VA_ARGS__)
#define scale_color_viridis_b(...) scale_colour_viridis_b(__VA_ARGS__)
#define scale_colour_brewer(...) scale_colour_brewer_(CC_ARGS(CcScaleBrewerArgs, __VA_ARGS__))
#define scale_fill_brewer(...) scale_fill_brewer_(CC_ARGS(CcScaleBrewerArgs, __VA_ARGS__))
#define scale_colour_distiller(...) scale_colour_distiller_(CC_SCALE_DISTILLER_ARGS(__VA_ARGS__))
#define scale_fill_distiller(...) scale_fill_distiller_(CC_SCALE_DISTILLER_ARGS(__VA_ARGS__))
#define scale_colour_fermenter(...) scale_colour_fermenter_(CC_SCALE_DISTILLER_ARGS(__VA_ARGS__))
#define scale_fill_fermenter(...) scale_fill_fermenter_(CC_SCALE_DISTILLER_ARGS(__VA_ARGS__))
#define scale_color_brewer(...) scale_colour_brewer(__VA_ARGS__)
#define scale_color_distiller(...) scale_colour_distiller(__VA_ARGS__)
#define scale_color_fermenter(...) scale_colour_fermenter(__VA_ARGS__)
#define scale_colour_gradient(...) scale_colour_gradient_(CC_SCALE_GRADIENT_ARGS(__VA_ARGS__))
#define scale_fill_gradient(...) scale_fill_gradient_(CC_SCALE_GRADIENT_ARGS(__VA_ARGS__))
#define scale_colour_gradient2(...) scale_colour_gradient2_(CC_SCALE_GRADIENT_ARGS(__VA_ARGS__))
#define scale_fill_gradient2(...) scale_fill_gradient2_(CC_SCALE_GRADIENT_ARGS(__VA_ARGS__))
#define scale_colour_gradientn(...) scale_colour_gradientn_(CC_SCALE_GRADIENT_ARGS(__VA_ARGS__))
#define scale_fill_gradientn(...) scale_fill_gradientn_(CC_SCALE_GRADIENT_ARGS(__VA_ARGS__))
#define scale_colour_continuous(...) scale_colour_continuous_(CC_SCALE_GRADIENT_ARGS(__VA_ARGS__))
#define scale_fill_continuous(...) scale_fill_continuous_(CC_SCALE_GRADIENT_ARGS(__VA_ARGS__))
#define scale_color_gradient(...) scale_colour_gradient(__VA_ARGS__)
#define scale_color_gradient2(...) scale_colour_gradient2(__VA_ARGS__)
#define scale_color_gradientn(...) scale_colour_gradientn(__VA_ARGS__)
#define scale_color_continuous(...) scale_colour_continuous(__VA_ARGS__)
#define scale_colour_manual(...) scale_colour_manual_(CC_ARGS(CcScaleManualArgs, __VA_ARGS__))
#define scale_fill_manual(...) scale_fill_manual_(CC_ARGS(CcScaleManualArgs, __VA_ARGS__))
#define scale_size_manual(...) scale_size_manual_(CC_ARGS(CcScaleManualArgs, __VA_ARGS__))
#define scale_shape_manual(...) scale_shape_manual_(CC_ARGS(CcScaleManualArgs, __VA_ARGS__))
#define scale_linetype_manual(...) scale_linetype_manual_(CC_ARGS(CcScaleManualArgs, __VA_ARGS__))
#define scale_alpha_manual(...) scale_alpha_manual_(CC_ARGS(CcScaleManualArgs, __VA_ARGS__))
#define scale_linewidth_manual(...) scale_linewidth_manual_(CC_ARGS(CcScaleManualArgs, __VA_ARGS__))
#define scale_colour_identity(...) scale_colour_identity_(CC_ARGS(CcScaleManualArgs, __VA_ARGS__))
#define scale_fill_identity(...) scale_fill_identity_(CC_ARGS(CcScaleManualArgs, __VA_ARGS__))
#define scale_size_identity(...) scale_size_identity_(CC_ARGS(CcScaleManualArgs, __VA_ARGS__))
#define scale_shape_identity(...) scale_shape_identity_(CC_ARGS(CcScaleManualArgs, __VA_ARGS__))
#define scale_linetype_identity(...) scale_linetype_identity_(CC_ARGS(CcScaleManualArgs, __VA_ARGS__))
#define scale_alpha_identity(...) scale_alpha_identity_(CC_ARGS(CcScaleManualArgs, __VA_ARGS__))
#define scale_linewidth_identity(...) scale_linewidth_identity_(CC_ARGS(CcScaleManualArgs, __VA_ARGS__))
#define scale_color_manual(...) scale_colour_manual(__VA_ARGS__)
#define scale_color_identity(...) scale_colour_identity(__VA_ARGS__)
#define ylab(...) ylab_(CC_ARGS(CcLabelArg, __VA_ARGS__))
#define ggtitle(...) ggtitle_(CC_ARGS(CcTitleArgs, __VA_ARGS__))
#define annotate(...) annotate_(CC_ANNOTATE_ARGS(__VA_ARGS__))
#define render_svg(...) render_svg_(CC_SVG_ARGS(__VA_ARGS__))
#define save_svg(...) save_svg_(CC_SVG_SAVE_ARGS(__VA_ARGS__))
#define save_pdf(...) save_pdf_(CC_PDF_SAVE_ARGS(__VA_ARGS__))
#define ggsave(...) ggsave_(CC_GGSAVE_ARGS(__VA_ARGS__))
#define coord_cartesian(...) coord_cartesian_(CC_COORD_ARGS(__VA_ARGS__))
#define coord_flip(...) coord_flip_(CC_COORD_ARGS(__VA_ARGS__))
#define coord_fixed(...) coord_fixed_(CC_COORD_ARGS(.ratio = 1, __VA_ARGS__))
#define coord_equal(...) coord_fixed(__VA_ARGS__)
#define coord_transform(...) coord_transform_(CC_COORD_ARGS(__VA_ARGS__))
#define coord_trans(...) coord_transform_(CC_COORD_ARGS_DEPRECATED_(cc_deprecated_coord_trans_, __VA_ARGS__))
#define coord_polar(...) coord_polar_(CC_COORD_ARGS(.direction = 1, __VA_ARGS__))
#define coord_radial(...) \
    coord_radial_(CC_COORD_ARGS(.end = CC_NA, .r_axis_inside = CC_NA, __VA_ARGS__))
#define position_dodge(...) cc_position_dodge(__VA_ARGS__)
#define position_dodge2(...) cc_position_dodge2(__VA_ARGS__)
#define position_identity() cc_position_identity()
#define position_stack(...) cc_position_stack(__VA_ARGS__)
#define position_fill(...) cc_position_fill(__VA_ARGS__)
#define position_jitter(...) cc_position_jitter(__VA_ARGS__)
#define position_nudge(...) cc_position_nudge(__VA_ARGS__)
#define guides(...) guides_(CC_ARGS(CcGuidesArgs, __VA_ARGS__))
#define theme_grey(...) theme_grey_(CC_THEME_BASE_ARGS(__VA_ARGS__))
#define theme_gray(...) theme_grey_(CC_THEME_BASE_ARGS(__VA_ARGS__))
#define theme_bw(...) theme_bw_(CC_THEME_BASE_ARGS(__VA_ARGS__))
#define theme_minimal(...) theme_minimal_(CC_THEME_BASE_ARGS(__VA_ARGS__))
#define theme_classic(...) theme_classic_(CC_THEME_BASE_ARGS(__VA_ARGS__))
#define theme_light(...) theme_light_(CC_THEME_BASE_ARGS(__VA_ARGS__))
#define theme_dark(...) theme_dark_(CC_THEME_BASE_ARGS(__VA_ARGS__))
#define theme_void(...) theme_void_(CC_THEME_BASE_ARGS(__VA_ARGS__))
#define facet_wrap(...) facet_wrap_(CC_ARGS(CcFacetWrapArgs, __VA_ARGS__))
#define facet_grid(...) facet_grid_(CC_ARGS(CcFacetGridArgs, __VA_ARGS__))
#define theme(...) theme_(CC_THEME_ARGS(__VA_ARGS__))
#define element_text(...) cc_element_text(__VA_ARGS__)
#define element_line(...) cc_element_line(__VA_ARGS__)
#define element_rect(...) cc_element_rect(__VA_ARGS__)
#define element_blank() cc_element_blank()
#define rel(x) cc_rel(x)
/* datasets (object-like, as in R: ccplot(mtcars, ...)); define
 * CCPLOT_NO_DATASET_NAMES if these names clash with your own variables */
#ifndef CCPLOT_NO_DATASET_NAMES
#define mtcars cc_dataset("mtcars")
#define iris cc_dataset("iris")
#define mpg cc_dataset("mpg")
#define economics cc_dataset("economics")
#endif
#endif

#ifdef __cplusplus
}
#endif

#endif /* CCPLOT_H */
