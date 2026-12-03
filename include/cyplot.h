/*
 * cyplot — a ggplot2-style grammar-of-graphics plotting library in pure C11.
 * SPDX-License-Identifier: MIT
 */
#ifndef CYPLOT_H
#define CYPLOT_H

#include <math.h>
#include <stdint.h>
/* Included before the short names below: labs() (ggplot2's) shares its name
 * with C's long labs(long), so <stdlib.h> must be processed before the labs
 * macro exists. To call C's labs(), #undef labs or use CYPLOT_NO_SHORT_NAMES. */
#include <stdlib.h>

/*
 * Argument defaults. Optional arguments are compound literals in which the
 * library's defaults are initialised first and the caller's designators
 * come after:  (CyLayerArgs){ .hjust = CY_NA, ..., ._cy = 0, __VA_ARGS__ }.
 * This is how ".hjust = 0" or ".shape = 0" is told apart from "not given".
 * Overriding an initializer is valid C, but gcc (-Woverride-init, part of
 * -Wextra) and clang (-Winitializer-overrides) warn about it, so this header
 * disables those two warnings for the rest of the including file. They only
 * flag this exact pattern. Define CYPLOT_KEEP_OVERRIDE_WARNINGS to opt out.
 */
#ifndef CYPLOT_KEEP_OVERRIDE_WARNINGS
#if defined(__clang__)
#pragma clang diagnostic ignored "-Winitializer-overrides"
#elif defined(__GNUC__)
#pragma GCC diagnostic ignored "-Woverride-init"
#endif
#endif

/*
 * CYPLOT_API marks the public functions. In a shared library build
 * (CYPLOT_SHARED, set for you by the CMake package and pkg-config) they
 * are the only symbols the library exports: dllexport while building it,
 * dllimport when using it on Windows, default visibility elsewhere. In a
 * static library it is empty.
 */
#if defined(CYPLOT_SHARED)
#if defined(_WIN32)
#if defined(CYPLOT_BUILDING)
#define CYPLOT_API __declspec(dllexport)
#else
#define CYPLOT_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define CYPLOT_API __attribute__((visibility("default")))
#endif
#endif
#ifndef CYPLOT_API
#define CYPLOT_API
#endif

/* "Not given" for optional numeric arguments (NaN). */
#define CY_NA NAN

/*
 * Deprecated names (docs/compatibility.md) keep working until the next
 * major version. Functions and macros warn when compiled (gcc, clang,
 * MSVC): their expansion takes the size of a type declared with
 * CY_DEPRECATED_TYPE, a use every compiler reports wherever it appears.
 * Define CYPLOT_NO_DEPRECATION_WARNINGS to silence them. Deprecated
 * arguments cannot warn portably and are marked in the reference.
 */
#if defined(CYPLOT_NO_DEPRECATION_WARNINGS)
#define CY_DEPRECATED_TYPE(name, msg) typedef int name
#elif defined(__GNUC__) || defined(__clang__)
#define CY_DEPRECATED_TYPE(name, msg) typedef int name __attribute__((deprecated(msg)))
#elif defined(_MSC_VER)
#define CY_DEPRECATED_TYPE(name, msg) typedef __declspec(deprecated(msg)) int name
#else
#define CY_DEPRECATED_TYPE(name, msg) typedef int name
#endif

#define CYPLOT_VERSION_MAJOR 1
#define CYPLOT_VERSION_MINOR 1
#define CYPLOT_VERSION_PATCH 0
#define CYPLOT_VERSION_STRING "1.1.0"

#ifdef __cplusplus
extern "C" {
#endif

/* Library version as "MAJOR.MINOR.PATCH". */
CYPLOT_API const char *cyplot_version(void);

/* ------------------------------------------------------------------------ */
/* Fluent-object runtime                                                     */
/* ------------------------------------------------------------------------ */

/*
 * Every chainable object (plot, data frame, ...) starts with this header.
 * Its fields are private. Methods are function pointers that take no `self`.
 * They act on the type's *current* object, which is tracked per thread.
 */
struct cy_type;
typedef struct CyObj {
    unsigned int magic_;       /* type tag, 0 once destroyed */
    int refs_;                 /* 0 = ephemeral (owned by the chain) */
    int failed_;               /* sticky error flag */
    int on_stack_;             /* currently in its type's self stack */
    struct CyObj *prev_self_;  /* next object down the self stack */
    const struct cy_type *type_;
} CyObj;

/*
 * $(obj)   re-binds a stored object as its type's current object, so that a
 *          chain can continue on it:  $(p)->labs(.title = "...").
 * ->$$     keeps the object produced by a chain (adds a reference):
 *          Plot *p = cyplot(...)->geom_point()->$$;   ...   cyplot_free(p);
 *
 * cy_bind(obj) and ->keep() are equivalents without '$'. '$' in identifiers
 * is accepted by gcc, clang and MSVC; clang -Wpedantic warns about it
 * (-Wno-dollar-in-identifier-extension). Define CYPLOT_NO_DOLLAR to omit $.
 */
#define cy_bind(obj) ((obj)->bind(obj))

/*
 * Optional and named arguments. Each method or function that takes options
 * has an argument struct whose first member is `int _cy;`, and a macro that
 * wraps its arguments in a compound literal:
 *
 *   #define geom_point(...) geom_point_(CY_ARGS(CyGeomPointArgs, __VA_ARGS__))
 *
 * so all of these work, much like R's arguments:
 *   ->geom_point()                         all defaults (zero means "default")
 *   ->geom_point(.size = 3, .alpha = 0.5)  named
 *   aes("wt", "mpg", .colour = "cyl")      positional first, then named
 * After the `._cy = 0` designator, positional values fill the members that
 * follow `_cy`, in order. The leading designator keeps the initializer list
 * non-empty, so an empty call is valid C11.
 */
#define CY_ARGS(Type, ...) ((Type){ ._cy = 0, __VA_ARGS__ })

/* Declares one method pointer from an X-macro method list entry
 * M(return type, name, (parameters), trap return value). */
#define CY_METHOD_MEMBER(ret, name, params, trapret) ret(*name) params;

/*
 * Errors are sticky. A chain cannot stop halfway, so a failing method marks
 * its object as failed and records a message. Later methods on that object do
 * nothing, and functions producing a result (render, ...) return NULL. The
 * message is per thread. The first error is kept until cleared, so it names
 * the original cause.
 */
CYPLOT_API const char *cyplot_last_error(void);   /* "" if no error */
CYPLOT_API void cyplot_clear_error(void);
CYPLOT_API int cyplot_failed(const void *obj);    /* 1 if a fluent object has failed */
#ifndef CYPLOT_NO_DOLLAR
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
typedef struct CyImage {
    int width;
    int height;
    int stride;       /* bytes per row (>= width * 4) */
    uint8_t *pixels;
} CyImage;

/* New image filled with transparent black. Returns NULL on failure. */
CYPLOT_API CyImage *cy_image_new(int width, int height);

/* Frees the image and its pixels. NULL is allowed. */
CYPLOT_API void cy_image_free(CyImage *img);

/* Writes the image as a PNG file. Returns 0 on success, -1 on failure. */
CYPLOT_API int cy_image_save_png(const CyImage *img, const char *path);
/* As cy_image_save_png(), recording `dpi` in the file (pHYs) so that it
 * prints at its physical size. */
CYPLOT_API int cy_image_save_png_dpi(const CyImage *img, const char *path, double dpi);
/* As cy_image_save_png_dpi() (dpi <= 0: none recorded), at zlib
 * compression `level`: 0 stores, 1 is the fastest, 9 the smallest; -1 is
 * the default, 6. */
CYPLOT_API int cy_image_save_png_level(const CyImage *img, const char *path, double dpi, int level);

/*
 * Pixel layouts for renderers that do not take RGBA directly. Combine one
 * byte order with CY_PREMULTIPLIED if needed:
 *   Cairo CAIRO_FORMAT_ARGB32 (little-endian): CY_FMT_BGRA | CY_PREMULTIPLIED
 *   Win32 32-bit DIB (BI_RGB):                 CY_FMT_BGRA
 *   SDL3 SDL_PIXELFORMAT_RGBA32, OpenGL RGBA:   no conversion needed
 */
enum {
    CY_FMT_RGBA = 0,          /* bytes R, G, B, A (the native layout) */
    CY_FMT_BGRA = 1,          /* bytes B, G, R, A */
    CY_FMT_ARGB = 2,          /* bytes A, R, G, B */
    CY_FMT_ABGR = 3,          /* bytes A, B, G, R */
    CY_PREMULTIPLIED = 0x100  /* colour channels multiplied by alpha */
};

/* A new image with the pixels of `src` (RGBA, straight alpha, as rendered)
 * converted to `format`. Only the byte layout differs; do not pass the
 * result to cy_image_save_png(). NULL on failure or an unknown format. */
CYPLOT_API CyImage *cy_image_convert(const CyImage *src, int format);

/* ------------------------------------------------------------------------ */
/* Data frames                                                               */
/* ------------------------------------------------------------------------ */

typedef struct CyDataFrame CyDataFrame;

/* Builder arguments (see the methods below). */
typedef struct { int _cy; const char *name; const double *values; int n; } CyColNumArgs;
typedef struct { int _cy; const char *name; const int *values; int n; } CyColIntArgs;
typedef struct { int _cy; const char *name; const char *const *values; int n; } CyColStrArgs;
typedef struct {
    int _cy;
    const char *name;
    const char *const *values;
    int n;
    const char *const *levels; /* optional; default: sorted unique values */
    int nlevels;
} CyColFactorArgs;
typedef struct { int _cy; const char *const *names; int n; } CyRownamesArgs;

/*
 * Data frame methods (fluent; they act on the current data frame):
 *   ->col_d(name, values, n)   numeric column from doubles (NaN = NA)
 *   ->col_i(name, values, n)   numeric column from ints (CY_NA_INT = NA)
 *   ->col_s(name, values, n)   string column (NULL = NA), strings copied
 *   ->col_f(name, values, n [, .levels = ..., .nlevels = k])   factor column
 *   ->rownames(names, n)       row names
 *   ->$$ / ->keep()            keep the data frame after the chain
 * A column with an existing name replaces it. All columns must have the same
 * length.
 */
#define CY_DATAFRAME_METHODS(M)                                                \
    M(CyDataFrame *, keep, (void), CY_DF_SINK)                                 \
    M(CyDataFrame *, col_d_, (CyColNumArgs a), CY_DF_SINK)                     \
    M(CyDataFrame *, col_i_, (CyColIntArgs a), CY_DF_SINK)                     \
    M(CyDataFrame *, col_s_, (CyColStrArgs a), CY_DF_SINK)                     \
    M(CyDataFrame *, col_date_, (CyColStrArgs a), CY_DF_SINK)                  \
    M(CyDataFrame *, col_datetime_, (CyColStrArgs a), CY_DF_SINK)              \
    M(CyDataFrame *, col_f_, (CyColFactorArgs a), CY_DF_SINK)                  \
    M(CyDataFrame *, rownames_, (CyRownamesArgs a), CY_DF_SINK)

/* A data frame: a fluent object with typed columns of equal length. */
struct CyDataFrame {
    CyObj obj;
    CyDataFrame *(*bind)(CyDataFrame *self);
    CY_DATAFRAME_METHODS(CY_METHOD_MEMBER)
    struct cy_df_impl *impl_; /* private */
};

/* A new, empty data frame (ephemeral; becomes the current data frame). */
CYPLOT_API CyDataFrame *cy_df_new(void);

typedef enum {
    CY_COL_NUM = 1,    /* double; NA is NaN (cy_is_na)            */
    CY_COL_STR = 2,    /* UTF-8 strings; NA is NULL               */
    CY_COL_FACTOR = 3, /* level codes 0..nlevels-1; NA is -1      */
    CY_COL_DATE = 4,   /* days since 1970-01-01 (double); NA NaN   */
    CY_COL_DATETIME = 5 /* seconds since 1970-01-01 UTC; NA NaN    */
} CyColType;

/* Integer NA, as in R (for int input columns). */
#define CY_NA_INT (-2147483647 - 1)

/* 1 if a numeric value is NA (NaN). */
CYPLOT_API int cy_is_na(double v);

/* Shape and column access. Column indices are 0-based. Accessors return
 * NULL or -1 when the index or type does not match. Returned data is owned
 * by the data frame. */
CYPLOT_API int cy_df_nrow(const CyDataFrame *df);
CYPLOT_API int cy_df_ncol(const CyDataFrame *df);
CYPLOT_API int cy_df_find(const CyDataFrame *df, const char *name); /* index or -1 */
CYPLOT_API const char *cy_df_name(const CyDataFrame *df, int col);
CYPLOT_API CyColType cy_df_type(const CyDataFrame *df, int col);   /* 0 if invalid */
CYPLOT_API const double *cy_df_num(const CyDataFrame *df, int col);
CYPLOT_API const char *const *cy_df_str(const CyDataFrame *df, int col);
CYPLOT_API const int *cy_df_codes(const CyDataFrame *df, int col);
CYPLOT_API int cy_df_nlevels(const CyDataFrame *df, int col);
CYPLOT_API const char *cy_df_level(const CyDataFrame *df, int col, int level);
CYPLOT_API const char *cy_df_rowname(const CyDataFrame *df, int row); /* NULL if none */

/* Releases a data frame (also fine for one that was never kept). */
CYPLOT_API void cy_df_free(CyDataFrame *df);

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
 * cyplot_last_error()); it is never NULL.
 */
typedef struct {
    int _cy;
    const char *path;            /* file to read ...                       */
    const char *text;            /* ... or CSV content in memory           */
    char sep;                    /* field separator, default ','           */
    int no_header;               /* 1: no header line; columns V1, V2, ... */
    const char *const *na;       /* extra NA strings, NULL-terminated      */
    int strings_as_factors;      /* 1: string columns become factors       */
} CyCsvArgs;
CYPLOT_API CyDataFrame *cy_read_csv_(CyCsvArgs a);
#define cy_read_csv(...) cy_read_csv_(CY_ARGS(CyCsvArgs, __VA_ARGS__))

/*
 * Built-in datasets, as in R: each call returns a new (ephemeral) copy.
 *   "mtcars"  32 x 11, numeric; car names as row names
 *   "iris"    150 x 5; Species is a factor (setosa, versicolor, virginica)
 *   "mpg"     234 x 11 (ggplot2); character and numeric columns
 *   "economics" 574 x 6 (ggplot2); a date column and numeric columns
 * Unknown names give a failed data frame. Short names: mtcars, iris, mpg,
 * economics.
 */
CYPLOT_API CyDataFrame *cy_dataset(const char *name);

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
    int _cy;
    const char *x, *y;
    const char *colour, *color, *fill, *size, *shape, *alpha;
    const char *linetype, *linewidth, *group, *label, *weight;
    const char *xmin, *xmax, *ymin, *ymax, *xend, *yend;
    const char *xintercept, *yintercept, *intercept, *slope;
    const char *lower, *middle, *upper; /* geom_boxplot(.stat = "identity") */
    const char *z;          /* geom_contour: height on an x/y grid     */
    const char *subgroup;   /* geom_polygon: rings of one polygon (holes) */
} CyAes;

typedef struct CyPlot CyPlot;

/*
 * A vector of numbers, R's c(...), for parameters such as breaks:
 *   geom_contour(.breaks = cy_c(0.002, 0.004, 0.006))
 * { NULL, 0 } (the zero default) means "not given".
 */
typedef struct {
    const double *v;
    int n;
} CyDoubles;

#define cy_c(...)                                                             \
    ((CyDoubles){ (const double[]){ __VA_ARGS__ },                            \
                  (int)(sizeof((double[]){ __VA_ARGS__ }) / sizeof(double)) })

/* A vector of strings, R's c("a", "b"): cy_s("a", "b"). */
typedef struct {
    const char *const *v;
    int n;
} CyStrings;

#define cy_s(...)                                                              \
    ((CyStrings){ (const char *const[]){ __VA_ARGS__ },                        \
                  (int)(sizeof((const char *[]){ __VA_ARGS__ }) / sizeof(const char *)) })

/* cyplot(data, mapping): both optional, both positional. */
typedef struct {
    int _cy;
    CyDataFrame *data;
    CyAes mapping;
} CyPlotArgs;

/*
 * Arrow heads (ggplot2's arrow(), from grid) for geom_segment(),
 * geom_path(), geom_line(), geom_step() and annotate("segment"):
 *   geom_segment(..., .arrow = arrow())
 *   geom_path(..., .arrow = arrow(.length = 0.15, .ends = "both", .type = "closed"),
 *             .arrow_fill = "white")
 * Like arrow(angle, length, ends, type), the fields may be positional.
 */
typedef struct {
    int _cy;
    double angle;       /* half the head's opening, in degrees (30)        */
    double length;      /* length of the head's sides (0.25)               */
    const char *ends;   /* "last" (default), "first" or "both"             */
    const char *type;   /* "open" (default) or "closed" (a filled triangle) */
    const char *units;  /* of length: "inches" (default), "cm", "mm", "pt" */
    int set_;           /* set by arrow(): the layer draws arrows          */
} CyArrow;
#define cy_arrow(...) ((CyArrow){ .angle = 30, .length = 0.25, .set_ = 1, ._cy = 0, __VA_ARGS__ })

/*
 * Arguments shared by all geom_*() layer functions, like ggplot2's layer
 * arguments. Numeric fields left out are CY_NA (ggplot's default applies).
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
    int _cy;
    CyAes mapping;          /* layer mapping, combined with the plot's */
    CyDataFrame *data;      /* layer data (default: the plot's data)  */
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
    const char *rule;       /* geom_polygon with subgroups: "evenodd"
                             * (default) or "winding"                  */
    /* geom_label (ggplot2's label.padding / label.r in "lines" of the
     * label's font size, label.size in mm) */
    double label_padding;   /* space around the text (0.25)            */
    double label_r;         /* corner radius (0.15)                    */
    double label_size;      /* border width (0.25; 0 = no border)      */
    CyDoubles breaks;       /* stat_contour: levels (default: pretty)  */
    CyDoubles quantiles;    /* stat_ydensity: probabilities (0.25, 0.5, 0.75) */
    const char *quantile_colour, *quantile_color, *quantile_linetype; /* geom_violin */
    const char *whisker_colour, *whisker_color, *whisker_linetype;    /* geom_boxplot */
    const char *staple_colour, *staple_color, *staple_linetype;
    const char *median_colour, *median_color, *median_linetype;
    const char *box_colour, *box_color, *box_linetype;
    const char *border_colour, *border_color, *text_colour, *text_color; /* geom_label */
    CyDoubles h;            /* stat_density_2d: bandwidths (x, y); one
                             * value for both. Default: bandwidth.nrd */
    int contour;            /* stat_density_2d: contour lines (default 1) */
    const char *contour_var; /* "density" (default), "ndensity", "count" */
    const char *orientation; /* "x" or "y" (horizontal); NULL: detected */
    int pad;                /* stat_bin: empty bin at each end (default:
                             * on for geom_freqpoly only)              */
    int inherit_aes;        /* default 1 */
    int na_rm;
    int show_legend;        /* -1 = default (NA) */
    CyArrow arrow;          /* segment, path, line, step: arrow heads  */
    const char *arrow_fill; /* closed heads' fill (default: the colour) */
} CyLayerArgs;

#define CY_LAYER_ARGS(...)                                                     \
    ((CyLayerArgs){ .alpha = CY_NA, .size = CY_NA, .linewidth = CY_NA,         \
                    .stroke = CY_NA, .shape = CY_NA, .hjust = CY_NA,           \
                    .vjust = CY_NA, .angle = CY_NA, .lineheight = CY_NA,       \
                    .width = CY_NA, .bins = CY_NA, .binwidth = CY_NA,          \
                    .height = CY_NA,                                           \
                    .boundary = CY_NA, .center = CY_NA, .xintercept = CY_NA,   \
                    .yintercept = CY_NA, .intercept = CY_NA, .slope = CY_NA,   \
                    .nudge_x = CY_NA, .nudge_y = CY_NA, .coef = CY_NA,         \
                    .notchwidth = CY_NA, .fatten = CY_NA,                      \
                    .outlier_shape = CY_NA, .outlier_size = CY_NA,             \
                    .outlier_stroke = CY_NA, .outlier_alpha = CY_NA,           \
                    .bw = CY_NA, .adjust = CY_NA, .n = CY_NA,                  \
                    .bounds = { CY_NA, CY_NA }, .draw_quantiles = { CY_NA },   \
                    .trim = -1, .level = CY_NA, .span = CY_NA, .se = 1,        \
                    .pad = -1, .label_padding = CY_NA, .label_r = CY_NA,       \
                    .label_size = CY_NA, .contour = 1,                                       \
                    .quantile_linewidth = CY_NA, .whisker_linewidth = CY_NA,   \
                    .staple_linewidth = CY_NA, .median_linewidth = CY_NA,      \
                    .box_linewidth = CY_NA, .staplewidth = CY_NA,              \
                    .inherit_aes = 1, .outliers = 1, .show_legend = -1,        \
                    ._cy = 0, __VA_ARGS__ })

/*
 * Annotations (ggplot2's annotate()): a layer from values instead of data,
 * not inheriting the plot mapping and not in the legend.
 *   ->annotate("text", .x = 4, .y = 25, .label = "Note")
 *   ->annotate("rect", .xmin = 3, .xmax = 4.2, .ymin = -INFINITY, .ymax = INFINITY,
 *              .alpha = 0.2, .fill = "blue")
 *   ->annotate("segment", .x = 2.5, .xend = 4, .y = 15, .yend = 25, .colour = "red")
 *   ->annotate("point", .xs = cy_c(2, 4), .ys = cy_c(20, 30), .size = 4)
 * Positions are single values (.x) or vectors (.xs = cy_c(...)); .labels =
 * cy_s(...) for several labels. Vectors of length 1 are recycled. Infinite
 * positions sit on the panel edges. The other fields are constants, as in
 * geom_*().
 */
typedef struct {
    double x, y, xmin, xmax, ymin, ymax, xend, yend;
    double alpha, size, linewidth, stroke, shape, hjust, vjust, angle, lineheight;
    double label_padding, label_r, label_size;
    int _cy;
    const char *geom;
    const char *label, *colour, *color, *fill, *linetype, *fontface;
    CyDoubles xs, ys, xmins, xmaxs, ymins, ymaxs, xends, yends;
    CyStrings labels;
    int na_rm;
    CyArrow arrow;          /* annotate("segment"): arrow heads (see arrow()) */
    const char *arrow_fill;
} CyAnnotateArgs;
#define CY_ANNOTATE_ARGS(...)                                                  \
    ((CyAnnotateArgs){ .x = CY_NA, .y = CY_NA, .xmin = CY_NA, .xmax = CY_NA,   \
                       .ymin = CY_NA, .ymax = CY_NA, .xend = CY_NA,             \
                       .yend = CY_NA, .alpha = CY_NA, .size = CY_NA,            \
                       .linewidth = CY_NA, .stroke = CY_NA, .shape = CY_NA,     \
                       .hjust = CY_NA, .vjust = CY_NA, .angle = CY_NA,          \
                       .lineheight = CY_NA, .label_padding = CY_NA,             \
                       .label_r = CY_NA, .label_size = CY_NA, ._cy = 0,         \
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
 *     set.seed(seed), as ggplot2; without a seed cyplot uses seed 1
 *     (ggplot2 picks a random one)
 * position_nudge(.x, .y)
 * The string stays valid for the rest of the expression that creates it.
 */
typedef struct {
    int _cy;
    double width, height;
    double padding, vjust, x, y, seed;
    const char *preserve;
    int reverse;
} CyPositionArgs;
#define CY_POSITION_ARGS(...)                                                      ((CyPositionArgs){ .width = CY_NA, .height = CY_NA, .padding = CY_NA,                             .vjust = CY_NA, .x = CY_NA, .y = CY_NA, .seed = CY_NA,                         ._cy = 0, __VA_ARGS__ })
CYPLOT_API const char *cy_position_(const char *name, CyPositionArgs a);
#define cy_position_dodge(...) cy_position_("dodge", CY_POSITION_ARGS(__VA_ARGS__))
#define cy_position_dodge2(...) cy_position_("dodge2", CY_POSITION_ARGS(__VA_ARGS__))
#define cy_position_identity() "identity"
#define cy_position_stack(...) cy_position_("stack", CY_POSITION_ARGS(__VA_ARGS__))
#define cy_position_fill(...) cy_position_("fill", CY_POSITION_ARGS(__VA_ARGS__))
#define cy_position_jitter(...) cy_position_("jitter", CY_POSITION_ARGS(__VA_ARGS__))
#define cy_position_nudge(...) cy_position_("nudge", CY_POSITION_ARGS(__VA_ARGS__))

/*
 * Labels (ggplot2's labs(), xlab(), ylab(), ggtitle()). Fields left out keep
 * their current value; an empty string "" removes that title.
 *   labs(.title = "Fuel economy", .x = "Weight", .colour = "Cylinders")
 *   xlab("Weight (1000 lbs)")      ggtitle("Title", "Subtitle")
 */
typedef struct {
    int _cy;
    const char *title, *subtitle, *caption;
    const char *tag;        /* a tag in the plot's corner ("A", "a)", ...) */
    const char *x, *y, *colour, *color, *fill, *size, *shape, *alpha, *linetype, *linewidth;
    const char *z;          /* the z axis of coord_3d() */
} CyLabsArgs;
typedef struct { int _cy; const char *label; } CyLabelArg;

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
 * .accuracy: round to this (CY_NA: from the breaks), .scale: multiply first,
 * .prefix / .suffix, .big_mark (thousands), .decimal_mark; label_scientific
 * takes .digits. label_dollar shows cents only for fractional values below
 * .largest_with_cents.
 */
enum { CY_LABEL_DEFAULT = 0, CY_LABEL_NUMBER, CY_LABEL_COMMA, CY_LABEL_PERCENT, CY_LABEL_DOLLAR, CY_LABEL_SCIENTIFIC };
typedef struct {
    int kind_;
    double accuracy, scale;
    const char *prefix, *suffix, *big_mark, *decimal_mark;
    int digits;
    double largest_with_cents;
} CyLabelFn;

#define cy_label_number(...)                                                   \
    ((CyLabelFn){ .kind_ = CY_LABEL_NUMBER, .accuracy = CY_NA, .scale = 1, .big_mark = " ", __VA_ARGS__ })
#define cy_label_comma(...)                                                    \
    ((CyLabelFn){ .kind_ = CY_LABEL_COMMA, .accuracy = CY_NA, .scale = 1, .big_mark = ",", __VA_ARGS__ })
#define cy_label_percent(...)                                                  \
    ((CyLabelFn){ .kind_ = CY_LABEL_PERCENT, .accuracy = CY_NA, .scale = 100, .suffix = "%",  \
                  .big_mark = " ", __VA_ARGS__ })
#define cy_label_dollar(...)                                                   \
    ((CyLabelFn){ .kind_ = CY_LABEL_DOLLAR, .accuracy = CY_NA, .scale = 1, .prefix = "$",     \
                  .big_mark = ",", .largest_with_cents = 1e5, __VA_ARGS__ })
#define cy_label_scientific(...)                                               \
    ((CyLabelFn){ .kind_ = CY_LABEL_SCIENTIFIC, .scale = 1, .digits = 3, __VA_ARGS__ })

/* breaks = NULL / labels = NULL: none at all. */
#define CY_NO_BREAKS ((CyDoubles){ NULL, -1 })
#define CY_NO_LABELS ((CyStrings){ NULL, -1 })

/* expansion(mult, add): each a {lower, upper} pair, e.g.
 *   .expand = expansion(.mult = { 0, 0.05 })   .expand = expansion()  (none) */
typedef struct {
    int set_;
    double mult[2], add[2];
} CyExpansion;
#define cy_expansion(...) ((CyExpansion){ .set_ = 1, __VA_ARGS__ })

/*
 * Secondary axes (ggplot2's sec_axis() and dup_axis()), for the .sec_axis
 * of continuous position scales: a second axis on the top (x) or the right
 * (y), showing the primary values through a transformation.
 *   ->scale_y_continuous(.sec_axis = sec_axis("~ . * 1.8 + 32", .name = "F"))
 *   ->scale_x_continuous(.sec_axis = dup_axis())
 * .transform is R's one-sided formula of `.`, written as a string (any
 * aes() expression of `.`, such as "~ 235.21 / ." or "~ log(.)"); it must
 * be monotonic over the axis. NULL: the identity. sec_axis() has no title
 * unless .name is set; dup_axis() copies the primary's title, breaks and
 * labels unless they are given. .breaks are in secondary units.
 */
typedef struct {
    int _cy;
    const char *transform;  /* "~ . * 2"; NULL: identity */
    const char *name;       /* axis title */
    CyDoubles breaks;       /* CY_NO_BREAKS for none */
    CyStrings labels;       /* CY_NO_LABELS for none */
    CyLabelFn label_fn;     /* label formatter */
    int derive_;            /* dup_axis(): unset fields from the primary */
    int set_;               /* set by sec_axis() / dup_axis() */
} CySecAxis;
#define cy_sec_axis(...) ((CySecAxis){ .set_ = 1, ._cy = 0, __VA_ARGS__ })
#define cy_dup_axis(...) ((CySecAxis){ .set_ = 1, .derive_ = 1, ._cy = 0, __VA_ARGS__ })

typedef struct {
    int _cy;
    const char *name;
    const char *transform, *trans;
    double limits[2];       /* data units; CY_NA = from the data */
    CyDoubles breaks;       /* data units; CY_NO_BREAKS for none */
    CyStrings labels;       /* one per break; CY_NO_LABELS for none */
    CyExpansion expand;     /* default: expansion(mult = 0.05) */
    CyLabelFn label_fn;     /* label formatter (default: plain numbers) */
    CySecAxis sec_axis;     /* a secondary axis (sec_axis(), dup_axis()) */
} CyScaleContinuousArgs;

#define CY_SCALE_CONTINUOUS_ARGS(...)                                          \
    ((CyScaleContinuousArgs){ ._cy = 0, .limits = { CY_NA, CY_NA }, __VA_ARGS__ })

/*
 * Manual and identity scales for colour, fill, size, shape, linetype, alpha
 * and linewidth (ggplot2's scale_*_manual(), scale_*_identity()):
 *   ->scale_colour_manual(.values = cy_s("red", "blue", "darkgreen"))
 *   ->scale_shape_manual(.values = cy_s("16", "17", "15"), .name = "Cylinders")
 *   ->scale_fill_identity()       (the data are colours; no legend)
 * .values: one per level in order (numbers as strings for size, shape,
 * alpha, linewidth). .limits: the levels, in order (others become
 * .na_value); .breaks: the levels shown in the legend; .labels: one per
 * break. .guide: "legend" or "none" (identity scales: "none" by default).
 */
typedef struct {
    int _cy;
    const char *name;
    CyStrings values, limits, breaks, labels;
    const char *na_value;
    const char *guide;
} CyScaleManualArgs;

/*
 * Continuous colour scales (ggplot2's scale_colour_gradient() & co):
 *   ->scale_colour_gradient(.low = "white", .high = "darkred")
 *   ->scale_fill_gradient2(.midpoint = 20)            (red - white - blue)
 *   ->scale_fill_gradientn(.colours = cy_s("navy", "white", "orange"),
 *                          .values = cy_c(0, 0.3, 1))
 * Colours are interpolated in CIE Lab. .limits (CY_NA sides from the data;
 * values outside become .na_value), .breaks / .labels for the colour bar,
 * .guide: "colourbar" (default), "legend" or "none".
 */
typedef struct {
    int _cy;
    const char *name;
    const char *low, *mid, *high;
    double midpoint;
    CyStrings colours, colors;
    CyDoubles values;
    double limits[2];
    CyDoubles breaks;
    CyStrings labels;
    const char *na_value;
    const char *guide;
    CyLabelFn label_fn;     /* label formatter (default: plain numbers) */
} CyScaleGradientArgs;

#define CY_SCALE_GRADIENT_ARGS(...)                                            \
    ((CyScaleGradientArgs){ ._cy = 0, .limits = { CY_NA, CY_NA }, __VA_ARGS__ })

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
    int _cy;
    const char *name;
    const char *type, *palette;
    int direction;
    CyStrings limits, breaks, labels;
    const char *na_value;
    const char *guide;
} CyScaleBrewerArgs;

typedef struct {
    int _cy;
    const char *name;
    const char *type, *palette;
    int direction;
    CyDoubles values;
    double limits[2];
    CyDoubles breaks;
    CyStrings labels;
    const char *na_value;
    const char *guide;
    CyLabelFn label_fn;     /* label formatter (default: plain numbers) */
} CyScaleDistillerArgs;

#define CY_SCALE_DISTILLER_ARGS(...)                                           \
    ((CyScaleDistillerArgs){ ._cy = 0, .limits = { CY_NA, CY_NA }, __VA_ARGS__ })

/*
 * Viridis scales (ggplot2's scale_colour_viridis_d(), _c(), _b()):
 *   ->scale_fill_viridis_d(.option = "magma")
 *   ->scale_colour_viridis_c(.begin = 0.1, .end = 0.9, .direction = -1)
 * .option: "A".."H" or "magma", "inferno", "plasma", "viridis" (default),
 * "cividis", "rocket", "mako", "turbo". _d takes discrete limits / breaks /
 * labels, _c and _b continuous ones (_b bins the data).
 */
typedef struct {
    int _cy;
    const char *name;
    double alpha, begin, end;
    int direction;
    const char *option;
    CyStrings limits, breaks, labels;
    const char *na_value;
    const char *guide;
} CyScaleViridisDArgs;

typedef struct {
    int _cy;
    const char *name;
    double alpha, begin, end;
    int direction;
    const char *option;
    CyDoubles values;
    double limits[2];
    CyDoubles breaks;
    CyStrings labels;
    const char *na_value;
    const char *guide;
    CyLabelFn label_fn;     /* label formatter (default: plain numbers) */
} CyScaleViridisCArgs;

#define CY_SCALE_VIRIDIS_D_ARGS(...)                                           \
    ((CyScaleViridisDArgs){ ._cy = 0, .alpha = 1, .end = 1, __VA_ARGS__ })
#define CY_SCALE_VIRIDIS_C_ARGS(...)                                           \
    ((CyScaleViridisCArgs){ ._cy = 0, .alpha = 1, .end = 1, .limits = { CY_NA, CY_NA }, __VA_ARGS__ })

/*
 * Date and date-time position scales (scale_x_date(), scale_x_datetime()).
 * Date columns get them by default; these set their options:
 *   ->scale_x_date(.date_breaks = "5 years", .date_labels = "%Y")
 *   ->scale_x_datetime(.limits = cy_s("2024-03-01", "2024-03-02 12:00"))
 * .date_breaks / .date_minor_breaks: "N secs|mins|hours|days|weeks|months|years";
 * .date_labels: a strftime format (%Y %y %m %d %e %b %B %a %A %j %H %I %p %M
 * %S %F %T); .breaks / .limits: ISO dates or date-times as strings (CY_NA
 * or NULL ends of limits come from the data); .labels: one per break.
 */
typedef struct {
    int _cy;
    const char *name;
    const char *date_breaks, *date_minor_breaks, *date_labels;
    CyStrings limits, breaks, labels;
    CyExpansion expand;
} CyScaleDateArgs;

/*
 * Discrete position scales (scale_x_discrete()):
 *   ->scale_x_discrete(.limits = cy_s("r", "f", "4"), .labels = cy_s("rear", "front", "4wd"))
 * .limits: the levels shown, in order (others are dropped); .breaks: the
 * levels that get a tick; .labels: one per break (default: every level).
 */
typedef struct {
    int _cy;
    const char *name;
    CyStrings limits, breaks, labels;
    CyExpansion expand;     /* default: expansion(add = 0.6) */
} CyScaleDiscreteArgs;
typedef struct { int _cy; const char *label, *subtitle; } CyTitleArgs; /* ggtitle(label, subtitle) */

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
    int _cy;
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
    int deprecated_; /* private: set by deprecated names (CY_COORD_ARGS_DEPRECATED_) */
} CyCoordArgs;

/*
 * coord_3d(): a 3D view of x, y and z (aes(.z = ...)), projected as R's
 * persp() does, with its parameters and defaults:
 *   ->coord_3d(.theta = 30, .phi = 30)
 * .theta, .phi: azimuth and colatitude of the view, in degrees (0, 15);
 * .r: the eye's distance from the box centre (sqrt(3)); .d: the strength
 * of the perspective, larger values weaker (1); .scale: 1 (each axis fills
 * the box) or 0 (the data keep their proportions); .expand: z expansion
 * (1). Surfaces are shaded with .shade (NA: no shading) from the light
 * direction .ltheta, .lphi (-135, 0). .box, .axes: draw the box and the
 * axes (1). The box spans the data (or the scales' limits), unexpanded.
 */
typedef struct {
    int _cy;
    double theta, phi, r, d;
    int scale;
    double expand, ltheta, lphi, shade;
    int box, axes;
} CyCoord3dArgs;
#define CY_COORD3D_ARGS(...)                                                   \
    ((CyCoord3dArgs){ .theta = 0, .phi = 15, .r = 1.7320508075688772, .d = 1,  \
                      .scale = 1, .expand = 1, .ltheta = -135, .lphi = 0,      \
                      .shade = CY_NA, .box = 1, .axes = 1, ._cy = 0, __VA_ARGS__ })
#define CY_COORD_ARGS(...)                                                     \
    ((CyCoordArgs){ .xlim = { CY_NA, CY_NA }, .ylim = { CY_NA, CY_NA },        \
                    .thetalim = { CY_NA, CY_NA }, .rlim = { CY_NA, CY_NA },     \
                    .expand = 1, ._cy = 0, __VA_ARGS__ })
/* the same for a deprecated name: `dep` is a CY_DEPRECATED_TYPE, whose size
 * (non-zero) goes in deprecated_ so that the compiler warns and errors name
 * the old function (set before ._cy: positional arguments keep their places) */
#define CY_COORD_ARGS_DEPRECATED_(dep, ...)                                     \
    ((CyCoordArgs){ .xlim = { CY_NA, CY_NA }, .ylim = { CY_NA, CY_NA },        \
                    .thetalim = { CY_NA, CY_NA }, .rlim = { CY_NA, CY_NA },     \
                    .expand = 1, .deprecated_ = (int)sizeof(dep), ._cy = 0, __VA_ARGS__ })
CY_DEPRECATED_TYPE(cy_deprecated_coord_trans_, "coord_trans() is deprecated: use coord_transform()");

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
    int _cy;
} CyGuideAxis;
#define guide_axis(...)                                                        \
    ((CyGuideAxis){ .angle = CY_NA, .n_dodge = CY_NA, .set_ = 1, ._cy = 0, __VA_ARGS__ })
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
    int _cy;
} CyGuide;
#define guide_legend(...)                                                      \
    ((CyGuide){ .type_ = "legend", .nrow = CY_NA, .ncol = CY_NA, .order = CY_NA, \
                ._cy = 0, __VA_ARGS__ })
#define guide_colourbar(...)                                                   \
    ((CyGuide){ .type_ = "colourbar", .nrow = CY_NA, .ncol = CY_NA,            \
                .order = CY_NA, ._cy = 0, __VA_ARGS__ })
#define guide_colorbar(...) guide_colourbar(__VA_ARGS__)
#define guide_coloursteps(...)                                                 \
    ((CyGuide){ .type_ = "coloursteps", .nrow = CY_NA, .ncol = CY_NA,          \
                .order = CY_NA, ._cy = 0, __VA_ARGS__ })
#define guide_colorsteps(...) guide_coloursteps(__VA_ARGS__)
#define guide_none()                                                           \
    ((CyGuide){ .type_ = "none", .nrow = CY_NA, .ncol = CY_NA, .order = CY_NA })

typedef struct {
    int _cy;
    CyGuideAxis x, y;
    CyGuide colour, color, fill, size, shape, alpha, linetype, linewidth;
} CyGuidesArgs;

/*
 * Complete themes (ggplot2 3.5): theme_grey(), theme_bw(), theme_minimal(),
 * theme_classic(), theme_light(), theme_dark(), theme_void(). They replace
 * the whole theme. base_size may be given positionally:
 *   ->theme_bw(14)   ->theme_minimal(.base_size = 12, .base_line_size = 0.4)
 */
typedef struct {
    int _cy;
    double base_size, base_line_size, base_rect_size;
    /* ggplot2 4.0: the foreground ("black"), background ("white") and
     * accent ("#3366FF") colours that theme elements and geom defaults are
     * mixed from, e.g. theme_grey(.ink = "white", .paper = "grey20") */
    const char *ink, *paper, *accent;
} CyThemeBaseArgs;
#define CY_THEME_BASE_ARGS(...)                                                \
    ((CyThemeBaseArgs){ .base_size = CY_NA, .base_line_size = CY_NA,           \
                        .base_rect_size = CY_NA, ._cy = 0, __VA_ARGS__ })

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
    int _cy;
} CyElement;
#define CY_ELEMENT_(k, ...)                                                    \
    ((CyElement){ .size = CY_NA, .linewidth = CY_NA, .hjust = CY_NA,           \
                  .vjust = CY_NA, .angle = CY_NA, .lineheight = CY_NA,         \
                  .margin = { CY_NA, CY_NA, CY_NA, CY_NA }, .kind_ = k,        \
                  ._cy = 0, __VA_ARGS__ })
#define cy_element_text(...) CY_ELEMENT_(1, __VA_ARGS__)
#define cy_element_line(...) CY_ELEMENT_(2, __VA_ARGS__)
#define cy_element_rect(...) CY_ELEMENT_(3, __VA_ARGS__)
#define cy_element_blank() ((CyElement){ .kind_ = 4 })
/* relative size: encoded as a negative value (real sizes are never negative) */
#define cy_rel(x) (-(double)(x))

/*
 * theme(): modifies the current theme, as `+ theme(...)` does in ggplot2.
 * Element fields use ggplot2's names with '.' written '_':
 *   ->theme(.axis_text_x = element_text(.angle = 45, .hjust = 1),
 *           .panel_grid_minor = element_blank(), .legend_position = "bottom")
 * Given elements are merged into the current ones; settings left out keep
 * their value.
 */
typedef struct {
    int _cy;
    /* elements, in the order of the theme tree */
    CyElement line, rect, text, title;
    CyElement axis_line, axis_line_x, axis_line_y;
    CyElement axis_text, axis_text_x, axis_text_y;
    CyElement axis_ticks, axis_ticks_x, axis_ticks_y;
    CyElement axis_title, axis_title_x, axis_title_y;
    CyElement legend_background, legend_key, legend_text, legend_title;
    CyElement panel_background, panel_border;
    CyElement panel_grid, panel_grid_major, panel_grid_minor;
    CyElement panel_grid_major_x, panel_grid_major_y, panel_grid_minor_x, panel_grid_minor_y;
    CyElement plot_background, plot_title, plot_subtitle, plot_caption, plot_tag;
    CyElement strip_background, strip_text, strip_text_x, strip_text_y;
    /* settings */
    const char *legend_position;      /* "right", "left", "top", "bottom", "none", "inside" */
    double legend_position_inside[2]; /* npc; implies legend_position = "inside" */
    const char *legend_direction;     /* "vertical", "horizontal" */
    int legend_byrow;                 /* 1: legend keys fill rows first; 0: columns (the default) */
    const char *plot_title_position;  /* title and subtitle across "panel" (the
                                       * panels) or "plot" (the whole plot) */
    const char *plot_caption_position; /* the caption: "panel" or "plot" */
    /* labs(.tag): where the tag goes. position: "topleft" (default), "top",
     * "topright", "left", "right", "bottomleft", "bottom", "bottomright";
     * or plot_tag_position_xy, a point in npc (location "plot" by default).
     * location: "margin" (its own row or column; the default for a named
     * position), "plot" (over the plot inside its margins) or "panel"
     * (over the panel area) */
    const char *plot_tag_position, *plot_tag_location;
    double plot_tag_position_xy[2];
    double legend_key_size, legend_spacing, legend_box_spacing, axis_ticks_length; /* pt */
    double plot_margin[4], legend_margin[4];                                     /* pt */
} CyThemeArgs;
#define CY_THEME_ARGS(...)                                                     \
    ((CyThemeArgs){ .legend_position_inside = { CY_NA, CY_NA }, .legend_byrow = -1, \
                    .plot_tag_position_xy = { CY_NA, CY_NA },                  \
                    .legend_key_size = CY_NA, .legend_spacing = CY_NA,         \
                    .legend_box_spacing = CY_NA, .axis_ticks_length = CY_NA,   \
                    .plot_margin = { CY_NA, CY_NA, CY_NA, CY_NA },             \
                    .legend_margin = { CY_NA, CY_NA, CY_NA, CY_NA },           \
                    ._cy = 0, __VA_ARGS__ })

/*
 * Facet strip labellers (ggplot2's labellers):
 *   label_value()            the values (the default)
 *   label_both()             "variable: value"; .sep sets ": "
 *   label_context()          label_value for one variable, else label_both
 *   label_wrap_gen(width)    the values wrapped into lines shorter than width
 *   as_labeller(cy_s("f", "Front", "r", "Rear"))
 *                            a lookup table, value then label; values not in
 *                            it are labelled "NA", as in ggplot2
 *   labeller(...)            one labeller per variable or margin:
 *     labeller(.vars = { { "cyl", &label_both() },
 *                        { "drv", &as_labeller(cy_s("f", "Front")) } })
 *     labeller(.rows = &label_both())   every row variable (facet_grid)
 *     labeller(.cols = &label_both())   every column variable
 *   The labeller's own kind (labeller(.fn = "label_both")) is ggplot2's
 *   .default; inside labeller() a lookup keeps values it does not list.
 * .multi_line = 0 puts several variables on one strip, joined by ", ".
 *   ->facet_wrap("~ cyl + drv", .labeller = label_both())
 *   ->facet_grid("drv ~ cyl", .labeller = labeller(.rows = &label_both()))
 */
typedef struct CyLabeller CyLabeller;
typedef struct {
    const char *var;            /* a facet variable */
    const CyLabeller *labeller; /* its labeller */
} CyVarLabeller;
struct CyLabeller {
    int _cy;
    const char *fn;      /* "label_value" (NULL), "label_both", "label_context",
                          * "label_wrap_gen" */
    CyStrings lookup;    /* as_labeller(): value, label, value, label, ... */
    const char *sep;     /* label_both: between name and value (": ") */
    int width;           /* label_wrap_gen: line width in characters (25) */
    int multi_line;      /* 1: one strip per variable (default); 0: one strip */
    const CyLabeller *rows, *cols; /* labeller(): margin labellers */
    CyVarLabeller vars[4];         /* labeller(): per-variable labellers */
    int per_variable_;   /* set by labeller() */
};
#define CY_LABELLER_(f, ...) ((CyLabeller){ .fn = f, .multi_line = -1, ._cy = 0, __VA_ARGS__ })
#define cy_label_value(...) CY_LABELLER_("label_value", __VA_ARGS__)
#define cy_label_both(...) CY_LABELLER_("label_both", __VA_ARGS__)
#define cy_label_context(...) CY_LABELLER_("label_context", __VA_ARGS__)
#define cy_label_wrap_gen(...) CY_LABELLER_("label_wrap_gen", .width = __VA_ARGS__)
#define cy_as_labeller(...) CY_LABELLER_(NULL, .lookup = __VA_ARGS__)
#define cy_labeller(...) ((CyLabeller){ .multi_line = -1, .per_variable_ = 1, ._cy = 0, __VA_ARGS__ })

/*
 * Facets (ggplot2's facet_wrap(), facet_grid()). The formula is positional:
 *   ->facet_wrap("~ class")   ->facet_wrap("~ cyl + drv", .ncol = 3)
 *   ->facet_grid("drv ~ cyl") ->facet_grid(". ~ year", .scales = "free_x")
 * scales: "fixed" (default), "free", "free_x", "free_y".
 * labeller: the strip labels (see above; default label_value()).
 */
typedef struct {
    int _cy;
    const char *facets;
    int nrow, ncol;      /* 0 = automatic */
    const char *scales;
    CyLabeller labeller;
} CyFacetWrapArgs;
typedef struct {
    int _cy;
    const char *rows;    /* the formula "rows ~ cols" */
    const char *scales;
    CyLabeller labeller;
} CyFacetGridArgs;

/*
 * SVG output: the same drawing as render(), as an SVG 1.1 document with
 * native paths, clip paths, selectable text (Liberation Sans, laid out with
 * cyplot's metrics) and geom_raster as an embedded PNG.
 *   ->save_svg("plot.svg", 800, 600)              0 on success
 *   char *svg = ...->render_svg(800, 600);       free with cy_string_free()
 * width and height are in pixels at .dpi (96); .text_as_paths = 1 writes
 * glyph outlines instead of text (exact, not selectable).
 */
typedef struct {
    int _cy;
    const char *path;
    int width, height;
    double dpi;
    int text_as_paths;
} CySvgSaveArgs;
typedef struct {
    int _cy;
    int width, height;
    double dpi;
    int text_as_paths;
} CySvgArgs;
#define CY_SVG_SAVE_ARGS(...) ((CySvgSaveArgs){ .dpi = 96, ._cy = 0, __VA_ARGS__ })
#define CY_SVG_ARGS(...) ((CySvgArgs){ .dpi = 96, ._cy = 0, __VA_ARGS__ })

/*
 * PDF output (PDF 1.4, one page): the same drawing as render(), with
 * vector paths, transparency, selectable text in the embedded Liberation
 * Sans faces (subsets) and geom_raster as an image.
 *   ->save_pdf("plot.pdf", 800, 600)     0 on success
 * width and height are in pixels at .dpi (96); the page is that size in
 * points (800 x 600 px at 96 dpi: 600 x 450 pt).
 */
typedef struct {
    int _cy;
    const char *path;
    int width, height;
    double dpi;
} CyPdfSaveArgs;
#define CY_PDF_SAVE_ARGS(...) ((CyPdfSaveArgs){ .dpi = 96, ._cy = 0, __VA_ARGS__ })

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
    int _cy;
    const char *filename;
    double width, height;
    const char *units;
    double dpi;
    const char *device; /* "png", "svg", "pdf"; NULL: the extension */
    int text_as_paths;  /* SVG only */
    int compression;    /* PNG only: zlib level 0..9; -1 (default): 6 */
} CyGgsaveArgs;
#define CY_GGSAVE_ARGS(...)                                                    \
    ((CyGgsaveArgs){ .width = CY_NA, .height = CY_NA, .dpi = 300,              \
                     .compression = -1, ._cy = 0, __VA_ARGS__ })

/* Frees a string returned by cyplot (render_svg()). NULL is ignored. */
CYPLOT_API void cy_string_free(char *s);

/*
 * Plot methods (fluent; they act on the current plot). See the short names
 * below for the ggplot2-style spellings.
 */
#define CY_PLOT_METHODS(M)                                                     \
    M(CyPlot *, keep, (void), CY_PLOT_SINK)                                    \
    M(CyPlot *, threads, (int n), CY_PLOT_SINK)                                \
    M(CyPlot *, geom_point_, (CyLayerArgs a), CY_PLOT_SINK)                    \
    M(CyPlot *, geom_line_, (CyLayerArgs a), CY_PLOT_SINK)                     \
    M(CyPlot *, geom_path_, (CyLayerArgs a), CY_PLOT_SINK)                     \
    M(CyPlot *, geom_col_, (CyLayerArgs a), CY_PLOT_SINK)                      \
    M(CyPlot *, geom_bar_, (CyLayerArgs a), CY_PLOT_SINK)                      \
    M(CyPlot *, geom_histogram_, (CyLayerArgs a), CY_PLOT_SINK)                \
    M(CyPlot *, geom_area_, (CyLayerArgs a), CY_PLOT_SINK)                     \
    M(CyPlot *, geom_text_, (CyLayerArgs a), CY_PLOT_SINK)                     \
    M(CyPlot *, geom_label_, (CyLayerArgs a), CY_PLOT_SINK)                    \
    M(CyPlot *, geom_hline_, (CyLayerArgs a), CY_PLOT_SINK)                    \
    M(CyPlot *, geom_vline_, (CyLayerArgs a), CY_PLOT_SINK)                    \
    M(CyPlot *, geom_abline_, (CyLayerArgs a), CY_PLOT_SINK)                   \
    M(CyPlot *, geom_boxplot_, (CyLayerArgs a), CY_PLOT_SINK)                  \
    M(CyPlot *, geom_density_, (CyLayerArgs a), CY_PLOT_SINK)                  \
    M(CyPlot *, geom_violin_, (CyLayerArgs a), CY_PLOT_SINK)                   \
    M(CyPlot *, geom_ribbon_, (CyLayerArgs a), CY_PLOT_SINK)                   \
    M(CyPlot *, geom_smooth_, (CyLayerArgs a), CY_PLOT_SINK)                   \
    M(CyPlot *, geom_errorbar_, (CyLayerArgs a), CY_PLOT_SINK)                 \
    M(CyPlot *, geom_linerange_, (CyLayerArgs a), CY_PLOT_SINK)                \
    M(CyPlot *, geom_pointrange_, (CyLayerArgs a), CY_PLOT_SINK)               \
    M(CyPlot *, geom_crossbar_, (CyLayerArgs a), CY_PLOT_SINK)                 \
    M(CyPlot *, geom_segment_, (CyLayerArgs a), CY_PLOT_SINK)                  \
    M(CyPlot *, geom_rect_, (CyLayerArgs a), CY_PLOT_SINK)                     \
    M(CyPlot *, geom_step_, (CyLayerArgs a), CY_PLOT_SINK)                     \
    M(CyPlot *, geom_freqpoly_, (CyLayerArgs a), CY_PLOT_SINK)                 \
    M(CyPlot *, geom_jitter_, (CyLayerArgs a), CY_PLOT_SINK)                   \
    M(CyPlot *, geom_tile_, (CyLayerArgs a), CY_PLOT_SINK)                     \
    M(CyPlot *, geom_raster_, (CyLayerArgs a), CY_PLOT_SINK)                   \
    M(CyPlot *, geom_rug_, (CyLayerArgs a), CY_PLOT_SINK)                      \
    M(CyPlot *, geom_contour_, (CyLayerArgs a), CY_PLOT_SINK)                  \
    M(CyPlot *, geom_density_2d_, (CyLayerArgs a), CY_PLOT_SINK)               \
    M(CyPlot *, geom_bin_2d_, (CyLayerArgs a), CY_PLOT_SINK)                   \
    M(CyPlot *, geom_hex_, (CyLayerArgs a), CY_PLOT_SINK)                      \
    M(CyPlot *, geom_polygon_, (CyLayerArgs a), CY_PLOT_SINK)                  \
    M(CyPlot *, geom_surface_, (CyLayerArgs a), CY_PLOT_SINK)                  \
    M(CyPlot *, labs_, (CyLabsArgs a), CY_PLOT_SINK)                           \
    M(CyPlot *, xlab_, (CyLabelArg a), CY_PLOT_SINK)                           \
    M(CyPlot *, scale_x_continuous_, (CyScaleContinuousArgs a), CY_PLOT_SINK)  \
    M(CyPlot *, scale_y_continuous_, (CyScaleContinuousArgs a), CY_PLOT_SINK)  \
    M(CyPlot *, scale_z_continuous_, (CyScaleContinuousArgs a), CY_PLOT_SINK)  \
    M(CyPlot *, zlim, (double lo, double hi), CY_PLOT_SINK)                    \
    M(CyPlot *, scale_x_log10_, (CyScaleContinuousArgs a), CY_PLOT_SINK)       \
    M(CyPlot *, scale_y_log10_, (CyScaleContinuousArgs a), CY_PLOT_SINK)       \
    M(CyPlot *, scale_x_sqrt_, (CyScaleContinuousArgs a), CY_PLOT_SINK)        \
    M(CyPlot *, scale_y_sqrt_, (CyScaleContinuousArgs a), CY_PLOT_SINK)        \
    M(CyPlot *, scale_x_reverse_, (CyScaleContinuousArgs a), CY_PLOT_SINK)     \
    M(CyPlot *, scale_y_reverse_, (CyScaleContinuousArgs a), CY_PLOT_SINK)     \
    M(CyPlot *, scale_x_discrete_, (CyScaleDiscreteArgs a), CY_PLOT_SINK)      \
    M(CyPlot *, scale_y_discrete_, (CyScaleDiscreteArgs a), CY_PLOT_SINK)      \
    M(CyPlot *, scale_x_date_, (CyScaleDateArgs a), CY_PLOT_SINK)              \
    M(CyPlot *, scale_y_date_, (CyScaleDateArgs a), CY_PLOT_SINK)              \
    M(CyPlot *, scale_x_datetime_, (CyScaleDateArgs a), CY_PLOT_SINK)          \
    M(CyPlot *, scale_y_datetime_, (CyScaleDateArgs a), CY_PLOT_SINK)          \
    M(CyPlot *, scale_colour_viridis_d_, (CyScaleViridisDArgs a), CY_PLOT_SINK)                         \
    M(CyPlot *, scale_fill_viridis_d_, (CyScaleViridisDArgs a), CY_PLOT_SINK)                           \
    M(CyPlot *, scale_colour_viridis_c_, (CyScaleViridisCArgs a), CY_PLOT_SINK)                         \
    M(CyPlot *, scale_fill_viridis_c_, (CyScaleViridisCArgs a), CY_PLOT_SINK)                           \
    M(CyPlot *, scale_colour_viridis_b_, (CyScaleViridisCArgs a), CY_PLOT_SINK)                         \
    M(CyPlot *, scale_fill_viridis_b_, (CyScaleViridisCArgs a), CY_PLOT_SINK)                           \
    M(CyPlot *, scale_colour_brewer_, (CyScaleBrewerArgs a), CY_PLOT_SINK)           \
    M(CyPlot *, scale_fill_brewer_, (CyScaleBrewerArgs a), CY_PLOT_SINK)             \
    M(CyPlot *, scale_colour_distiller_, (CyScaleDistillerArgs a), CY_PLOT_SINK)     \
    M(CyPlot *, scale_fill_distiller_, (CyScaleDistillerArgs a), CY_PLOT_SINK)       \
    M(CyPlot *, scale_colour_fermenter_, (CyScaleDistillerArgs a), CY_PLOT_SINK)     \
    M(CyPlot *, scale_fill_fermenter_, (CyScaleDistillerArgs a), CY_PLOT_SINK)       \
    M(CyPlot *, scale_colour_gradient_, (CyScaleGradientArgs a), CY_PLOT_SINK)         \
    M(CyPlot *, scale_fill_gradient_, (CyScaleGradientArgs a), CY_PLOT_SINK)           \
    M(CyPlot *, scale_colour_gradient2_, (CyScaleGradientArgs a), CY_PLOT_SINK)        \
    M(CyPlot *, scale_fill_gradient2_, (CyScaleGradientArgs a), CY_PLOT_SINK)          \
    M(CyPlot *, scale_colour_gradientn_, (CyScaleGradientArgs a), CY_PLOT_SINK)        \
    M(CyPlot *, scale_fill_gradientn_, (CyScaleGradientArgs a), CY_PLOT_SINK)          \
    M(CyPlot *, scale_colour_continuous_, (CyScaleGradientArgs a), CY_PLOT_SINK)       \
    M(CyPlot *, scale_fill_continuous_, (CyScaleGradientArgs a), CY_PLOT_SINK)         \
    M(CyPlot *, scale_colour_manual_, (CyScaleManualArgs a), CY_PLOT_SINK)          \
    M(CyPlot *, scale_fill_manual_, (CyScaleManualArgs a), CY_PLOT_SINK)            \
    M(CyPlot *, scale_size_manual_, (CyScaleManualArgs a), CY_PLOT_SINK)            \
    M(CyPlot *, scale_shape_manual_, (CyScaleManualArgs a), CY_PLOT_SINK)           \
    M(CyPlot *, scale_linetype_manual_, (CyScaleManualArgs a), CY_PLOT_SINK)        \
    M(CyPlot *, scale_alpha_manual_, (CyScaleManualArgs a), CY_PLOT_SINK)           \
    M(CyPlot *, scale_linewidth_manual_, (CyScaleManualArgs a), CY_PLOT_SINK)       \
    M(CyPlot *, scale_colour_identity_, (CyScaleManualArgs a), CY_PLOT_SINK)        \
    M(CyPlot *, scale_fill_identity_, (CyScaleManualArgs a), CY_PLOT_SINK)          \
    M(CyPlot *, scale_size_identity_, (CyScaleManualArgs a), CY_PLOT_SINK)          \
    M(CyPlot *, scale_shape_identity_, (CyScaleManualArgs a), CY_PLOT_SINK)         \
    M(CyPlot *, scale_linetype_identity_, (CyScaleManualArgs a), CY_PLOT_SINK)      \
    M(CyPlot *, scale_alpha_identity_, (CyScaleManualArgs a), CY_PLOT_SINK)         \
    M(CyPlot *, scale_linewidth_identity_, (CyScaleManualArgs a), CY_PLOT_SINK)     \
    M(CyPlot *, ylab_, (CyLabelArg a), CY_PLOT_SINK)                           \
    M(CyPlot *, ggtitle_, (CyTitleArgs a), CY_PLOT_SINK)                       \
    M(CyPlot *, annotate_, (CyAnnotateArgs a), CY_PLOT_SINK)                   \
    M(CyPlot *, coord_cartesian_, (CyCoordArgs a), CY_PLOT_SINK)               \
    M(CyPlot *, coord_flip_, (CyCoordArgs a), CY_PLOT_SINK)                    \
    M(CyPlot *, coord_fixed_, (CyCoordArgs a), CY_PLOT_SINK)                   \
    M(CyPlot *, coord_transform_, (CyCoordArgs a), CY_PLOT_SINK)               \
    M(CyPlot *, coord_polar_, (CyCoordArgs a), CY_PLOT_SINK)                   \
    M(CyPlot *, coord_3d_, (CyCoord3dArgs a), CY_PLOT_SINK)                    \
    M(CyPlot *, coord_radial_, (CyCoordArgs a), CY_PLOT_SINK)                  \
    M(CyPlot *, guides_, (CyGuidesArgs a), CY_PLOT_SINK)                       \
    M(CyPlot *, theme_grey_, (CyThemeBaseArgs a), CY_PLOT_SINK)                \
    M(CyPlot *, theme_, (CyThemeArgs a), CY_PLOT_SINK)                         \
    M(CyPlot *, theme_bw_, (CyThemeBaseArgs a), CY_PLOT_SINK)                  \
    M(CyPlot *, theme_minimal_, (CyThemeBaseArgs a), CY_PLOT_SINK)             \
    M(CyPlot *, theme_classic_, (CyThemeBaseArgs a), CY_PLOT_SINK)             \
    M(CyPlot *, theme_light_, (CyThemeBaseArgs a), CY_PLOT_SINK)               \
    M(CyPlot *, theme_dark_, (CyThemeBaseArgs a), CY_PLOT_SINK)                \
    M(CyPlot *, theme_void_, (CyThemeBaseArgs a), CY_PLOT_SINK)                \
    M(CyPlot *, facet_wrap_, (CyFacetWrapArgs a), CY_PLOT_SINK)                \
    M(CyPlot *, facet_grid_, (CyFacetGridArgs a), CY_PLOT_SINK)                \
    M(CyImage *, render, (int width, int height), NULL)                        \
    M(CyImage *, render_dpi, (int width, int height, double dpi), NULL)        \
    M(int, save_png, (const char *path, int width, int height), -1)            \
    M(char *, render_svg_, (CySvgArgs a), NULL)                                \
    M(int, save_svg_, (CySvgSaveArgs a), -1)                                   \
    M(int, save_pdf_, (CyPdfSaveArgs a), -1)                                   \
    M(int, ggsave_, (CyGgsaveArgs a), -1)

/*
 * ->render(width, height) draws the plot at 96 dpi and returns a new image
 * (free it with cy_image_free), or NULL on error (see cyplot_last_error()).
 * ->render_dpi(width, height, dpi) scales text, points and lines with dpi.
 * A plot that was not kept (no ->$$) is freed by render, so a one-shot
 * chain needs no cleanup:
 *   Image *img = cyplot(mtcars, aes("wt", "mpg"))->geom_point()->render(800, 600);
 */

struct CyPlot {
    CyObj obj;
    CyPlot *(*bind)(CyPlot *self);
    CY_PLOT_METHODS(CY_METHOD_MEMBER)
    struct cy_plot_impl *impl_; /* private */
};

/* Creates a plot (ephemeral; becomes the current plot). Takes ownership of
 * an ephemeral data frame, and shares a kept one. */
CYPLOT_API CyPlot *cy_cyplot_(CyPlotArgs a);
#define cy_cyplot(...) cy_cyplot_(CY_ARGS(CyPlotArgs, __VA_ARGS__))

/* Releases a plot (also fine for one that was never kept). */
CYPLOT_API void cyplot_free(CyPlot *p);

/* ------------------------------------------------------------------------ */
/* Short names (define CYPLOT_NO_SHORT_NAMES to disable)                     */
/* ------------------------------------------------------------------------ */
#ifndef CYPLOT_NO_SHORT_NAMES
#define sec_axis(...) cy_sec_axis(__VA_ARGS__)
#define dup_axis(...) cy_dup_axis(__VA_ARGS__)
#define arrow(...) cy_arrow(__VA_ARGS__)
#define label_value(...) cy_label_value(__VA_ARGS__)
#define label_both(...) cy_label_both(__VA_ARGS__)
#define label_context(...) cy_label_context(__VA_ARGS__)
#define label_wrap_gen(...) cy_label_wrap_gen(__VA_ARGS__)
#define as_labeller(...) cy_as_labeller(__VA_ARGS__)
#define labeller(...) cy_labeller(__VA_ARGS__)
typedef CyImage Image;
#define image_new      cy_image_new
#define image_free     cy_image_free
#define image_save_png cy_image_save_png
#define image_convert cy_image_convert

typedef CyDataFrame DataFrame;
#define df_new cy_df_new
#define df_free cy_df_free
#define col_d(...) col_d_(CY_ARGS(CyColNumArgs, __VA_ARGS__))
#define col_i(...) col_i_(CY_ARGS(CyColIntArgs, __VA_ARGS__))
#define col_s(...) col_s_(CY_ARGS(CyColStrArgs, __VA_ARGS__))
#define col_date(...) col_date_(CY_ARGS(CyColStrArgs, __VA_ARGS__))
#define col_datetime(...) col_datetime_(CY_ARGS(CyColStrArgs, __VA_ARGS__))
#define col_f(...) col_f_(CY_ARGS(CyColFactorArgs, __VA_ARGS__))
#define rownames(...) rownames_(CY_ARGS(CyRownamesArgs, __VA_ARGS__))
#define read_csv(...) cy_read_csv(__VA_ARGS__)
#define df_from_csv(...) cy_read_csv(__VA_ARGS__)

typedef CyPlot Plot;
#define cyplot(...) cy_cyplot(__VA_ARGS__)
#define aes(...) CY_ARGS(CyAes, __VA_ARGS__)
#define geom_point(...) geom_point_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_line(...) geom_line_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_path(...) geom_path_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_col(...) geom_col_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_bar(...) geom_bar_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_histogram(...) geom_histogram_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_area(...) geom_area_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_text(...) geom_text_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_label(...) geom_label_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_hline(...) geom_hline_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_vline(...) geom_vline_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_abline(...) geom_abline_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_boxplot(...) geom_boxplot_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_density(...) geom_density_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_violin(...) geom_violin_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_ribbon(...) geom_ribbon_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_smooth(...) geom_smooth_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_errorbar(...) geom_errorbar_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_linerange(...) geom_linerange_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_pointrange(...) geom_pointrange_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_crossbar(...) geom_crossbar_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_segment(...) geom_segment_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_rect(...) geom_rect_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_step(...) geom_step_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_freqpoly(...) geom_freqpoly_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_jitter(...) geom_jitter_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_tile(...) geom_tile_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_raster(...) geom_raster_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_rug(...) geom_rug_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_contour(...) geom_contour_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_density_2d(...) geom_density_2d_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_bin_2d(...) geom_bin_2d_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_hex(...) geom_hex_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_polygon(...) geom_polygon_(CY_LAYER_ARGS(__VA_ARGS__))
#define geom_surface(...) geom_surface_(CY_LAYER_ARGS(__VA_ARGS__))
#define labs(...) labs_(CY_ARGS(CyLabsArgs, __VA_ARGS__))
#define xlab(...) xlab_(CY_ARGS(CyLabelArg, __VA_ARGS__))
#define scale_x_continuous(...) scale_x_continuous_(CY_SCALE_CONTINUOUS_ARGS(__VA_ARGS__))
#define scale_y_continuous(...) scale_y_continuous_(CY_SCALE_CONTINUOUS_ARGS(__VA_ARGS__))
#define scale_z_continuous(...) scale_z_continuous_(CY_SCALE_CONTINUOUS_ARGS(__VA_ARGS__))
#define scale_x_log10(...) scale_x_log10_(CY_SCALE_CONTINUOUS_ARGS(__VA_ARGS__))
#define scale_y_log10(...) scale_y_log10_(CY_SCALE_CONTINUOUS_ARGS(__VA_ARGS__))
#define scale_x_sqrt(...) scale_x_sqrt_(CY_SCALE_CONTINUOUS_ARGS(__VA_ARGS__))
#define scale_y_sqrt(...) scale_y_sqrt_(CY_SCALE_CONTINUOUS_ARGS(__VA_ARGS__))
#define scale_x_reverse(...) scale_x_reverse_(CY_SCALE_CONTINUOUS_ARGS(__VA_ARGS__))
#define scale_y_reverse(...) scale_y_reverse_(CY_SCALE_CONTINUOUS_ARGS(__VA_ARGS__))
#define scale_x_discrete(...) scale_x_discrete_(CY_ARGS(CyScaleDiscreteArgs, __VA_ARGS__))
#define scale_y_discrete(...) scale_y_discrete_(CY_ARGS(CyScaleDiscreteArgs, __VA_ARGS__))
#define expansion(...) cy_expansion(__VA_ARGS__)
#define scale_x_date(...) scale_x_date_(CY_ARGS(CyScaleDateArgs, __VA_ARGS__))
#define scale_y_date(...) scale_y_date_(CY_ARGS(CyScaleDateArgs, __VA_ARGS__))
#define scale_x_datetime(...) scale_x_datetime_(CY_ARGS(CyScaleDateArgs, __VA_ARGS__))
#define scale_y_datetime(...) scale_y_datetime_(CY_ARGS(CyScaleDateArgs, __VA_ARGS__))
#define label_number(...) cy_label_number(__VA_ARGS__)
#define label_comma(...) cy_label_comma(__VA_ARGS__)
#define label_percent(...) cy_label_percent(__VA_ARGS__)
#define label_dollar(...) cy_label_dollar(__VA_ARGS__)
#define label_scientific(...) cy_label_scientific(__VA_ARGS__)
#define scale_colour_viridis_d(...) scale_colour_viridis_d_(CY_SCALE_VIRIDIS_D_ARGS(__VA_ARGS__))
#define scale_fill_viridis_d(...) scale_fill_viridis_d_(CY_SCALE_VIRIDIS_D_ARGS(__VA_ARGS__))
#define scale_colour_viridis_c(...) scale_colour_viridis_c_(CY_SCALE_VIRIDIS_C_ARGS(__VA_ARGS__))
#define scale_fill_viridis_c(...) scale_fill_viridis_c_(CY_SCALE_VIRIDIS_C_ARGS(__VA_ARGS__))
#define scale_colour_viridis_b(...) scale_colour_viridis_b_(CY_SCALE_VIRIDIS_C_ARGS(__VA_ARGS__))
#define scale_fill_viridis_b(...) scale_fill_viridis_b_(CY_SCALE_VIRIDIS_C_ARGS(__VA_ARGS__))
#define scale_color_viridis_d(...) scale_colour_viridis_d(__VA_ARGS__)
#define scale_color_viridis_c(...) scale_colour_viridis_c(__VA_ARGS__)
#define scale_color_viridis_b(...) scale_colour_viridis_b(__VA_ARGS__)
#define scale_colour_brewer(...) scale_colour_brewer_(CY_ARGS(CyScaleBrewerArgs, __VA_ARGS__))
#define scale_fill_brewer(...) scale_fill_brewer_(CY_ARGS(CyScaleBrewerArgs, __VA_ARGS__))
#define scale_colour_distiller(...) scale_colour_distiller_(CY_SCALE_DISTILLER_ARGS(__VA_ARGS__))
#define scale_fill_distiller(...) scale_fill_distiller_(CY_SCALE_DISTILLER_ARGS(__VA_ARGS__))
#define scale_colour_fermenter(...) scale_colour_fermenter_(CY_SCALE_DISTILLER_ARGS(__VA_ARGS__))
#define scale_fill_fermenter(...) scale_fill_fermenter_(CY_SCALE_DISTILLER_ARGS(__VA_ARGS__))
#define scale_color_brewer(...) scale_colour_brewer(__VA_ARGS__)
#define scale_color_distiller(...) scale_colour_distiller(__VA_ARGS__)
#define scale_color_fermenter(...) scale_colour_fermenter(__VA_ARGS__)
#define scale_colour_gradient(...) scale_colour_gradient_(CY_SCALE_GRADIENT_ARGS(__VA_ARGS__))
#define scale_fill_gradient(...) scale_fill_gradient_(CY_SCALE_GRADIENT_ARGS(__VA_ARGS__))
#define scale_colour_gradient2(...) scale_colour_gradient2_(CY_SCALE_GRADIENT_ARGS(__VA_ARGS__))
#define scale_fill_gradient2(...) scale_fill_gradient2_(CY_SCALE_GRADIENT_ARGS(__VA_ARGS__))
#define scale_colour_gradientn(...) scale_colour_gradientn_(CY_SCALE_GRADIENT_ARGS(__VA_ARGS__))
#define scale_fill_gradientn(...) scale_fill_gradientn_(CY_SCALE_GRADIENT_ARGS(__VA_ARGS__))
#define scale_colour_continuous(...) scale_colour_continuous_(CY_SCALE_GRADIENT_ARGS(__VA_ARGS__))
#define scale_fill_continuous(...) scale_fill_continuous_(CY_SCALE_GRADIENT_ARGS(__VA_ARGS__))
#define scale_color_gradient(...) scale_colour_gradient(__VA_ARGS__)
#define scale_color_gradient2(...) scale_colour_gradient2(__VA_ARGS__)
#define scale_color_gradientn(...) scale_colour_gradientn(__VA_ARGS__)
#define scale_color_continuous(...) scale_colour_continuous(__VA_ARGS__)
#define scale_colour_manual(...) scale_colour_manual_(CY_ARGS(CyScaleManualArgs, __VA_ARGS__))
#define scale_fill_manual(...) scale_fill_manual_(CY_ARGS(CyScaleManualArgs, __VA_ARGS__))
#define scale_size_manual(...) scale_size_manual_(CY_ARGS(CyScaleManualArgs, __VA_ARGS__))
#define scale_shape_manual(...) scale_shape_manual_(CY_ARGS(CyScaleManualArgs, __VA_ARGS__))
#define scale_linetype_manual(...) scale_linetype_manual_(CY_ARGS(CyScaleManualArgs, __VA_ARGS__))
#define scale_alpha_manual(...) scale_alpha_manual_(CY_ARGS(CyScaleManualArgs, __VA_ARGS__))
#define scale_linewidth_manual(...) scale_linewidth_manual_(CY_ARGS(CyScaleManualArgs, __VA_ARGS__))
#define scale_colour_identity(...) scale_colour_identity_(CY_ARGS(CyScaleManualArgs, __VA_ARGS__))
#define scale_fill_identity(...) scale_fill_identity_(CY_ARGS(CyScaleManualArgs, __VA_ARGS__))
#define scale_size_identity(...) scale_size_identity_(CY_ARGS(CyScaleManualArgs, __VA_ARGS__))
#define scale_shape_identity(...) scale_shape_identity_(CY_ARGS(CyScaleManualArgs, __VA_ARGS__))
#define scale_linetype_identity(...) scale_linetype_identity_(CY_ARGS(CyScaleManualArgs, __VA_ARGS__))
#define scale_alpha_identity(...) scale_alpha_identity_(CY_ARGS(CyScaleManualArgs, __VA_ARGS__))
#define scale_linewidth_identity(...) scale_linewidth_identity_(CY_ARGS(CyScaleManualArgs, __VA_ARGS__))
#define scale_color_manual(...) scale_colour_manual(__VA_ARGS__)
#define scale_color_identity(...) scale_colour_identity(__VA_ARGS__)
#define ylab(...) ylab_(CY_ARGS(CyLabelArg, __VA_ARGS__))
#define ggtitle(...) ggtitle_(CY_ARGS(CyTitleArgs, __VA_ARGS__))
#define annotate(...) annotate_(CY_ANNOTATE_ARGS(__VA_ARGS__))
#define render_svg(...) render_svg_(CY_SVG_ARGS(__VA_ARGS__))
#define save_svg(...) save_svg_(CY_SVG_SAVE_ARGS(__VA_ARGS__))
#define save_pdf(...) save_pdf_(CY_PDF_SAVE_ARGS(__VA_ARGS__))
#define ggsave(...) ggsave_(CY_GGSAVE_ARGS(__VA_ARGS__))
#define coord_cartesian(...) coord_cartesian_(CY_COORD_ARGS(__VA_ARGS__))
#define coord_flip(...) coord_flip_(CY_COORD_ARGS(__VA_ARGS__))
#define coord_fixed(...) coord_fixed_(CY_COORD_ARGS(.ratio = 1, __VA_ARGS__))
#define coord_equal(...) coord_fixed(__VA_ARGS__)
#define coord_transform(...) coord_transform_(CY_COORD_ARGS(__VA_ARGS__))
#define coord_trans(...) coord_transform_(CY_COORD_ARGS_DEPRECATED_(cy_deprecated_coord_trans_, __VA_ARGS__))
#define coord_polar(...) coord_polar_(CY_COORD_ARGS(.direction = 1, __VA_ARGS__))
#define coord_3d(...) coord_3d_(CY_COORD3D_ARGS(__VA_ARGS__))
#define coord_radial(...) \
    coord_radial_(CY_COORD_ARGS(.end = CY_NA, .r_axis_inside = CY_NA, __VA_ARGS__))
#define position_dodge(...) cy_position_dodge(__VA_ARGS__)
#define position_dodge2(...) cy_position_dodge2(__VA_ARGS__)
#define position_identity() cy_position_identity()
#define position_stack(...) cy_position_stack(__VA_ARGS__)
#define position_fill(...) cy_position_fill(__VA_ARGS__)
#define position_jitter(...) cy_position_jitter(__VA_ARGS__)
#define position_nudge(...) cy_position_nudge(__VA_ARGS__)
#define guides(...) guides_(CY_ARGS(CyGuidesArgs, __VA_ARGS__))
#define theme_grey(...) theme_grey_(CY_THEME_BASE_ARGS(__VA_ARGS__))
#define theme_gray(...) theme_grey_(CY_THEME_BASE_ARGS(__VA_ARGS__))
#define theme_bw(...) theme_bw_(CY_THEME_BASE_ARGS(__VA_ARGS__))
#define theme_minimal(...) theme_minimal_(CY_THEME_BASE_ARGS(__VA_ARGS__))
#define theme_classic(...) theme_classic_(CY_THEME_BASE_ARGS(__VA_ARGS__))
#define theme_light(...) theme_light_(CY_THEME_BASE_ARGS(__VA_ARGS__))
#define theme_dark(...) theme_dark_(CY_THEME_BASE_ARGS(__VA_ARGS__))
#define theme_void(...) theme_void_(CY_THEME_BASE_ARGS(__VA_ARGS__))
#define facet_wrap(...) facet_wrap_(CY_ARGS(CyFacetWrapArgs, __VA_ARGS__))
#define facet_grid(...) facet_grid_(CY_ARGS(CyFacetGridArgs, __VA_ARGS__))
#define theme(...) theme_(CY_THEME_ARGS(__VA_ARGS__))
#define element_text(...) cy_element_text(__VA_ARGS__)
#define element_line(...) cy_element_line(__VA_ARGS__)
#define element_rect(...) cy_element_rect(__VA_ARGS__)
#define element_blank() cy_element_blank()
#define rel(x) cy_rel(x)
/* datasets (object-like, as in R: cyplot(mtcars, ...)); define
 * CYPLOT_NO_DATASET_NAMES if these names clash with your own variables */
#ifndef CYPLOT_NO_DATASET_NAMES
#define mtcars cy_dataset("mtcars")
#define iris cy_dataset("iris")
#define mpg cy_dataset("mpg")
#define economics cy_dataset("economics")
#endif
#endif

#ifdef __cplusplus
}
#endif

#endif /* CYPLOT_H */
