/* SPDX-License-Identifier: MIT */
#include "data/frame.h"
#include "data/datetime.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define DF_MAGIC 0xDA7AF4A3u

int cy_is_na(double v) { return v != v; }

/* ------------------------------------------------------------------------ */
/* Type, allocation, destruction                                             */
/* ------------------------------------------------------------------------ */

static void free_column(cy_column *c, int nrow)
{
    free(c->name);
    free(c->num);
    if (c->str)
        for (int i = 0; i < nrow; i++) free(c->str[i]);
    free(c->str);
    free(c->codes);
    if (c->levels)
        for (int k = 0; k < c->nlevels; k++) free(c->levels[k]);
    free(c->levels);
    memset(c, 0, sizeof *c);
}

static void df_destroy(CyObj *o)
{
    CyDataFrame *df = (CyDataFrame *)o;
    cy_df_impl *d = df->impl_;
    if (d) {
        for (int j = 0; j < d->ncol; j++) free_column(&d->cols[j], d->nrow);
        free(d->cols);
        if (d->rownames)
            for (int i = 0; i < d->nrow; i++) free(d->rownames[i]);
        free(d->rownames);
        free(d);
    }
    free(df);
}

CY_DEFINE_TOP_SLOT(df_top)
static CyDataFrame df_sink;
#define CY_DF_SINK (&df_sink)

static CyDataFrame *df_bind(CyDataFrame *self) { return (CyDataFrame *)cy_obj_bind(&self->obj); }

/* Traps for calls on a data frame that is not the current one. */
#define M(r, n, p, t) CY_TRAP_FN(CY_DATAFRAME_TYPE, r, n, p, t)
CY_DATAFRAME_METHODS(M)
#undef M

/* Live methods (defined below). */
static CyDataFrame *impl_keep(void);
static CyDataFrame *impl_col_d_(CyColNumArgs a);
static CyDataFrame *impl_col_i_(CyColIntArgs a);
static CyDataFrame *impl_col_s_(CyColStrArgs a);
static CyDataFrame *impl_col_date_(CyColStrArgs a);
static CyDataFrame *impl_col_datetime_(CyColStrArgs a);
static CyDataFrame *impl_col_f_(CyColFactorArgs a);
static CyDataFrame *impl_rownames_(CyRownamesArgs a);

typedef struct { CY_DATAFRAME_METHODS(CY_METHOD_MEMBER) } CyDataFrameMethods;
static const CyDataFrameMethods df_live = { CY_DATAFRAME_METHODS(CY_LIVE_ENTRY) };
static const CyDataFrameMethods df_traps = { CY_DATAFRAME_METHODS(CY_TRAP_ENTRY) };

_Static_assert(offsetof(CyDataFrame, rownames_) - offsetof(CyDataFrame, keep) ==
                   offsetof(CyDataFrameMethods, rownames_),
               "DataFrame method block layout");

cy_type CY_DATAFRAME_TYPE = {
    "DataFrame", DF_MAGIC, df_top, df_destroy,
    offsetof(CyDataFrame, keep), sizeof(CyDataFrameMethods),
    &df_live, &df_traps, &df_sink.obj,
};
static CyDataFrame df_sink = {
    .obj = { .magic_ = DF_MAGIC, .refs_ = 1 << 29, .failed_ = 1, .type_ = &CY_DATAFRAME_TYPE },
    .bind = df_bind,
    CY_DATAFRAME_METHODS(CY_SINK_ENTRY)
};

CyDataFrame *cy_df_new(void) { return cy_df_alloc(); }

CyDataFrame *cy_df_alloc(void)
{
    CyDataFrame *df = calloc(1, sizeof *df);
    cy_df_impl *d = calloc(1, sizeof *d);
    if (!df || !d) {
        free(df);
        free(d);
        cy_error("DataFrame: out of memory");
        return &df_sink;
    }
    cy_obj_init(&df->obj, &CY_DATAFRAME_TYPE);
    df->bind = df_bind;
    df->impl_ = d;
    cy_obj_push(&df->obj);
    return df;
}

void cy_df_free(CyDataFrame *df)
{
    if (df) cy_obj_release(&df->obj);
}

/* ------------------------------------------------------------------------ */
/* Accessors                                                                 */
/* ------------------------------------------------------------------------ */

static const cy_column *col_at(const CyDataFrame *df, int j)
{
    if (!df || !df->impl_ || df->obj.magic_ != DF_MAGIC) return NULL;
    if (j < 0 || j >= df->impl_->ncol) return NULL;
    return &df->impl_->cols[j];
}

int cy_df_nrow(const CyDataFrame *df) { return df && df->impl_ ? df->impl_->nrow : 0; }
int cy_df_ncol(const CyDataFrame *df) { return df && df->impl_ ? df->impl_->ncol : 0; }

int cy_df_find(const CyDataFrame *df, const char *name)
{
    if (!name) return -1;
    for (int j = 0; j < cy_df_ncol(df); j++)
        if (strcmp(df->impl_->cols[j].name, name) == 0) return j;
    return -1;
}

const char *cy_df_name(const CyDataFrame *df, int j)
{
    const cy_column *c = col_at(df, j);
    return c ? c->name : NULL;
}

CyColType cy_df_type(const CyDataFrame *df, int j)
{
    const cy_column *c = col_at(df, j);
    return c ? c->type : (CyColType)0;
}

const double *cy_df_num(const CyDataFrame *df, int j)
{
    const cy_column *c = col_at(df, j);
    return c && (c->type == CY_COL_NUM || c->type == CY_COL_DATE || c->type == CY_COL_DATETIME) ? c->num : NULL;
}

const char *const *cy_df_str(const CyDataFrame *df, int j)
{
    const cy_column *c = col_at(df, j);
    return c && c->type == CY_COL_STR ? (const char *const *)c->str : NULL;
}

const int *cy_df_codes(const CyDataFrame *df, int j)
{
    const cy_column *c = col_at(df, j);
    return c && c->type == CY_COL_FACTOR ? c->codes : NULL;
}

int cy_df_nlevels(const CyDataFrame *df, int j)
{
    const cy_column *c = col_at(df, j);
    return c && c->type == CY_COL_FACTOR ? c->nlevels : -1;
}

const char *cy_df_level(const CyDataFrame *df, int j, int k)
{
    const cy_column *c = col_at(df, j);
    if (!c || c->type != CY_COL_FACTOR || k < 0 || k >= c->nlevels) return NULL;
    return c->levels[k];
}

const char *cy_df_rowname(const CyDataFrame *df, int i)
{
    if (!df || !df->impl_ || !df->impl_->rownames || i < 0 || i >= df->impl_->nrow) return NULL;
    return df->impl_->rownames[i];
}

/* ------------------------------------------------------------------------ */
/* Collation                                                                 */
/* ------------------------------------------------------------------------ */

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c; }

int cy_collate(const char *a, const char *b)
{
    const unsigned char *p = (const unsigned char *)a, *q = (const unsigned char *)b;
    /* primary: case-insensitive */
    for (size_t i = 0;; i++) {
        int x = lower(p[i]), y = lower(q[i]);
        if (x != y) return x < y ? -1 : 1;
        if (!x) break;
    }
    /* tie: lowercase sorts before uppercase at the first difference */
    for (size_t i = 0; p[i]; i++) {
        if (p[i] != q[i]) {
            int pl = p[i] >= 'a' && p[i] <= 'z', ql = q[i] >= 'a' && q[i] <= 'z';
            if (pl != ql) return pl ? -1 : 1;
            return p[i] < q[i] ? -1 : 1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------------ */
/* Adding columns                                                            */
/* ------------------------------------------------------------------------ */

static char *dupstr(const char *s)
{
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *r = malloc(n);
    if (r) memcpy(r, s, n);
    return r;
}

/* Validates and returns the slot for column `name`: an existing column of
 * that name (cleared for replacement) or a new one. NULL on error. */
static cy_column *prepare(CyDataFrame *df, const char *fn, const char *name, int n,
                          const void *values)
{
    if (!df || df->obj.magic_ != DF_MAGIC || !df->impl_) {
        cy_error("DataFrame: %s(): invalid data frame", fn);
        return NULL;
    }
    if (cy_obj_failed(&df->obj)) return NULL;
    cy_df_impl *d = df->impl_;
    if (!name || !*name) {
        cy_obj_fail(&df->obj, "%s(): column name is missing", fn);
        return NULL;
    }
    if (n < 0) {
        cy_obj_fail(&df->obj, "%s(\"%s\"): negative length %d", fn, name, n);
        return NULL;
    }
    if (n > 0 && !values) {
        cy_obj_fail(&df->obj, "%s(\"%s\"): values are NULL", fn, name);
        return NULL;
    }
    int j = cy_df_find(df, name);
    int sole = d->ncol == 0 || (d->ncol == 1 && j == 0);
    if (!sole && n != d->nrow) {
        cy_obj_fail(&df->obj, "%s(\"%s\"): length %d does not match the %d rows of the data frame",
                    fn, name, n, d->nrow);
        return NULL;
    }
    if (j >= 0) {
        free_column(&d->cols[j], d->nrow);
        d->cols[j].name = dupstr(name);
        return &d->cols[j];
    }
    if (d->ncol == d->cap) {
        int ncap = d->cap ? d->cap * 2 : 8;
        cy_column *nc = realloc(d->cols, (size_t)ncap * sizeof *nc);
        if (!nc) {
            cy_obj_fail(&df->obj, "%s(\"%s\"): out of memory", fn, name);
            return NULL;
        }
        d->cols = nc;
        d->cap = ncap;
    }
    cy_column *c = &d->cols[d->ncol++];
    memset(c, 0, sizeof *c);
    c->name = dupstr(name);
    return c;
}

/* After a successful fill: the first column fixes nrow. */
static void commit(CyDataFrame *df, int n) { df->impl_->nrow = n; }

/* Element count for an allocation: at least 1, and visibly non-negative to
 * the optimiser (callers have already rejected n < 0). */
static size_t alloc_count(int n)
{
    return n > 0 ? (size_t)n : 1;
}

/* Undoes a half-built column after an allocation failure. */
static int oom(CyDataFrame *df, cy_column *c, int n, const char *fn)
{
    free_column(c, n);
    c->name = dupstr("(invalid)");
    c->type = CY_COL_NUM;
    c->num = calloc((size_t)(df->impl_->nrow > 0 ? df->impl_->nrow : 1), sizeof(double));
    cy_obj_fail(&df->obj, "%s(): out of memory", fn);
    return -1;
}

int cy_df_add_num(CyDataFrame *df, const char *name, const double *v, int n)
{
    cy_column *c = prepare(df, "col_d", name, n, v);
    if (!c) return -1;
    c->type = CY_COL_NUM;
    c->num = malloc(alloc_count(n) * sizeof(double));
    if (!c->num) return oom(df, c, n, "col_d");
    for (int i = 0; i < n; i++) c->num[i] = v[i];
    commit(df, n);
    return 0;
}

int cy_df_add_time(CyDataFrame *df, const char *name, const double *v, int n, CyColType type)
{
    const char *fn = type == CY_COL_DATE ? "col_date" : "col_datetime";
    cy_column *c = prepare(df, fn, name, n, v);
    if (!c) return -1;
    c->type = type;
    c->num = malloc(alloc_count(n) * sizeof(double));
    if (!c->num) return oom(df, c, n, fn);
    for (int i = 0; i < n; i++) c->num[i] = v[i];
    commit(df, n);
    return 0;
}

int cy_df_add_str(CyDataFrame *df, const char *name, const char *const *v, int n)
{
    cy_column *c = prepare(df, "col_s", name, n, v);
    if (!c) return -1;
    c->type = CY_COL_STR;
    c->str = calloc(alloc_count(n), sizeof(char *));
    if (!c->str) return oom(df, c, n, "col_s");
    for (int i = 0; i < n; i++) {
        if (v[i] && !(c->str[i] = dupstr(v[i]))) return oom(df, c, n, "col_s");
    }
    commit(df, n);
    return 0;
}

static int cmp_collate(const void *a, const void *b)
{
    return cy_collate(*(const char *const *)a, *(const char *const *)b);
}

static int set_levels(cy_column *c, const char *const *levels, int nlevels)
{
    c->levels = calloc(alloc_count(nlevels), sizeof(char *));
    if (!c->levels) return -1;
    c->nlevels = nlevels;
    for (int k = 0; k < nlevels; k++)
        if (!(c->levels[k] = dupstr(levels[k]))) return -1;
    return 0;
}

static int level_index(const cy_column *c, const char *s)
{
    for (int k = 0; k < c->nlevels; k++)
        if (strcmp(c->levels[k], s) == 0) return k;
    return -1;
}

int cy_df_add_factor(CyDataFrame *df, const char *name, const char *const *v, int n,
                     const char *const *levels, int nlevels)
{
    cy_column *c = prepare(df, "col_f", name, n, v);
    if (!c) return -1;
    c->type = CY_COL_FACTOR;
    if (levels && nlevels > 0) {
        for (int k = 0; k < nlevels; k++) {
            if (!levels[k]) {
                cy_obj_fail(&df->obj, "col_f(\"%s\"): level %d is NA", name, k + 1);
                return -1;
            }
            for (int m = 0; m < k; m++)
                if (strcmp(levels[m], levels[k]) == 0) {
                    cy_obj_fail(&df->obj, "col_f(\"%s\"): duplicated level \"%s\"", name, levels[k]);
                    return -1;
                }
        }
        if (set_levels(c, levels, nlevels)) return oom(df, c, n, "col_f");
    } else {
        /* sorted unique non-NA values */
        const char **u = malloc(alloc_count(n) * sizeof(char *));
        if (!u) return oom(df, c, n, "col_f");
        int nu = 0;
        for (int i = 0; i < n; i++)
            if (v[i]) u[nu++] = v[i];
        qsort(u, (size_t)nu, sizeof *u, cmp_collate);
        int w = 0;
        for (int i = 0; i < nu; i++)
            if (w == 0 || strcmp(u[w - 1], u[i]) != 0) u[w++] = u[i];
        int rc = set_levels(c, u, w);
        free(u);
        if (rc) return oom(df, c, n, "col_f");
    }
    c->codes = malloc(alloc_count(n) * sizeof(int));
    if (!c->codes) return oom(df, c, n, "col_f");
    for (int i = 0; i < n; i++) c->codes[i] = v[i] ? level_index(c, v[i]) : -1;
    commit(df, n);
    return 0;
}

int cy_df_add_codes(CyDataFrame *df, const char *name, const int *codes, int n,
                    const char *const *levels, int nlevels)
{
    cy_column *c = prepare(df, "col_f", name, n, codes);
    if (!c) return -1;
    c->type = CY_COL_FACTOR;
    if (nlevels < 0 || (nlevels > 0 && !levels)) {
        cy_obj_fail(&df->obj, "col_f(\"%s\"): invalid levels", name);
        return -1;
    }
    if (set_levels(c, levels, nlevels)) return oom(df, c, n, "col_f");
    c->codes = malloc(alloc_count(n) * sizeof(int));
    if (!c->codes) return oom(df, c, n, "col_f");
    for (int i = 0; i < n; i++) c->codes[i] = codes[i] >= 0 && codes[i] < nlevels ? codes[i] : -1;
    commit(df, n);
    return 0;
}

int cy_df_set_rownames(CyDataFrame *df, const char *const *names, int n)
{
    if (!df || !df->impl_ || cy_obj_failed(&df->obj)) return -1;
    cy_df_impl *d = df->impl_;
    if (n != d->nrow || !names) {
        cy_obj_fail(&df->obj, "rownames: length %d does not match the %d rows", n, d->nrow);
        return -1;
    }
    if (d->rownames)
        for (int i = 0; i < d->nrow; i++) free(d->rownames[i]);
    free(d->rownames);
    d->rownames = calloc(alloc_count(n), sizeof(char *));
    if (!d->rownames) {
        cy_obj_fail(&df->obj, "rownames: out of memory");
        return -1;
    }
    for (int i = 0; i < n; i++) d->rownames[i] = dupstr(names[i]);
    return 0;
}

/* ------------------------------------------------------------------------ */
/* Fluent builder methods                                                    */
/* ------------------------------------------------------------------------ */

static CyDataFrame *self_df(void) { return (CyDataFrame *)cy_obj_self(&CY_DATAFRAME_TYPE); }

static CyDataFrame *impl_keep(void)
{
    return (CyDataFrame *)cy_obj_keep_current(&CY_DATAFRAME_TYPE);
}

static CyDataFrame *impl_col_d_(CyColNumArgs a)
{
    CyDataFrame *df = self_df();
    if (df != &df_sink) cy_df_add_num(df, a.name, a.values, a.n);
    return df;
}

static CyDataFrame *impl_col_i_(CyColIntArgs a)
{
    CyDataFrame *df = self_df();
    if (df == &df_sink || cy_obj_failed(&df->obj)) return df;
    if (a.n > 0 && !a.values) {
        cy_df_add_num(df, a.name, NULL, a.n); /* reports the error */
        return df;
    }
    double *tmp = malloc((size_t)(a.n > 0 ? a.n : 1) * sizeof(double));
    if (!tmp) {
        cy_obj_fail(&df->obj, "col_i(): out of memory");
        return df;
    }
    for (int i = 0; i < a.n; i++) tmp[i] = a.values[i] == CY_NA_INT ? NAN : (double)a.values[i];
    cy_df_add_num(df, a.name, tmp, a.n);
    free(tmp);
    return df;
}

static CyDataFrame *impl_col_s_(CyColStrArgs a)
{
    CyDataFrame *df = self_df();
    if (df != &df_sink) cy_df_add_str(df, a.name, a.values, a.n);
    return df;
}

/* col_date() / col_datetime(): ISO 8601 strings (NULL = NA). */
static CyDataFrame *add_time_strings(CyColStrArgs a, CyColType type)
{
    CyDataFrame *df = self_df();
    if (df == &df_sink) return df;
    const char *fn = type == CY_COL_DATE ? "col_date" : "col_datetime";
    if (a.n < 0 || (a.n > 0 && !a.values)) {
        cy_df_add_time(df, a.name, NULL, a.n, type); /* reports the error */
        return df;
    }
    double *v = malloc(alloc_count(a.n) * sizeof *v);
    if (!v) {
        cy_obj_fail(&df->obj, "%s(): out of memory", fn);
        return df;
    }
    for (int i = 0; i < a.n; i++) {
        v[i] = NAN;
        if (!a.values[i]) continue;
        int ok = type == CY_COL_DATE ? cy_parse_date(a.values[i], &v[i]) : cy_parse_datetime(a.values[i], &v[i]);
        if (!ok && type == CY_COL_DATETIME && cy_parse_date(a.values[i], &v[i])) v[i] *= 86400, ok = 1;
        if (!ok) {
            cy_obj_fail(&df->obj, "%s(\"%s\"): cannot parse \"%s\" (expected %s)", fn, a.name ? a.name : "",
                        a.values[i], type == CY_COL_DATE ? "YYYY-MM-DD" : "YYYY-MM-DD HH:MM:SS");
            free(v);
            return df;
        }
    }
    cy_df_add_time(df, a.name, v, a.n, type);
    free(v);
    return df;
}

static CyDataFrame *impl_col_date_(CyColStrArgs a) { return add_time_strings(a, CY_COL_DATE); }
static CyDataFrame *impl_col_datetime_(CyColStrArgs a) { return add_time_strings(a, CY_COL_DATETIME); }

static CyDataFrame *impl_col_f_(CyColFactorArgs a)
{
    CyDataFrame *df = self_df();
    if (df != &df_sink) cy_df_add_factor(df, a.name, a.values, a.n, a.levels, a.nlevels);
    return df;
}

static CyDataFrame *impl_rownames_(CyRownamesArgs a)
{
    CyDataFrame *df = self_df();
    if (df != &df_sink) cy_df_set_rownames(df, a.names, a.n);
    return df;
}
