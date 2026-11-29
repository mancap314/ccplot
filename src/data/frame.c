/* SPDX-License-Identifier: MIT */
#include "data/frame.h"
#include "data/datetime.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define DF_MAGIC 0xDA7AF4A3u

int cc_is_na(double v) { return v != v; }

/* ------------------------------------------------------------------------ */
/* Type, allocation, destruction                                             */
/* ------------------------------------------------------------------------ */

static void free_column(cc_column *c, int nrow)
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

static void df_destroy(CcObj *o)
{
    CcDataFrame *df = (CcDataFrame *)o;
    cc_df_impl *d = df->impl_;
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

CC_DEFINE_TOP_SLOT(df_top)
static CcDataFrame df_sink;
#define CC_DF_SINK (&df_sink)

static CcDataFrame *df_bind(CcDataFrame *self) { return (CcDataFrame *)cc_obj_bind(&self->obj); }

/* Traps for calls on a data frame that is not the current one. */
#define M(r, n, p, t) CC_TRAP_FN(CC_DATAFRAME_TYPE, r, n, p, t)
CC_DATAFRAME_METHODS(M)
#undef M

/* Live methods (defined below). */
static CcDataFrame *impl_keep(void);
static CcDataFrame *impl_col_d_(CcColNumArgs a);
static CcDataFrame *impl_col_i_(CcColIntArgs a);
static CcDataFrame *impl_col_s_(CcColStrArgs a);
static CcDataFrame *impl_col_date_(CcColStrArgs a);
static CcDataFrame *impl_col_datetime_(CcColStrArgs a);
static CcDataFrame *impl_col_f_(CcColFactorArgs a);
static CcDataFrame *impl_rownames_(CcRownamesArgs a);

typedef struct { CC_DATAFRAME_METHODS(CC_METHOD_MEMBER) } CcDataFrameMethods;
static const CcDataFrameMethods df_live = { CC_DATAFRAME_METHODS(CC_LIVE_ENTRY) };
static const CcDataFrameMethods df_traps = { CC_DATAFRAME_METHODS(CC_TRAP_ENTRY) };

_Static_assert(offsetof(CcDataFrame, rownames_) - offsetof(CcDataFrame, keep) ==
                   offsetof(CcDataFrameMethods, rownames_),
               "DataFrame method block layout");

cc_type CC_DATAFRAME_TYPE = {
    "DataFrame", DF_MAGIC, df_top, df_destroy,
    offsetof(CcDataFrame, keep), sizeof(CcDataFrameMethods),
    &df_live, &df_traps, &df_sink.obj,
};
static CcDataFrame df_sink = {
    .obj = { .magic_ = DF_MAGIC, .refs_ = 1 << 29, .failed_ = 1, .type_ = &CC_DATAFRAME_TYPE },
    .bind = df_bind,
    CC_DATAFRAME_METHODS(CC_SINK_ENTRY)
};

CcDataFrame *cc_df_new(void) { return cc_df_alloc(); }

CcDataFrame *cc_df_alloc(void)
{
    CcDataFrame *df = calloc(1, sizeof *df);
    cc_df_impl *d = calloc(1, sizeof *d);
    if (!df || !d) {
        free(df);
        free(d);
        cc_error("DataFrame: out of memory");
        return &df_sink;
    }
    cc_obj_init(&df->obj, &CC_DATAFRAME_TYPE);
    df->bind = df_bind;
    df->impl_ = d;
    cc_obj_push(&df->obj);
    return df;
}

void cc_df_free(CcDataFrame *df)
{
    if (df) cc_obj_release(&df->obj);
}

/* ------------------------------------------------------------------------ */
/* Accessors                                                                 */
/* ------------------------------------------------------------------------ */

static const cc_column *col_at(const CcDataFrame *df, int j)
{
    if (!df || !df->impl_ || df->obj.magic_ != DF_MAGIC) return NULL;
    if (j < 0 || j >= df->impl_->ncol) return NULL;
    return &df->impl_->cols[j];
}

int cc_df_nrow(const CcDataFrame *df) { return df && df->impl_ ? df->impl_->nrow : 0; }
int cc_df_ncol(const CcDataFrame *df) { return df && df->impl_ ? df->impl_->ncol : 0; }

int cc_df_find(const CcDataFrame *df, const char *name)
{
    if (!name) return -1;
    for (int j = 0; j < cc_df_ncol(df); j++)
        if (strcmp(df->impl_->cols[j].name, name) == 0) return j;
    return -1;
}

const char *cc_df_name(const CcDataFrame *df, int j)
{
    const cc_column *c = col_at(df, j);
    return c ? c->name : NULL;
}

CcColType cc_df_type(const CcDataFrame *df, int j)
{
    const cc_column *c = col_at(df, j);
    return c ? c->type : (CcColType)0;
}

const double *cc_df_num(const CcDataFrame *df, int j)
{
    const cc_column *c = col_at(df, j);
    return c && (c->type == CC_COL_NUM || c->type == CC_COL_DATE || c->type == CC_COL_DATETIME) ? c->num : NULL;
}

const char *const *cc_df_str(const CcDataFrame *df, int j)
{
    const cc_column *c = col_at(df, j);
    return c && c->type == CC_COL_STR ? (const char *const *)c->str : NULL;
}

const int *cc_df_codes(const CcDataFrame *df, int j)
{
    const cc_column *c = col_at(df, j);
    return c && c->type == CC_COL_FACTOR ? c->codes : NULL;
}

int cc_df_nlevels(const CcDataFrame *df, int j)
{
    const cc_column *c = col_at(df, j);
    return c && c->type == CC_COL_FACTOR ? c->nlevels : -1;
}

const char *cc_df_level(const CcDataFrame *df, int j, int k)
{
    const cc_column *c = col_at(df, j);
    if (!c || c->type != CC_COL_FACTOR || k < 0 || k >= c->nlevels) return NULL;
    return c->levels[k];
}

const char *cc_df_rowname(const CcDataFrame *df, int i)
{
    if (!df || !df->impl_ || !df->impl_->rownames || i < 0 || i >= df->impl_->nrow) return NULL;
    return df->impl_->rownames[i];
}

/* ------------------------------------------------------------------------ */
/* Collation                                                                 */
/* ------------------------------------------------------------------------ */

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c; }

int cc_collate(const char *a, const char *b)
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
static cc_column *prepare(CcDataFrame *df, const char *fn, const char *name, int n,
                          const void *values)
{
    if (!df || df->obj.magic_ != DF_MAGIC || !df->impl_) {
        cc_error("DataFrame: %s(): invalid data frame", fn);
        return NULL;
    }
    if (cc_obj_failed(&df->obj)) return NULL;
    cc_df_impl *d = df->impl_;
    if (!name || !*name) {
        cc_obj_fail(&df->obj, "%s(): column name is missing", fn);
        return NULL;
    }
    if (n < 0) {
        cc_obj_fail(&df->obj, "%s(\"%s\"): negative length %d", fn, name, n);
        return NULL;
    }
    if (n > 0 && !values) {
        cc_obj_fail(&df->obj, "%s(\"%s\"): values are NULL", fn, name);
        return NULL;
    }
    int j = cc_df_find(df, name);
    int sole = d->ncol == 0 || (d->ncol == 1 && j == 0);
    if (!sole && n != d->nrow) {
        cc_obj_fail(&df->obj, "%s(\"%s\"): length %d does not match the %d rows of the data frame",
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
        cc_column *nc = realloc(d->cols, (size_t)ncap * sizeof *nc);
        if (!nc) {
            cc_obj_fail(&df->obj, "%s(\"%s\"): out of memory", fn, name);
            return NULL;
        }
        d->cols = nc;
        d->cap = ncap;
    }
    cc_column *c = &d->cols[d->ncol++];
    memset(c, 0, sizeof *c);
    c->name = dupstr(name);
    return c;
}

/* After a successful fill: the first column fixes nrow. */
static void commit(CcDataFrame *df, int n) { df->impl_->nrow = n; }

/* Element count for an allocation: at least 1, and visibly non-negative to
 * the optimiser (callers have already rejected n < 0). */
static size_t alloc_count(int n)
{
    return n > 0 ? (size_t)n : 1;
}

/* Undoes a half-built column after an allocation failure. */
static int oom(CcDataFrame *df, cc_column *c, int n, const char *fn)
{
    free_column(c, n);
    c->name = dupstr("(invalid)");
    c->type = CC_COL_NUM;
    c->num = calloc((size_t)(df->impl_->nrow > 0 ? df->impl_->nrow : 1), sizeof(double));
    cc_obj_fail(&df->obj, "%s(): out of memory", fn);
    return -1;
}

int cc_df_add_num(CcDataFrame *df, const char *name, const double *v, int n)
{
    cc_column *c = prepare(df, "col_d", name, n, v);
    if (!c) return -1;
    c->type = CC_COL_NUM;
    c->num = malloc(alloc_count(n) * sizeof(double));
    if (!c->num) return oom(df, c, n, "col_d");
    for (int i = 0; i < n; i++) c->num[i] = v[i];
    commit(df, n);
    return 0;
}

int cc_df_add_time(CcDataFrame *df, const char *name, const double *v, int n, CcColType type)
{
    const char *fn = type == CC_COL_DATE ? "col_date" : "col_datetime";
    cc_column *c = prepare(df, fn, name, n, v);
    if (!c) return -1;
    c->type = type;
    c->num = malloc(alloc_count(n) * sizeof(double));
    if (!c->num) return oom(df, c, n, fn);
    for (int i = 0; i < n; i++) c->num[i] = v[i];
    commit(df, n);
    return 0;
}

int cc_df_add_str(CcDataFrame *df, const char *name, const char *const *v, int n)
{
    cc_column *c = prepare(df, "col_s", name, n, v);
    if (!c) return -1;
    c->type = CC_COL_STR;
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
    return cc_collate(*(const char *const *)a, *(const char *const *)b);
}

static int set_levels(cc_column *c, const char *const *levels, int nlevels)
{
    c->levels = calloc(alloc_count(nlevels), sizeof(char *));
    if (!c->levels) return -1;
    c->nlevels = nlevels;
    for (int k = 0; k < nlevels; k++)
        if (!(c->levels[k] = dupstr(levels[k]))) return -1;
    return 0;
}

static int level_index(const cc_column *c, const char *s)
{
    for (int k = 0; k < c->nlevels; k++)
        if (strcmp(c->levels[k], s) == 0) return k;
    return -1;
}

int cc_df_add_factor(CcDataFrame *df, const char *name, const char *const *v, int n,
                     const char *const *levels, int nlevels)
{
    cc_column *c = prepare(df, "col_f", name, n, v);
    if (!c) return -1;
    c->type = CC_COL_FACTOR;
    if (levels && nlevels > 0) {
        for (int k = 0; k < nlevels; k++) {
            if (!levels[k]) {
                cc_obj_fail(&df->obj, "col_f(\"%s\"): level %d is NA", name, k + 1);
                return -1;
            }
            for (int m = 0; m < k; m++)
                if (strcmp(levels[m], levels[k]) == 0) {
                    cc_obj_fail(&df->obj, "col_f(\"%s\"): duplicated level \"%s\"", name, levels[k]);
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

int cc_df_add_codes(CcDataFrame *df, const char *name, const int *codes, int n,
                    const char *const *levels, int nlevels)
{
    cc_column *c = prepare(df, "col_f", name, n, codes);
    if (!c) return -1;
    c->type = CC_COL_FACTOR;
    if (nlevels < 0 || (nlevels > 0 && !levels)) {
        cc_obj_fail(&df->obj, "col_f(\"%s\"): invalid levels", name);
        return -1;
    }
    if (set_levels(c, levels, nlevels)) return oom(df, c, n, "col_f");
    c->codes = malloc(alloc_count(n) * sizeof(int));
    if (!c->codes) return oom(df, c, n, "col_f");
    for (int i = 0; i < n; i++) c->codes[i] = codes[i] >= 0 && codes[i] < nlevels ? codes[i] : -1;
    commit(df, n);
    return 0;
}

int cc_df_set_rownames(CcDataFrame *df, const char *const *names, int n)
{
    if (!df || !df->impl_ || cc_obj_failed(&df->obj)) return -1;
    cc_df_impl *d = df->impl_;
    if (n != d->nrow || !names) {
        cc_obj_fail(&df->obj, "rownames: length %d does not match the %d rows", n, d->nrow);
        return -1;
    }
    if (d->rownames)
        for (int i = 0; i < d->nrow; i++) free(d->rownames[i]);
    free(d->rownames);
    d->rownames = calloc(alloc_count(n), sizeof(char *));
    if (!d->rownames) {
        cc_obj_fail(&df->obj, "rownames: out of memory");
        return -1;
    }
    for (int i = 0; i < n; i++) d->rownames[i] = dupstr(names[i]);
    return 0;
}

/* ------------------------------------------------------------------------ */
/* Fluent builder methods                                                    */
/* ------------------------------------------------------------------------ */

static CcDataFrame *self_df(void) { return (CcDataFrame *)cc_obj_self(&CC_DATAFRAME_TYPE); }

static CcDataFrame *impl_keep(void)
{
    return (CcDataFrame *)cc_obj_keep_current(&CC_DATAFRAME_TYPE);
}

static CcDataFrame *impl_col_d_(CcColNumArgs a)
{
    CcDataFrame *df = self_df();
    if (df != &df_sink) cc_df_add_num(df, a.name, a.values, a.n);
    return df;
}

static CcDataFrame *impl_col_i_(CcColIntArgs a)
{
    CcDataFrame *df = self_df();
    if (df == &df_sink || cc_obj_failed(&df->obj)) return df;
    if (a.n > 0 && !a.values) {
        cc_df_add_num(df, a.name, NULL, a.n); /* reports the error */
        return df;
    }
    double *tmp = malloc((size_t)(a.n > 0 ? a.n : 1) * sizeof(double));
    if (!tmp) {
        cc_obj_fail(&df->obj, "col_i(): out of memory");
        return df;
    }
    for (int i = 0; i < a.n; i++) tmp[i] = a.values[i] == CC_NA_INT ? NAN : (double)a.values[i];
    cc_df_add_num(df, a.name, tmp, a.n);
    free(tmp);
    return df;
}

static CcDataFrame *impl_col_s_(CcColStrArgs a)
{
    CcDataFrame *df = self_df();
    if (df != &df_sink) cc_df_add_str(df, a.name, a.values, a.n);
    return df;
}

/* col_date() / col_datetime(): ISO 8601 strings (NULL = NA). */
static CcDataFrame *add_time_strings(CcColStrArgs a, CcColType type)
{
    CcDataFrame *df = self_df();
    if (df == &df_sink) return df;
    const char *fn = type == CC_COL_DATE ? "col_date" : "col_datetime";
    if (a.n < 0 || (a.n > 0 && !a.values)) {
        cc_df_add_time(df, a.name, NULL, a.n, type); /* reports the error */
        return df;
    }
    double *v = malloc(alloc_count(a.n) * sizeof *v);
    if (!v) {
        cc_obj_fail(&df->obj, "%s(): out of memory", fn);
        return df;
    }
    for (int i = 0; i < a.n; i++) {
        v[i] = NAN;
        if (!a.values[i]) continue;
        int ok = type == CC_COL_DATE ? cc_parse_date(a.values[i], &v[i]) : cc_parse_datetime(a.values[i], &v[i]);
        if (!ok && type == CC_COL_DATETIME && cc_parse_date(a.values[i], &v[i])) v[i] *= 86400, ok = 1;
        if (!ok) {
            cc_obj_fail(&df->obj, "%s(\"%s\"): cannot parse \"%s\" (expected %s)", fn, a.name ? a.name : "",
                        a.values[i], type == CC_COL_DATE ? "YYYY-MM-DD" : "YYYY-MM-DD HH:MM:SS");
            free(v);
            return df;
        }
    }
    cc_df_add_time(df, a.name, v, a.n, type);
    free(v);
    return df;
}

static CcDataFrame *impl_col_date_(CcColStrArgs a) { return add_time_strings(a, CC_COL_DATE); }
static CcDataFrame *impl_col_datetime_(CcColStrArgs a) { return add_time_strings(a, CC_COL_DATETIME); }

static CcDataFrame *impl_col_f_(CcColFactorArgs a)
{
    CcDataFrame *df = self_df();
    if (df != &df_sink) cc_df_add_factor(df, a.name, a.values, a.n, a.levels, a.nlevels);
    return df;
}

static CcDataFrame *impl_rownames_(CcRownamesArgs a)
{
    CcDataFrame *df = self_df();
    if (df != &df_sink) cc_df_set_rownames(df, a.names, a.n);
    return df;
}
