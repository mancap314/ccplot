/*
 * stat_smooth (ggplot2's StatSmooth with predictdf()): weighted least
 * squares fits (lm, with polynomial formulas), loess, and their confidence
 * bands.
 * SPDX-License-Identifier: MIT
 */
#include "stat/stat.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* Student t quantiles                                                       */
/* ------------------------------------------------------------------------ */

/* Continued fraction of the regularised incomplete beta (Lentz). */
static double betacf(double a, double b, double x)
{
    const double tiny = 1e-300;
    double qab = a + b, qap = a + 1, qam = a - 1;
    double c = 1, d = 1 - qab * x / qap;
    if (fabs(d) < tiny) d = tiny;
    d = 1 / d;
    double h = d;
    for (int m = 1; m <= 1000; m++) {
        int m2 = 2 * m;
        double aa = m * (b - m) * x / ((qam + m2) * (a + m2));
        d = 1 + aa * d;
        if (fabs(d) < tiny) d = tiny;
        c = 1 + aa / c;
        if (fabs(c) < tiny) c = tiny;
        d = 1 / d;
        h *= d * c;
        aa = -(a + m) * (qab + m) * x / ((a + m2) * (qap + m2));
        d = 1 + aa * d;
        if (fabs(d) < tiny) d = tiny;
        c = 1 + aa / c;
        if (fabs(c) < tiny) c = tiny;
        d = 1 / d;
        double del = d * c;
        h *= del;
        if (fabs(del - 1) < 1e-16) break;
    }
    return h;
}

/* I_x(a, b), the regularised incomplete beta function. */
static double ibeta(double a, double b, double x)
{
    if (x <= 0) return 0;
    if (x >= 1) return 1;
    double lbt = lgamma(a + b) - lgamma(a) - lgamma(b) + a * log(x) + b * log1p(-x);
    if (x < (a + 1) / (a + b + 2)) return exp(lbt) * betacf(a, b, x) / a;
    return 1 - exp(lbt) * betacf(b, a, 1 - x) / b;
}

/* pt(t, df): Student t distribution function. */
double cc_pt_dist(double t, double df)
{
    double x = df / (df + t * t);
    double tail = 0.5 * ibeta(df / 2, 0.5, x); /* P(T > |t|) */
    return t >= 0 ? 1 - tail : tail;
}

/* qt(p, df) for 0 < p < 1: bisection on pt to double precision. */
double cc_qt_dist(double p, double df)
{
    if (!(p > 0 && p < 1) || !(df > 0)) return NAN;
    if (p == 0.5) return 0;
    if (p < 0.5) return -cc_qt_dist(1 - p, df);
    double lo = 0, hi = 1;
    while (cc_pt_dist(hi, df) < p && hi < 1e300) lo = hi, hi *= 2;
    for (int i = 0; i < 200; i++) {
        double mid = 0.5 * (lo + hi);
        if (mid == lo || mid == hi) break;
        if (cc_pt_dist(mid, df) < p) lo = mid;
        else hi = mid;
    }
    return 0.5 * (lo + hi);
}

/* ------------------------------------------------------------------------ */
/* Weighted least squares via Householder QR                                 */
/* ------------------------------------------------------------------------ */

/*
 * Fits y ~ poly(x, degree) by weighted least squares on the rows with
 * w > 0 and predicts at xs[0..nout-1]: fit, and (se != NULL) the standard
 * error of the fit, as predict.lm(se.fit = TRUE). x is centred and scaled
 * first (fitted values do not change). Returns the residual degrees of
 * freedom, or -1 if the fit is rank deficient or out of memory.
 */
int cc_lm_poly(const double *x, const double *y, const double *w, int n, int degree, const double *xs,
               int nout, double *fit, double *se)
{
    int p = degree + 1;
    if (n < p) return -1;
    double mean = 0, sd = 0;
    for (int i = 0; i < n; i++) mean += x[i];
    mean /= n;
    for (int i = 0; i < n; i++) sd += (x[i] - mean) * (x[i] - mean);
    sd = n > 1 ? sqrt(sd / (n - 1)) : 1;
    if (!(sd > 0)) sd = 1;
    double *a = malloc((size_t)n * (size_t)p * sizeof *a); /* column-major n x p */
    double *b = malloc((size_t)n * sizeof *b), *beta = malloc((size_t)p * sizeof *beta);
    double *tau = malloc((size_t)p * sizeof *tau), *v = malloc((size_t)p * sizeof *v);
    if (!a || !b || !beta || !tau || !v) {
        free(a), free(b), free(beta), free(tau), free(v);
        return -1;
    }
    for (int i = 0; i < n; i++) { /* sqrt(w) * [1, t, t^2, ...], sqrt(w) * y */
        double sw = sqrt(w[i]), t = (x[i] - mean) / sd, pw = 1;
        for (int j = 0; j < p; j++, pw *= t) a[(size_t)j * n + i] = sw * pw;
        b[i] = sw * y[i];
    }
    int rank_ok = 1;
    for (int j = 0; j < p; j++) { /* Householder reflections */
        double *col = a + (size_t)j * n, norm = 0;
        for (int i = j; i < n; i++) norm += col[i] * col[i];
        norm = sqrt(norm);
        if (norm == 0) {
            rank_ok = 0;
            break;
        }
        double alpha = col[j] > 0 ? -norm : norm;
        double v0 = col[j] - alpha;
        col[j] = alpha; /* R[j][j] */
        double vnorm2 = v0 * v0;
        for (int i = j + 1; i < n; i++) vnorm2 += col[i] * col[i];
        tau[j] = vnorm2 > 0 ? 2 / vnorm2 : 0;
        /* apply H = I - tau v v' (v = [v0, col[j+1..]]) to later columns and b */
        for (int k = j + 1; k <= p; k++) {
            double *ck = k < p ? a + (size_t)k * n : b;
            double s = v0 * ck[j];
            for (int i = j + 1; i < n; i++) s += col[i] * ck[i];
            s *= tau[j];
            ck[j] -= s * v0;
            for (int i = j + 1; i < n; i++) ck[i] -= s * col[i];
        }
    }
    /* rank check relative to the largest diagonal, as lm's tolerance */
    double rmax = 0;
    for (int j = 0; rank_ok && j < p; j++) rmax = fmax(rmax, fabs(a[(size_t)j * n + j]));
    for (int j = 0; rank_ok && j < p; j++)
        if (fabs(a[(size_t)j * n + j]) <= 1e-7 * rmax) rank_ok = 0;
    if (!rank_ok) {
        free(a), free(b), free(beta), free(tau), free(v);
        return -1;
    }
    for (int j = p - 1; j >= 0; j--) { /* back substitution R beta = Q'b */
        double s = b[j];
        for (int k = j + 1; k < p; k++) s -= a[(size_t)k * n + j] * beta[k];
        beta[j] = s / a[(size_t)j * n + j];
    }
    double rss = 0;
    for (int i = p; i < n; i++) rss += b[i] * b[i]; /* residuals live in Q'b below row p */
    int df = n - p;
    double sigma2 = df > 0 ? rss / df : NAN;
    for (int o = 0; o < nout; o++) {
        double t = (xs[o] - mean) / sd, pw = 1, f = 0;
        for (int j = 0; j < p; j++, pw *= t) {
            f += beta[j] * pw;
            v[j] = pw;
        }
        fit[o] = f;
        if (se) { /* se = sigma * || R^-T x0 || */
            double s2 = 0;
            for (int j = 0; j < p; j++) {
                double s = v[j];
                for (int k = 0; k < j; k++) s -= a[(size_t)j * n + k] * v[k];
                v[j] = s / a[(size_t)j * n + j];
                s2 += v[j] * v[j];
            }
            se[o] = sqrt(sigma2 * s2);
        }
    }
    free(a), free(b), free(beta), free(tau), free(v);
    return df;
}

/* ------------------------------------------------------------------------ */
/* loess (local polynomial regression, R's loess with surface = "direct")   */
/* ------------------------------------------------------------------------ */

static int cmp_dbl(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

/*
 * The loess fit at x0 as a linear combination of the observations:
 * l[j] such that fit = sum_j l[j] * y[j]. Local polynomial of `degree`
 * (falls back to a lower degree when the neighbourhood is degenerate),
 * tricube weights over the q nearest points times the prior weights w.
 * `dist` is scratch space of n doubles. Returns 0, or -1 if no fit.
 */
static int loess_row(const double *x, const double *w, int n, double span, int degree, double x0,
                     double *l, double *dist)
{
    int q = (int)floor(n * span);
    if (q < 1) q = 1;
    if (q > n) q = n;
    for (int i = 0; i < n; i++) dist[i] = fabs(x[i] - x0);
    double *sorted = l; /* borrow l as scratch for the order statistic */
    memcpy(sorted, dist, (size_t)n * sizeof *sorted);
    qsort(sorted, (size_t)n, sizeof *sorted, cmp_dbl);
    double h = sorted[q - 1];
    if (span > 1) h *= span; /* R: the largest distance times span^(1/p) */
    if (!(h > 0)) h = sorted[n - 1] > 0 ? sorted[n - 1] : 1;
    for (int deg = degree; deg >= 0; deg--) {
        int p = deg + 1;
        /* weighted normal equations in the centred basis (x - x0)^k / h^k */
        double xtx[9] = { 0 }, inv[9];
        for (int i = 0; i < n; i++) {
            double u = dist[i] / h;
            double wi = u < 1 ? (1 - u * u * u) * (1 - u * u * u) * (1 - u * u * u) * w[i] : 0;
            if (wi <= 0) continue;
            double t = (x[i] - x0) / h, b[3] = { 1, t, t * t };
            for (int r = 0; r < p; r++)
                for (int c = 0; c < p; c++) xtx[r * 3 + c] += wi * b[r] * b[c];
        }
        /* invert the p x p system by Gauss-Jordan with partial pivoting */
        double m[3][6];
        for (int r = 0; r < p; r++)
            for (int c = 0; c < 2 * p; c++) m[r][c] = c < p ? xtx[r * 3 + c] : (c - p == r);
        int ok = 1;
        double scale = 0;
        for (int r = 0; r < p; r++) scale = fmax(scale, fabs(xtx[r * 3 + r]));
        for (int col = 0; col < p && ok; col++) {
            int piv = col;
            for (int r = col + 1; r < p; r++)
                if (fabs(m[r][col]) > fabs(m[piv][col])) piv = r;
            if (!(fabs(m[piv][col]) > 1e-10 * scale)) {
                ok = 0;
                break;
            }
            for (int c = 0; c < 2 * p; c++) {
                double t = m[col][c];
                m[col][c] = m[piv][c];
                m[piv][c] = t;
            }
            double d = m[col][col];
            for (int c = 0; c < 2 * p; c++) m[col][c] /= d;
            for (int r = 0; r < p; r++)
                if (r != col) {
                    double f = m[r][col];
                    for (int c = 0; c < 2 * p; c++) m[r][c] -= f * m[col][c];
                }
        }
        if (!ok) continue; /* degenerate neighbourhood: lower the degree */
        for (int r = 0; r < p; r++)
            for (int c = 0; c < p; c++) inv[r * 3 + c] = m[r][c + p];
        /* fit = e1' (X'WX)^-1 X'W y  =>  l_j = w_j * (row 0 of inv) . b_j */
        for (int i = 0; i < n; i++) {
            double u = dist[i] / h;
            double wi = u < 1 ? (1 - u * u * u) * (1 - u * u * u) * (1 - u * u * u) * w[i] : 0;
            if (wi <= 0) {
                l[i] = 0;
                continue;
            }
            double t = (x[i] - x0) / h, b[3] = { 1, t, t * t }, s = 0;
            for (int c = 0; c < p; c++) s += inv[c] * b[c];
            l[i] = wi * s;
        }
        return 0;
    }
    return -1;
}

int cc_loess(const double *x, const double *y, const double *w, int n, double span, int degree,
             const double *xs, int nout, double *fit, double *se, double *df_out)
{
    double *l = malloc((size_t)n * sizeof *l), *dist = malloc((size_t)n * sizeof *dist);
    double *lmat = se ? malloc((size_t)n * (size_t)n * sizeof *lmat) : NULL;
    int rc = -1;
    if (!l || !dist || (se && !lmat)) goto done;
    for (int o = 0; o < nout; o++) {
        if (loess_row(x, w, n, span, degree, xs[o], l, dist)) goto done;
        double f = 0;
        for (int j = 0; j < n; j++) f += l[j] * y[j];
        fit[o] = f;
        if (se) { /* var(fit) = sigma^2 * sum l_j^2 / w_j, sigma below */
            double s = 0;
            for (int j = 0; j < n; j++) s += l[j] * l[j] / (w[j] > 0 ? w[j] : 1);
            se[o] = s;
        }
    }
    if (se) {
        /* smoother matrix at the data: residuals, delta1, delta2 */
        double rss = 0;
        for (int i = 0; i < n; i++) {
            if (loess_row(x, w, n, span, degree, x[i], lmat + (size_t)i * n, dist)) goto done;
            double f = 0;
            for (int j = 0; j < n; j++) f += lmat[(size_t)i * n + j] * y[j];
            rss += w[i] * (y[i] - f) * (y[i] - f);
        }
        /* delta1 = trace((I - L)'(I - L)), delta2 = trace(((I - L)'(I - L))^2) */
        double d1 = 0;
        for (int i = 0; i < n; i++)
            for (int j = 0; j < n; j++) {
                double v = (i == j) - lmat[(size_t)i * n + j];
                d1 += v * v;
            }
        double d2 = 0;
        if (n <= 400) { /* exact: || B ||_F^2 with B = (I - L)'(I - L) */
            for (int a = 0; a < n; a++)
                for (int b = a; b < n; b++) {
                    double s = 0;
                    for (int k = 0; k < n; k++)
                        s += ((k == a) - lmat[(size_t)k * n + a]) * ((k == b) - lmat[(size_t)k * n + b]);
                    d2 += (a == b ? 1 : 2) * s * s;
                }
        } else {
            d2 = d1; /* large n: df ~ delta1 */
        }
        double sigma2 = d1 > 0 ? rss / d1 : NAN;
        for (int o = 0; o < nout; o++) se[o] = sqrt(sigma2 * se[o]);
        *df_out = d2 > 0 ? d1 * d1 / d2 : NAN;
    }
    rc = 0;
done:
    free(l);
    free(dist);
    free(lmat);
    return rc;
}

/* ------------------------------------------------------------------------ */
/* stat_smooth                                                               */
/* ------------------------------------------------------------------------ */

/* Polynomial degree of a formula: "y ~ x" is 1, "y ~ poly(x, k)" is k.
 * -1 if not understood. */
static int formula_degree(const char *f)
{
    if (!f) return 1;
    char buf[64];
    size_t n = 0;
    for (const char *s = f; *s && n + 1 < sizeof buf; s++)
        if (*s != ' ') buf[n++] = *s;
    buf[n] = '\0';
    if (strcmp(buf, "y~x") == 0) return 1;
    int k;
    char tail;
    if (sscanf(buf, "y~poly(x,%d%c", &k, &tail) == 2 && tail == ')' && k >= 1 && k <= 10 &&
        strchr(buf, ')') == buf + n - 1)
        return k;
    return -1;
}

static int smooth_group(const cc_layer *l, const cc_ldata *g, cc_ldata *res, const cc_stat_ctx *ctx,
                        char *err, size_t errsz)
{
    const CcLayerArgs *p = &l->params;
    const double *x = cc_ldata_num(g, CC_A_X), *y = cc_ldata_num(g, CC_A_Y);
    const double *wt = cc_ldata_num(g, CC_A_WEIGHT);
    double *xs = malloc((size_t)(g->n > 0 ? g->n : 1) * sizeof *xs);
    double *ys = malloc((size_t)(g->n > 0 ? g->n : 1) * sizeof *ys);
    double *ws = malloc((size_t)(g->n > 0 ? g->n : 1) * sizeof *ws);
    double *grid = NULL, *fit = NULL, *se = NULL;
    if (!xs || !ys || !ws) goto oom;
    int m = 0, distinct = 0;
    double lo = INFINITY, hi = -INFINITY;
    for (int i = 0; i < g->n; i++) { /* na.action = na.omit */
        double wi = wt ? wt[i] : 1;
        if (x[i] != x[i] || y[i] != y[i] || wi != wi) continue;
        xs[m] = x[i], ys[m] = y[i], ws[m] = wi;
        if (m > 0 && x[i] != xs[0]) distinct = 1;
        lo = fmin(lo, x[i]), hi = fmax(hi, x[i]);
        m++;
    }
    if (!distinct) { /* fewer than two distinct x: no fit */
        free(xs), free(ys), free(ws);
        res->n = 0;
        return 0;
    }
    int nout = p->n == p->n ? (int)p->n : 80;
    if (nout < 2) nout = 2;
    if (p->fullrange) lo = ctx->x_range[0], hi = ctx->x_range[1];
    int want_se = p->se != 0;
    grid = malloc((size_t)nout * sizeof *grid);
    fit = malloc((size_t)nout * sizeof *fit);
    se = malloc((size_t)nout * sizeof *se);
    if (!grid || !fit || !se) goto oom;
    for (int i = 0; i < nout; i++) grid[i] = i == nout - 1 ? hi : lo + i * ((hi - lo) / (nout - 1));
    double df = 0;
    if (ctx->loess) {
        double span = p->span == p->span ? p->span : 0.75;
        if (cc_loess(xs, ys, ws, m, span, 2, grid, nout, fit, want_se ? se : NULL, &df)) df = -1;
    } else {
        df = cc_lm_poly(xs, ys, ws, m, ctx->degree, grid, nout, fit, want_se ? se : NULL);
    }
    if (df < 0) {
        free(xs), free(ys), free(ws), free(grid), free(fit), free(se);
        snprintf(err, errsz, "stat_smooth(): the model could not be fitted (too few points or "
                             "collinear data)");
        return -1;
    }
    double level = p->level == p->level ? p->level : 0.95;
    double q = df > 0 ? cc_qt_dist((1 + level) / 2, df) : NAN;
    res->n = nout;
    double *rx = cc_ldata_set_num(res, CC_A_X), *ry = cc_ldata_set_num(res, CC_A_Y);
    if (!rx || !ry) goto oom;
    double *rmin = NULL, *rmax = NULL, *rse = NULL;
    if (want_se) {
        rmin = cc_ldata_set_num(res, CC_A_YMIN);
        rmax = cc_ldata_set_num(res, CC_A_YMAX);
        rse = cc_ldata_add_extra(res, "se");
        if (!rmin || !rmax || !rse) goto oom;
    }
    for (int i = 0; i < nout; i++) {
        rx[i] = grid[i];
        ry[i] = fit[i];
        if (want_se) {
            rmin[i] = fit[i] - q * se[i];
            rmax[i] = fit[i] + q * se[i];
            rse[i] = se[i];
        }
    }
    free(xs), free(ys), free(ws), free(grid), free(fit), free(se);
    return 0;
oom:
    free(xs), free(ys), free(ws), free(grid), free(fit), free(se);
    snprintf(err, errsz, "out of memory in stat_smooth");
    return -1;
}

static int smooth_compute(const cc_layer *l, const cc_ldata *in, cc_ldata *out, const cc_stat_ctx *ctx,
                          char *err, size_t errsz)
{
    memset(out, 0, sizeof *out);
    if (!cc_ldata_num(in, CC_A_X) || !cc_ldata_num(in, CC_A_Y)) {
        snprintf(err, errsz, "stat_smooth() requires numeric x and y aesthetics");
        return -1;
    }
    const char *method = l->params.method;
    if (!method) { /* ggplot2: loess below 1000 points per group, else gam */
        int *cnt = calloc((size_t)(in->ngroups > 0 ? in->ngroups : 1), sizeof *cnt), most = 0;
        if (!cnt) {
            snprintf(err, errsz, "out of memory in stat_smooth");
            return -1;
        }
        for (int i = 0; i < in->n; i++)
            if (in->group && ++cnt[in->group[i]] > most) most = cnt[in->group[i]];
        if (!in->group) most = in->n;
        free(cnt);
        method = most < 1000 ? "loess" : "gam";
    }
    int loess = strcmp(method, "loess") == 0;
    if (!loess && strcmp(method, "lm") != 0) {
        if (strcmp(method, "gam") == 0)
            snprintf(err, errsz, "stat_smooth(): method \"gam\" (ggplot2's default from 1000 "
                                 "points) is not available; use .method = \"lm\" or \"loess\"");
        else
            snprintf(err, errsz, "stat_smooth(): method \"%s\" is not available; use .method = "
                                 "\"lm\" or \"loess\"", method);
        return -1;
    }
    int degree = formula_degree(l->params.formula);
    if (degree < 0) {
        snprintf(err, errsz, "stat_smooth(): unsupported formula \"%s\" (use \"y ~ x\" or "
                             "\"y ~ poly(x, k)\")", l->params.formula);
        return -1;
    }
    if (loess && l->params.formula && degree != 1) {
        snprintf(err, errsz, "stat_smooth(): method \"loess\" takes the formula \"y ~ x\"");
        return -1;
    }
    cc_stat_ctx c = *ctx;
    c.degree = degree;
    c.loess = loess;
    return cc_stat_by_group(l, in, out, &c, smooth_group, err, errsz);
}

const cc_stat CC_STAT_SMOOTH = { .name = "smooth", .compute = smooth_compute,
    .orient = { .ok = 1, .ambiguous = 1 } };
