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
            if (*n >= CY_FACET_MAX_VARS || b - a >= 64) {
                snprintf(err, errsz, "at most %d variables of up to 63 characters per side",
                         CY_FACET_MAX_VARS);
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

int cy_facet_parse(cy_facet_spec *f, cy_facet_type type, const char *formula, char *err,
                   size_t errsz)
{
    int fx = f->free_x, fy = f->free_y;
    memset(f, 0, sizeof *f);
    f->free_x = fx, f->free_y = fy;
    f->type = type;
    if (!formula) {
        snprintf(err, errsz, "missing formula");
        return -1;
    }
    const char *tilde = strchr(formula, '~');
    if (!tilde) {
        /* facet_wrap("class") is accepted like facet_wrap(vars(class)) */
        if (type == CY_FACET_WRAP)
            return parse_side(formula, strlen(formula), f->rowv, &f->nrowv, err, errsz);
        snprintf(err, errsz, "the formula needs '~' (rows ~ cols)");
        return -1;
    }
    if (parse_side(formula, (size_t)(tilde - formula), f->rowv, &f->nrowv, err, errsz)) return -1;
    if (parse_side(tilde + 1, strlen(tilde + 1), f->colv, &f->ncolv, err, errsz)) return -1;
    if (type == CY_FACET_WRAP) { /* wrap: all variables are on the right */
        if (f->nrowv > 0) {
            snprintf(err, errsz, "use a one-sided formula (\"~ var\")");
            return -1;
        }
        memcpy(f->rowv, f->colv, sizeof f->rowv);
        f->nrowv = f->ncolv;
        f->ncolv = 0;
    }
    if (f->nrowv + f->ncolv == 0) {
        snprintf(err, errsz, "the formula names no variable");
        return -1;
    }
    return 0;
}

int cy_facet_parse_scales(cy_facet_spec *f, const char *scales, char *err, size_t errsz)
{
    if (!scales || strcmp(scales, "fixed") == 0) f->free_x = f->free_y = 0;
    else if (strcmp(scales, "free") == 0) f->free_x = f->free_y = 1;
    else if (strcmp(scales, "free_x") == 0) f->free_x = 1, f->free_y = 0;
    else if (strcmp(scales, "free_y") == 0) f->free_x = 0, f->free_y = 1;
    else {
        snprintf(err, errsz, "unknown scales \"%s\" (fixed, free, free_x, free_y)", scales);
        return -1;
    }
    return 0;
}

/* ------------------------------------------------------------------------ */
/* Layout                                                                    */
/* ------------------------------------------------------------------------ */

void cy_wrap_dims(int n, int nrow, int ncol, int *onr, int *onc)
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

void cy_facet_layout_free(cy_facet_layout *l)
{
    for (int k = 0; k < 2 * CY_FACET_MAX_VARS; k++) cy_scale_free(&l->var[k]);
}

/* Evaluates a facet variable as a discrete vector. */
static int eval_disc(const CyDataFrame *df, const char *var, cy_vec *v, char *err, size_t errsz)
{
    if (cy_eval_aes(df, var, v, err, errsz)) return -1;
    if (v->kind == CY_VEC_NUM) {
        cy_vec_free(v);
        char e[100];
        snprintf(e, sizeof e, "factor(%s)", var);
        return cy_eval_aes(df, e, v, err, errsz);
    }
    return 0;
}

static int name_missing(void *ctx, const char *name)
{
    return cy_df_find(ctx, name) < 0 && strcmp(name, "pi") != 0 && strcmp(name, "T") != 0 &&
           strcmp(name, "F") != 0;
}

/* The data has what the facet variable needs: the column, or every
 * variable of the expression (an unparsable one counts as present, so that
 * evaluation reports it). */
static int has_var(const CyDataFrame *df, const char *var)
{
    if (cy_df_find(df, var) >= 0) return 1;
    cy_expr *e;
    char err[8];
    if (cy_expr_parse(var, &e, err, sizeof err)) return 1;
    int missing = cy_expr_each_name(e, name_missing, (void *)df);
    cy_expr_free(e);
    return !missing;
}

static int has_all(const cy_facet_spec *f, const CyDataFrame *df)
{
    if (!df) return 0;
    for (int k = 0; k < f->nrowv; k++)
        if (!has_var(df, f->rowv[k])) return 0;
    for (int k = 0; k < f->ncolv; k++)
        if (!has_var(df, f->colv[k])) return 0;
    return 1;
}

static const char *facet_call(const cy_facet_spec *f)
{
    return f->type == CY_FACET_GRID ? "facet_grid" : "facet_wrap";
}

static const char *var_name(const cy_facet_spec *f, int k)
{
    return k < f->nrowv ? f->rowv[k] : f->colv[k - f->nrowv];
}

/* Collects the distinct combos (level indices) of variables [v0, v1). */
static int collect(const cy_facet_spec *f, cy_facet_layout *l, const CyDataFrame *const *dfs,
                   int ndf, int v0, int v1, int (*out)[2 * CY_FACET_MAX_VARS], char *err,
                   size_t errsz)
{
    int n = 0;
    for (int d = 0; d < ndf; d++) {
        if (!has_all(f, dfs[d])) continue;
        cy_vec v[2 * CY_FACET_MAX_VARS];
        memset(v, 0, sizeof v);
        int rc = 0;
        for (int k = v0; k < v1 && !rc; k++) rc = eval_disc(dfs[d], var_name(f, k), &v[k], err, errsz);
        int rows = cy_df_nrow(dfs[d]);
        for (int i = 0; i < rows && !rc; i++) {
            int key[2 * CY_FACET_MAX_VARS], na = 0;
            for (int k = v0; k < v1; k++) {
                key[k] = cy_scale_level_index(&l->var[k], cy_vec_label(&v[k], i));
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
            if (n >= CY_FACET_MAX_PANELS) {
                snprintf(err, errsz, "%s(): more than %d panels", facet_call(f), CY_FACET_MAX_PANELS);
                rc = -1;
                break;
            }
            for (int k = v0; k < v1; k++) out[n][k] = key[k];
            n++;
        }
        for (int k = v0; k < v1; k++) cy_vec_free(&v[k]);
        if (rc) return -1;
    }
    /* order lexicographically by level order */
    for (int a = 1; a < n; a++)
        for (int b = a; b > 0; b--) {
            int cmp = 0;
            for (int k = v0; k < v1 && !cmp; k++) cmp = out[b - 1][k] - out[b][k];
            if (cmp <= 0) break;
            int tmp[2 * CY_FACET_MAX_VARS];
            memcpy(tmp, out[b], sizeof tmp);
            memcpy(out[b], out[b - 1], sizeof tmp);
            memcpy(out[b - 1], tmp, sizeof tmp);
        }
    return n;
}

int cy_facet_layout_build(const cy_facet_spec *f, const CyDataFrame *const *dfs, int ndf,
                          cy_facet_layout *l, char *err, size_t errsz)
{
    memset(l, 0, sizeof *l);
    if (f->type == CY_FACET_NULL) {
        l->npanels = l->nrow = l->ncol = 1;
        return 0;
    }
    l->nvar = f->nrowv + f->ncolv;
    for (int k = 0; k < l->nvar; k++) {
        cy_scale_init(&l->var[k], CY_A_GROUP);
        l->var[k].kind = CY_SCALE_DISC;
    }
    /* train the level set of each variable on every frame that has it */
    int any = 0;
    for (int d = 0; d < ndf; d++) {
        if (!has_all(f, dfs[d])) continue;
        any = 1;
        for (int k = 0; k < l->nvar; k++) {
            cy_vec v;
            if (eval_disc(dfs[d], var_name(f, k), &v, err, errsz)) return -1;
            int rc = cy_scale_train_disc(&l->var[k], &v);
            cy_vec_free(&v);
            if (rc) {
                snprintf(err, errsz, "%s(): out of memory", facet_call(f));
                return -1;
            }
        }
    }
    if (!any) {
        snprintf(err, errsz, "%s(): no layer has the variable \"%s\"", facet_call(f), var_name(f, 0));
        return -1;
    }
    int rows[CY_FACET_MAX_PANELS][2 * CY_FACET_MAX_VARS];
    int cols[CY_FACET_MAX_PANELS][2 * CY_FACET_MAX_VARS];
    if (f->type == CY_FACET_WRAP) {
        int n = collect(f, l, dfs, ndf, 0, f->nrowv, rows, err, errsz);
        if (n < 0) return -1;
        l->npanels = n;
        cy_wrap_dims(n, f->nrow, f->ncol, &l->nrow, &l->ncol);
        if (l->nrow * l->ncol < n) {
            snprintf(err, errsz, "facet_wrap(): %d x %d panels cannot hold %d facets", l->nrow, l->ncol, n);
            return -1;
        }
        const char *names[CY_FACET_MAX_VARS], *vals[CY_FACET_MAX_VARS];
        for (int k = 0; k < f->nrowv; k++) names[k] = var_name(f, k);
        l->nlabels = 0;
        for (int p = 0; p < n; p++) {
            l->row[p] = p / l->ncol;
            l->col[p] = p % l->ncol;
            memcpy(l->combo[p], rows[p], sizeof l->combo[p]);
            for (int k = 0; k < f->nrowv; k++) vals[k] = l->var[k].levels[rows[p][k]];
            l->nlabels = cy_labeller_apply(f->labeller, 2, names, vals, f->nrowv, l->label[p]);
        }
        return 0;
    }
    /* grid: all row combos x all column combos */
    int nr = f->nrowv ? collect(f, l, dfs, ndf, 0, f->nrowv, rows, err, errsz) : 1;
    if (nr < 0) return -1;
    int nc = f->ncolv ? collect(f, l, dfs, ndf, f->nrowv, l->nvar, cols, err, errsz) : 1;
    if (nc < 0) return -1;
    if (nr * nc > CY_FACET_MAX_PANELS) {
        snprintf(err, errsz, "facet_grid(): %d x %d panels is too many", nr, nc);
        return -1;
    }
    l->nrow = nr;
    l->ncol = nc;
    l->npanels = nr * nc;
    const char *names[CY_FACET_MAX_VARS], *vals[CY_FACET_MAX_VARS];
    l->nrow_labels = l->ncol_labels = 0;
    for (int k = 0; k < f->nrowv; k++) names[k] = var_name(f, k);
    for (int r = 0; r < nr && f->nrowv; r++) {
        for (int k = 0; k < f->nrowv; k++) vals[k] = l->var[k].levels[rows[r][k]];
        l->nrow_labels = cy_labeller_apply(f->labeller, 0, names, vals, f->nrowv, l->row_label[r]);
    }
    for (int k = 0; k < f->ncolv; k++) names[k] = var_name(f, f->nrowv + k);
    for (int c = 0; c < nc && f->ncolv; c++) {
        for (int k = 0; k < f->ncolv; k++) vals[k] = l->var[f->nrowv + k].levels[cols[c][f->nrowv + k]];
        l->ncol_labels = cy_labeller_apply(f->labeller, 1, names, vals, f->ncolv, l->col_label[c]);
    }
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

int cy_facet_assign(const cy_facet_spec *f, const cy_facet_layout *l, const CyDataFrame *df,
                    int *panel, char *err, size_t errsz)
{
    int n = df ? cy_df_nrow(df) : 0;
    if (f->type == CY_FACET_NULL) {
        for (int i = 0; i < n; i++) panel[i] = 0;
        return 1;
    }
    if (!has_all(f, df)) return 0;
    cy_vec v[2 * CY_FACET_MAX_VARS];
    memset(v, 0, sizeof v);
    for (int k = 0; k < l->nvar; k++)
        if (eval_disc(df, var_name(f, k), &v[k], err, errsz)) {
            for (int j = 0; j < k; j++) cy_vec_free(&v[j]);
            return -1;
        }
    for (int i = 0; i < n; i++) {
        int key[2 * CY_FACET_MAX_VARS], na = 0;
        for (int k = 0; k < l->nvar; k++) {
            key[k] = cy_scale_level_index(&l->var[k], cy_vec_label(&v[k], i));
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
    for (int k = 0; k < l->nvar; k++) cy_vec_free(&v[k]);
    return 1;
}

/* ------------------------------------------------------------------------ */
/* Labellers                                                                 */
/* ------------------------------------------------------------------------ */

static void labfn_free(cy_labfn *f)
{
    for (int i = 0; i < 2 * f->nlookup; i++) free(f->lookup[i]);
    free(f->lookup);
    f->lookup = NULL;
    f->nlookup = 0;
}

static char *dup_str(const char *s)
{
    size_t n = strlen(s) + 1;
    char *r = malloc(n);
    if (r) memcpy(r, s, n);
    return r;
}

/* One labeller function from its public form. */
static int labfn_compile(cy_labfn *out, const CyLabeller *in, char *err, size_t errsz)
{
    memset(out, 0, sizeof *out);
    snprintf(out->sep, sizeof out->sep, "%s", in->sep ? in->sep : ": ");
    out->width = in->width > 0 ? in->width : 25;
    if (in->lookup.n > 0) {
        if (in->lookup.n % 2) {
            snprintf(err, errsz, "as_labeller(): the lookup needs value, label pairs (%d strings given)",
                     in->lookup.n);
            return -1;
        }
        out->kind = CY_LAB_LOOKUP;
        out->lookup = calloc((size_t)in->lookup.n, sizeof *out->lookup);
        if (!out->lookup) goto oom;
        out->nlookup = in->lookup.n / 2;
        for (int i = 0; i < in->lookup.n; i++) {
            const char *s = in->lookup.v[i] ? in->lookup.v[i] : "NA";
            if (!(out->lookup[i] = dup_str(s))) goto oom;
        }
        return 0;
    }
    const char *fn = in->fn;
    if (!fn || strcmp(fn, "label_value") == 0) out->kind = CY_LAB_VALUE;
    else if (strcmp(fn, "label_both") == 0) out->kind = CY_LAB_BOTH;
    else if (strcmp(fn, "label_context") == 0) out->kind = CY_LAB_CONTEXT;
    else if (strcmp(fn, "label_wrap_gen") == 0) out->kind = CY_LAB_WRAP;
    else {
        snprintf(err, errsz,
                 "labeller: unknown .fn \"%s\" (use \"label_value\", \"label_both\", \"label_context\" "
                 "or \"label_wrap_gen\")",
                 fn);
        return -1;
    }
    return 0;
oom:
    labfn_free(out);
    snprintf(err, errsz, "labeller: out of memory");
    return -1;
}

void cy_labeller_free(cy_labeller *l)
{
    if (!l) return;
    labfn_free(&l->dflt);
    labfn_free(&l->rows);
    labfn_free(&l->cols);
    for (int k = 0; k < l->nvars; k++) labfn_free(&l->varfn[k]);
    memset(l, 0, sizeof *l);
}

int cy_labeller_compile(cy_labeller *out, const CyLabeller *in, char *err, size_t errsz)
{
    memset(out, 0, sizeof *out);
    /* a zeroed labeller (none given) is label_value() */
    int given = in->fn || in->lookup.n > 0 || in->per_variable_;
    out->multi_line = !given || in->multi_line != 0;
    out->per_variable = in->per_variable_ != 0;
    if (labfn_compile(&out->dflt, in, err, errsz)) return -1;
    if (!out->per_variable) return 0;
    if (in->rows) {
        if (labfn_compile(&out->rows, in->rows, err, errsz)) goto fail;
        out->has_rows = 1;
    }
    if (in->cols) {
        if (labfn_compile(&out->cols, in->cols, err, errsz)) goto fail;
        out->has_cols = 1;
    }
    for (int k = 0; k < 4; k++) {
        if (!in->vars[k].var) continue;
        if (!in->vars[k].labeller) {
            snprintf(err, errsz, "labeller(): .vars entry \"%s\" has no labeller", in->vars[k].var);
            goto fail;
        }
        snprintf(out->var[out->nvars], sizeof out->var[0], "%s", in->vars[k].var);
        if (labfn_compile(&out->varfn[out->nvars], in->vars[k].labeller, err, errsz)) goto fail;
        out->nvars++;
    }
    return 0;
fail:
    cy_labeller_free(out);
    return -1;
}

/* Appends s to out (size CY_LABEL_MAX), truncating. */
static void cat_label(char *out, const char *s)
{
    size_t n = strlen(out);
    while (*s && n + 1 < CY_LABEL_MAX) out[n++] = *s++;
    out[n] = 0;
}

/* strwrap(width): words greedily on lines shorter than `width`
 * characters, joined by newlines (a longer word gets a line alone). */
static void wrap_label(const char *s, int width, char *out)
{
    out[0] = 0;
    size_t line = 0;
    int first = 1;
    while (*s) {
        while (*s == ' ' || *s == '\t' || *s == '\n') s++;
        if (!*s) break;
        size_t w = 0;
        while (s[w] && s[w] != ' ' && s[w] != '\t' && s[w] != '\n') w++;
        char word[CY_LABEL_MAX];
        snprintf(word, sizeof word, "%.*s", (int)(w < sizeof word ? w : sizeof word - 1), s);
        if (first) {
            line = w;
        } else if (line + 1 + w < (size_t)width) {
            cat_label(out, " ");
            line += 1 + w;
        } else {
            cat_label(out, "\n");
            line = w;
        }
        cat_label(out, word);
        first = 0;
        s += w;
    }
}

/* One variable alone: `keep` makes a lookup keep values it lacks (inside
 * labeller()); a top-level as_labeller() writes "NA" for them. */
static void label_one(const cy_labfn *f, const char *name, const char *value, int keep, char *out)
{
    switch (f->kind) {
    case CY_LAB_BOTH:
        out[0] = 0;
        cat_label(out, name);
        cat_label(out, f->sep);
        cat_label(out, value);
        return;
    case CY_LAB_WRAP:
        wrap_label(value, f->width, out);
        return;
    case CY_LAB_LOOKUP:
        for (int i = 0; i < f->nlookup; i++)
            if (strcmp(f->lookup[2 * i], value) == 0) {
                snprintf(out, CY_LABEL_MAX, "%s", f->lookup[2 * i + 1]);
                return;
            }
        snprintf(out, CY_LABEL_MAX, "%s", keep ? value : "NA");
        return;
    default: /* value, and context for one variable */
        snprintf(out, CY_LABEL_MAX, "%s", value);
    }
}

int cy_labeller_apply(const cy_labeller *l, int margin, const char *const *names, const char *const *values,
                      int nv, char out[][CY_LABEL_MAX])
{
    static const cy_labeller value_labeller = { .multi_line = 1 };
    if (!l) l = &value_labeller;
    if (nv <= 0) return 0;
    char lab[2 * CY_FACET_MAX_VARS][CY_LABEL_MAX];
    if (l->per_variable) {
        for (int k = 0; k < nv; k++) {
            const cy_labfn *f = &l->dflt;
            int found = 0;
            for (int j = 0; j < l->nvars && !found; j++)
                if (strcmp(l->var[j], names[k]) == 0) f = &l->varfn[j], found = 1;
            if (!found) {
                if (margin == 0 && l->has_rows) f = &l->rows;
                else if (margin == 1 && l->has_cols) f = &l->cols;
                else if (margin == 2 && l->has_cols) f = &l->cols; /* wrap: either margin */
                else if (margin == 2 && l->has_rows) f = &l->rows;
            }
            label_one(f, names[k], values[k], 1, lab[k]);
        }
    } else {
        const cy_labfn *f = &l->dflt;
        cy_lab_kind kind = f->kind == CY_LAB_CONTEXT ? (nv == 1 ? CY_LAB_VALUE : CY_LAB_BOTH) : f->kind;
        if (!l->multi_line && nv > 1 && (kind == CY_LAB_BOTH || kind == CY_LAB_WRAP)) {
            /* label_both(multi_line = FALSE): "a, b: 1, 2"; label_wrap_gen
             * wraps the joined values */
            char nm[CY_LABEL_MAX] = "", vl[CY_LABEL_MAX] = "";
            for (int k = 0; k < nv; k++) {
                if (k) cat_label(nm, ", "), cat_label(vl, ", ");
                cat_label(nm, names[k]);
                cat_label(vl, values[k]);
            }
            if (kind == CY_LAB_BOTH) {
                out[0][0] = 0;
                cat_label(out[0], nm);
                cat_label(out[0], f->sep);
                cat_label(out[0], vl);
            } else {
                wrap_label(vl, f->width, out[0]);
            }
            return 1;
        }
        cy_labfn g = *f;
        g.kind = kind;
        for (int k = 0; k < nv; k++) label_one(&g, names[k], values[k], 0, lab[k]);
    }
    if (l->multi_line || nv == 1) {
        for (int k = 0; k < nv; k++) memcpy(out[k], lab[k], CY_LABEL_MAX);
        return nv;
    }
    out[0][0] = 0;
    for (int k = 0; k < nv; k++) {
        if (k) cat_label(out[0], ", ");
        cat_label(out[0], lab[k]);
    }
    return 1;
}
