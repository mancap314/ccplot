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

/* d_n, the n-th partial numerator of the continued fraction of the
 * regularised incomplete beta function I_x(a, b) (DLMF 8.17.22):
 *   d_2m = m (b - m) x / ((a + 2m - 1)(a + 2m)),
 *   d_2m+1 = -(a + m)(a + b + m) x / ((a + 2m)(a + 2m + 1)). */
static double ib_term(int n, double a, double b, double x)
{
    double m = n / 2;
    if (n % 2 == 0) return m * (b - m) * x / ((a + 2 * m - 1) * (a + 2 * m));
    return -(a + m) * (a + b + m) * x / ((a + 2 * m) * (a + 2 * m + 1));
}

/* 1 / (1 + d_1 / (1 + d_2 / (1 + ...))), by the modified Lentz method
 * (Thompson and Barnett, J. Comput. Phys. 64, 1986) on the fraction
 * b_0 + a_1 / (b_1 + a_2 / (b_2 + ...)) with b_0 = 0, a_1 = 1, b_j = 1 and
 * a_j = d_(j-1). */
static double ib_fraction(double a, double b, double x)
{
    const double floor_ = 1e-300;
    double f = floor_, C = f, D = 0;
    for (int j = 1; j <= 2000; j++) {
        double aj = j == 1 ? 1 : ib_term(j - 1, a, b, x);
        D = 1 + aj * D;
        C = 1 + aj / C;
        if (fabs(D) < floor_) D = floor_;
        if (fabs(C) < floor_) C = floor_;
        D = 1 / D;
        double delta = C * D;
        f *= delta;
        if (fabs(delta - 1) < 1e-16) break;
    }
    return f;
}

/*
 * log Gamma(x) for x > 0. libm's lgamma is not thread-safe (it sets the
 * global signgam), so: Stirling's series for x >= 15, where its next term
 * is below 1e-19, after the recurrence Gamma(x + 1) = x Gamma(x) moves
 * smaller x up there. The same on every platform.
 */
static double log_gamma(double x)
{
    double shift = 0;
    if (x < 15) {
        double prod = 1;
        while (x < 15) prod *= x, x += 1;
        shift = log(prod);
    }
    double z = 1 / (x * x);
    /* B_2k / (2k (2k - 1) x^(2k - 1)), k = 1..8 */
    double series = (1.0 / 12 + z * (-1.0 / 360 + z * (1.0 / 1260 + z * (-1.0 / 1680 + z * (1.0 / 1188 +
                     z * (-691.0 / 360360 + z * (1.0 / 156 + z * (-3617.0 / 122400)))))))) / x;
    return (x - 0.5) * log(x) - x + 0.91893853320467274178 /* log sqrt(2 pi) */ + series - shift;
}

/* I_x(a, b) = x^a (1 - x)^b / (a B(a, b)) times the fraction, which
 * converges fast for x below the mean-like point (a + 1) / (a + b + 2);
 * above it the symmetry I_x(a, b) = 1 - I_(1-x)(b, a) is used. */
static double ibeta(double a, double b, double x)
{
    if (x <= 0) return 0;
    if (x >= 1) return 1;
    if (x > (a + 1) / (a + b + 2)) return 1 - ibeta(b, a, 1 - x);
    double log_front = a * log(x) + b * log1p(-x) - (log_gamma(a) + log_gamma(b) - log_gamma(a + b));
    return exp(log_front) / a * ib_fraction(a, b, x);
}

/* pt(t, df): Student t distribution function. */
double cy_pt_dist(double t, double df)
{
    double x = df / (df + t * t);
    double tail = 0.5 * ibeta(df / 2, 0.5, x); /* P(T > |t|) */
    return t >= 0 ? 1 - tail : tail;
}

/* qt(p, df) for 0 < p < 1: bisection on pt to double precision. */
double cy_qt_dist(double p, double df)
{
    if (!(p > 0 && p < 1) || !(df > 0)) return NAN;
    if (p == 0.5) return 0;
    if (p < 0.5) return -cy_qt_dist(1 - p, df);
    double lo = 0, hi = 1;
    while (cy_pt_dist(hi, df) < p && hi < 1e300) lo = hi, hi *= 2;
    for (int i = 0; i < 200; i++) {
        double mid = 0.5 * (lo + hi);
        if (mid == lo || mid == hi) break;
        if (cy_pt_dist(mid, df) < p) lo = mid;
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
int cy_lm_poly(const double *x, const double *y, const double *w, int n, int degree, const double *xs,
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

static int smooth_group(const cy_layer *l, const cy_ldata *g, cy_ldata *res, const cy_stat_ctx *ctx,
                        char *err, size_t errsz)
{
    const CyLayerArgs *p = &l->params;
    const double *x = cy_ldata_num(g, CY_A_X), *y = cy_ldata_num(g, CY_A_Y);
    const double *wt = cy_ldata_num(g, CY_A_WEIGHT);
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
        if (cy_loess(xs, ys, ws, m, span, 2, grid, nout, fit, want_se ? se : NULL, &df)) df = -1;
    } else {
        df = cy_lm_poly(xs, ys, ws, m, ctx->degree, grid, nout, fit, want_se ? se : NULL);
    }
    if (df < 0) {
        free(xs), free(ys), free(ws), free(grid), free(fit), free(se);
        snprintf(err, errsz, "stat_smooth(): the model could not be fitted (too few points or "
                             "collinear data)");
        return -1;
    }
    double level = p->level == p->level ? p->level : 0.95;
    double q = df > 0 ? cy_qt_dist((1 + level) / 2, df) : NAN;
    res->n = nout;
    double *rx = cy_ldata_set_num(res, CY_A_X), *ry = cy_ldata_set_num(res, CY_A_Y);
    if (!rx || !ry) goto oom;
    double *rmin = NULL, *rmax = NULL, *rse = NULL;
    if (want_se) {
        rmin = cy_ldata_set_num(res, CY_A_YMIN);
        rmax = cy_ldata_set_num(res, CY_A_YMAX);
        rse = cy_ldata_add_extra(res, "se");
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

static int smooth_compute(const cy_layer *l, const cy_ldata *in, cy_ldata *out, const cy_stat_ctx *ctx,
                          char *err, size_t errsz)
{
    memset(out, 0, sizeof *out);
    if (!cy_ldata_num(in, CY_A_X) || !cy_ldata_num(in, CY_A_Y)) {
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
            snprintf(err, errsz, "stat_smooth(.method): method \"gam\" (ggplot2's default from 1000 "
                                 "points) is not available; use .method = \"lm\" or \"loess\"");
        else
            snprintf(err, errsz, "stat_smooth(.method): method \"%s\" is not available; use .method = "
                                 "\"lm\" or \"loess\"", method);
        return -1;
    }
    int degree = formula_degree(l->params.formula);
    if (degree < 0) {
        snprintf(err, errsz, "stat_smooth(.formula): unsupported formula \"%s\" (use \"y ~ x\" or "
                             "\"y ~ poly(x, k)\")", l->params.formula);
        return -1;
    }
    if (loess && l->params.formula && degree != 1) {
        snprintf(err, errsz, "stat_smooth(.method): method \"loess\" takes the formula \"y ~ x\"");
        return -1;
    }
    cy_stat_ctx c = *ctx;
    c.degree = degree;
    c.loess = loess;
    return cy_stat_by_group(l, in, out, &c, smooth_group, err, errsz);
}

const cy_stat CY_STAT_SMOOTH = { .name = "smooth", .compute = smooth_compute,
    .orient = { .ok = 1, .ambiguous = 1 } };
