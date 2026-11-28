/*
 * ccplot — a ggplot2-style grammar-of-graphics plotting library in pure C11.
 * SPDX-License-Identifier: MIT
 */
#ifndef CCPLOT_H
#define CCPLOT_H

#include <stdint.h>

#define CCPLOT_VERSION_MAJOR 0
#define CCPLOT_VERSION_MINOR 0
#define CCPLOT_VERSION_PATCH 1
#define CCPLOT_VERSION_STRING "0.0.1"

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
    CC_COL_FACTOR = 3  /* level codes 0..nlevels-1; NA is -1      */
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
 * Unknown names give a failed data frame. Short names: mtcars, iris, mpg.
 */
CcDataFrame *cc_dataset(const char *name);

/* ------------------------------------------------------------------------ */
/* Short names (define CCPLOT_NO_SHORT_NAMES to disable)                     */
/* ------------------------------------------------------------------------ */
#ifndef CCPLOT_NO_SHORT_NAMES
typedef CcImage Image;
#define image_new      cc_image_new
#define image_free     cc_image_free
#define image_save_png cc_image_save_png

typedef CcDataFrame DataFrame;
#define df_new cc_df_new
#define df_free cc_df_free
#define col_d(...) col_d_(CC_ARGS(CcColNumArgs, __VA_ARGS__))
#define col_i(...) col_i_(CC_ARGS(CcColIntArgs, __VA_ARGS__))
#define col_s(...) col_s_(CC_ARGS(CcColStrArgs, __VA_ARGS__))
#define col_f(...) col_f_(CC_ARGS(CcColFactorArgs, __VA_ARGS__))
#define rownames(...) rownames_(CC_ARGS(CcRownamesArgs, __VA_ARGS__))
#define read_csv(...) cc_read_csv(__VA_ARGS__)
#define df_from_csv(...) cc_read_csv(__VA_ARGS__)
/* datasets (object-like, as in R: ccplot(mtcars, ...)); define
 * CCPLOT_NO_DATASET_NAMES if these names clash with your own variables */
#ifndef CCPLOT_NO_DATASET_NAMES
#define mtcars cc_dataset("mtcars")
#define iris cc_dataset("iris")
#define mpg cc_dataset("mpg")
#endif
#endif

#ifdef __cplusplus
}
#endif

#endif /* CCPLOT_H */
