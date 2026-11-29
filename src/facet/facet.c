/* SPDX-License-Identifier: MIT */
#include "facet/facet.h"
#include "grammar/expr.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* Formula parsing                                                           */
/* ------------------------------------------------------------------------ */

/* Splits "a + b" into trimmed variables (expressions allowed: a '+'
 * inside parentheses or quotes does not split); "." means none. */
static int parse_side(const char *s, size_t len, char (*out)[64], int *n, char *err, size_t errsz)
{
    *n = 0;
    size_t i = 0;
    while (i <= len) {
        size_t j = i;
        int depth = 0;
        char q = 0;
        for (; j < len; j++) {
            char ch = s[j];
            if (q) {
                if (ch == '\\' && j + 1 < len) j++;
                else if (ch == q) q = 0;
            } else if (ch == '"' || ch == '\'' || ch == '`') {
                q = ch;
            } else if (ch == '(') {
                depth++;
            } else if (ch == ')') {
                depth--;
            } else if (ch == '+' && depth == 0) {
                break;
            }
        }
        size_t a = i, b = j;
        while (a < b && (s[a] == ' ' || s[a] == '\t')) a++;
        while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) b--;
        if (b > a && !(b - a == 1 && s[a] == '.')) {
            if (*n >= CC_FACET_MAX_VARS || b - a >= 64) {
                snprintf(err, errsz, "facet: at most %d variables of up to 63 characters per side",
                         CC_FACET_MAX_VARS);
                return -1;
            }
            memcpy(out[*n], s + a, b - a);
            out[*n][b - a] = '\0';
            (*n)++;
        }
        i = j + 1;
    }
    return 0;
}

int cc_facet_parse(cc_facet_spec *f, cc_facet_type type, const char *formula, char *err,
                   size_t errsz)
{
    int fx = f->free_x, fy = f->free_y;
    memset(f, 0, sizeof *f);
    f->free_x = fx, f->free_y = fy;
    f->type = type;
    if (!formula) {
        snprintf(err, errsz, "facet: missing formula");
        return -1;
    }
    const char *tilde = strchr(formula, '~');
    if (!tilde) {
        /* facet_wrap("class") is accepted like facet_wrap(vars(class)) */
        if (type == CC_FACET_WRAP)
            return parse_side(formula, strlen(formula), f->rowv, &f->nrowv, err, errsz);
        snprintf(err, errsz, "facet_grid(): formula needs '~' (rows ~ cols)");
        return -1;
    }
    if (parse_side(formula, (size_t)(tilde - formula), f->rowv, &f->nrowv, err, errsz)) return -1;
    if (parse_side(tilde + 1, strlen(tilde + 1), f->colv, &f->ncolv, err, errsz)) return -1;
    if (type == CC_FACET_WRAP) { /* wrap: all variables are on the right */
        if (f->nrowv > 0) {
            snprintf(err, errsz, "facet_wrap(): use a one-sided formula (\"~ var\")");
            return -1;
        }
        memcpy(f->rowv, f->colv, sizeof f->rowv);
        f->nrowv = f->ncolv;
        f->ncolv = 0;
    }
    if (f->nrowv + f->ncolv == 0) {
        snprintf(err, errsz, "facet: the formula names no variable");
        return -1;
    }
    return 0;
}

int cc_facet_parse_scales(cc_facet_spec *f, const char *scales, char *err, size_t errsz)
{
    if (!scales || strcmp(scales, "fixed") == 0) f->free_x = f->free_y = 0;
    else if (strcmp(scales, "free") == 0) f->free_x = f->free_y = 1;
    else if (strcmp(scales, "free_x") == 0) f->free_x = 1, f->free_y = 0;
    else if (strcmp(scales, "free_y") == 0) f->free_x = 0, f->free_y = 1;
    else {
        snprintf(err, errsz, "facet: unknown scales \"%s\" (fixed, free, free_x, free_y)", scales);
        return -1;
    }
    return 0;
}

/* ------------------------------------------------------------------------ */
/* Layout                                                                    */
/* ------------------------------------------------------------------------ */

void cc_wrap_dims(int n, int nrow, int ncol, int *onr, int *onc)
{
    if (nrow <= 0 && ncol <= 0) {
        /* rc <- grDevices::n2mfrow(n); nrow <- rc[2]; ncol <- rc[1] */
        int a, b;
        if (n <= 3) a = n, b = 1;
        else if (n <= 6) a = (n + 1) / 2, b = 2;
        else if (n <= 12) a = (n + 2) / 3, b = 3;
        else {
            a = (int)ceil(sqrt((double)n));
            b = (int)ceil((double)n / a);
        }
        nrow = b;
        ncol = a;
    } else if (ncol <= 0) {
        ncol = (n + nrow - 1) / nrow;
    } else if (nrow <= 0) {
        nrow = (n + ncol - 1) / ncol;
    }
    if (nrow < 1) nrow = 1;
    if (ncol < 1) ncol = 1;
    *onr = nrow;
    *onc = ncol;
}

void cc_facet_layout_free(cc_facet_layout *l)
{
    for (int k = 0; k < 2 * CC_FACET_MAX_VARS; k++) cc_scale_free(&l->var[k]);
}

/* Evaluates a facet variable as a discrete vector. */
static int eval_disc(const CcDataFrame *df, const char *var, cc_vec *v, char *err, size_t errsz)
{
    if (cc_eval_aes(df, var, v, err, errsz)) return -1;
    if (v->kind == CC_VEC_NUM) {
        cc_vec_free(v);
        char e[100];
        snprintf(e, sizeof e, "factor(%s)", var);
        return cc_eval_aes(df, e, v, err, errsz);
    }
    return 0;
}

static int name_missing(void *ctx, const char *name)
{
    return cc_df_find(ctx, name) < 0 && strcmp(name, "pi") != 0 && strcmp(name, "T") != 0 &&
           strcmp(name, "F") != 0;
}

/* The data has what the facet variable needs: the column, or every
 * variable of the expression (an unparsable one counts as present, so that
 * evaluation reports it). */
static int has_var(const CcDataFrame *df, const char *var)
{
    if (cc_df_find(df, var) >= 0) return 1;
    cc_expr *e;
    char err[8];
    if (cc_expr_parse(var, &e, err, sizeof err)) return 1;
    int missing = cc_expr_each_name(e, name_missing, (void *)df);
    cc_expr_free(e);
    return !missing;
}

static int has_all(const cc_facet_spec *f, const CcDataFrame *df)
{
    if (!df) return 0;
    for (int k = 0; k < f->nrowv; k++)
        if (!has_var(df, f->rowv[k])) return 0;
    for (int k = 0; k < f->ncolv; k++)
        if (!has_var(df, f->colv[k])) return 0;
    return 1;
}

static const char *var_name(const cc_facet_spec *f, int k)
{
    return k < f->nrowv ? f->rowv[k] : f->colv[k - f->nrowv];
}

/* Collects the distinct combos (level indices) of variables [v0, v1). */
static int collect(const cc_facet_spec *f, cc_facet_layout *l, const CcDataFrame *const *dfs,
                   int ndf, int v0, int v1, int (*out)[2 * CC_FACET_MAX_VARS], char *err,
                   size_t errsz)
{
    int n = 0;
    for (int d = 0; d < ndf; d++) {
        if (!has_all(f, dfs[d])) continue;
        cc_vec v[2 * CC_FACET_MAX_VARS];
        memset(v, 0, sizeof v);
        int rc = 0;
        for (int k = v0; k < v1 && !rc; k++) rc = eval_disc(dfs[d], var_name(f, k), &v[k], err, errsz);
        int rows = cc_df_nrow(dfs[d]);
        for (int i = 0; i < rows && !rc; i++) {
            int key[2 * CC_FACET_MAX_VARS], na = 0;
            for (int k = v0; k < v1; k++) {
                key[k] = cc_scale_level_index(&l->var[k], cc_vec_label(&v[k], i));
                na |= key[k] < 0;
            }
            if (na) continue;
            int found = 0;
            for (int q = 0; q < n && !found; q++) {
                int same = 1;
                for (int k = v0; k < v1; k++) same &= out[q][k] == key[k];
                found = same;
            }
            if (found) continue;
            if (n >= CC_FACET_MAX_PANELS) {
                snprintf(err, errsz, "facet: more than %d panels", CC_FACET_MAX_PANELS);
                rc = -1;
                break;
            }
            for (int k = v0; k < v1; k++) out[n][k] = key[k];
            n++;
        }
        for (int k = v0; k < v1; k++) cc_vec_free(&v[k]);
        if (rc) return -1;
    }
    /* order lexicographically by level order */
    for (int a = 1; a < n; a++)
        for (int b = a; b > 0; b--) {
            int cmp = 0;
            for (int k = v0; k < v1 && !cmp; k++) cmp = out[b - 1][k] - out[b][k];
            if (cmp <= 0) break;
            int tmp[2 * CC_FACET_MAX_VARS];
            memcpy(tmp, out[b], sizeof tmp);
            memcpy(out[b], out[b - 1], sizeof tmp);
            memcpy(out[b - 1], tmp, sizeof tmp);
        }
    return n;
}

int cc_facet_layout_build(const cc_facet_spec *f, const CcDataFrame *const *dfs, int ndf,
                          cc_facet_layout *l, char *err, size_t errsz)
{
    memset(l, 0, sizeof *l);
    if (f->type == CC_FACET_NULL) {
        l->npanels = l->nrow = l->ncol = 1;
        return 0;
    }
    l->nvar = f->nrowv + f->ncolv;
    for (int k = 0; k < l->nvar; k++) {
        cc_scale_init(&l->var[k], CC_A_GROUP);
        l->var[k].kind = CC_SCALE_DISC;
    }
    /* train the level set of each variable on every frame that has it */
    int any = 0;
    for (int d = 0; d < ndf; d++) {
        if (!has_all(f, dfs[d])) continue;
        any = 1;
        for (int k = 0; k < l->nvar; k++) {
            cc_vec v;
            if (eval_disc(dfs[d], var_name(f, k), &v, err, errsz)) return -1;
            int rc = cc_scale_train_disc(&l->var[k], &v);
            cc_vec_free(&v);
            if (rc) {
                snprintf(err, errsz, "facet: out of memory");
                return -1;
            }
        }
    }
    if (!any) {
        snprintf(err, errsz, "facet: no layer has the variable \"%s\"", var_name(f, 0));
        return -1;
    }
    int rows[CC_FACET_MAX_PANELS][2 * CC_FACET_MAX_VARS];
    int cols[CC_FACET_MAX_PANELS][2 * CC_FACET_MAX_VARS];
    if (f->type == CC_FACET_WRAP) {
        int n = collect(f, l, dfs, ndf, 0, f->nrowv, rows, err, errsz);
        if (n < 0) return -1;
        l->npanels = n;
        cc_wrap_dims(n, f->nrow, f->ncol, &l->nrow, &l->ncol);
        if (l->nrow * l->ncol < n) {
            snprintf(err, errsz, "facet_wrap(): %d x %d panels cannot hold %d facets", l->nrow, l->ncol, n);
            return -1;
        }
        l->nlabels = f->nrowv;
        for (int p = 0; p < n; p++) {
            l->row[p] = p / l->ncol;
            l->col[p] = p % l->ncol;
            for (int k = 0; k < f->nrowv; k++) {
                memcpy(l->combo[p], rows[p], sizeof l->combo[p]);
                snprintf(l->label[p][k], CC_LABEL_MAX, "%s", l->var[k].levels[rows[p][k]]);
            }
        }
        return 0;
    }
    /* grid: all row combos x all column combos */
    int nr = f->nrowv ? collect(f, l, dfs, ndf, 0, f->nrowv, rows, err, errsz) : 1;
    if (nr < 0) return -1;
    int nc = f->ncolv ? collect(f, l, dfs, ndf, f->nrowv, l->nvar, cols, err, errsz) : 1;
    if (nc < 0) return -1;
    if (nr * nc > CC_FACET_MAX_PANELS) {
        snprintf(err, errsz, "facet_grid(): %d x %d panels is too many", nr, nc);
        return -1;
    }
    l->nrow = nr;
    l->ncol = nc;
    l->npanels = nr * nc;
    l->nrow_labels = f->nrowv;
    l->ncol_labels = f->ncolv;
    for (int r = 0; r < nr; r++)
        for (int k = 0; k < f->nrowv; k++)
            snprintf(l->row_label[r][k], CC_LABEL_MAX, "%s", l->var[k].levels[rows[r][k]]);
    for (int c = 0; c < nc; c++)
        for (int k = 0; k < f->ncolv; k++)
            snprintf(l->col_label[c][k], CC_LABEL_MAX, "%s", l->var[f->nrowv + k].levels[cols[c][f->nrowv + k]]);
    for (int r = 0; r < nr; r++)
        for (int c = 0; c < nc; c++) {
            int p = r * nc + c;
            l->row[p] = r;
            l->col[p] = c;
            for (int k = 0; k < f->nrowv; k++) l->combo[p][k] = rows[r][k];
            for (int k = f->nrowv; k < l->nvar; k++) l->combo[p][k] = cols[c][k];
        }
    return 0;
}

int cc_facet_assign(const cc_facet_spec *f, const cc_facet_layout *l, const CcDataFrame *df,
                    int *panel, char *err, size_t errsz)
{
    int n = df ? cc_df_nrow(df) : 0;
    if (f->type == CC_FACET_NULL) {
        for (int i = 0; i < n; i++) panel[i] = 0;
        return 1;
    }
    if (!has_all(f, df)) return 0;
    cc_vec v[2 * CC_FACET_MAX_VARS];
    memset(v, 0, sizeof v);
    for (int k = 0; k < l->nvar; k++)
        if (eval_disc(df, var_name(f, k), &v[k], err, errsz)) {
            for (int j = 0; j < k; j++) cc_vec_free(&v[j]);
            return -1;
        }
    for (int i = 0; i < n; i++) {
        int key[2 * CC_FACET_MAX_VARS], na = 0;
        for (int k = 0; k < l->nvar; k++) {
            key[k] = cc_scale_level_index(&l->var[k], cc_vec_label(&v[k], i));
            na |= key[k] < 0;
        }
        panel[i] = -1;
        if (na) continue;
        for (int p = 0; p < l->npanels && panel[i] < 0; p++) {
            int same = 1;
            for (int k = 0; k < l->nvar; k++) same &= l->combo[p][k] == key[k];
            if (same) panel[i] = p;
        }
    }
    for (int k = 0; k < l->nvar; k++) cc_vec_free(&v[k]);
    return 1;
}
