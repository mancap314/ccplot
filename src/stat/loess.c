/*
 * loess with one predictor as R's stats::loess() computes it by default
 * (family = "gaussian", surface = "interpolate", statistics = "approximate",
 * trace.hat = "exact", cell = 0.2), built on the parts of dloess
 * (Cleveland, Grosse and Shyu) that this case uses, with the statistics of
 * Cleveland and Grosse, "Computational methods for local regression",
 * Statistics and Computing 1, 1991.
 *
 *  - a k-d tree over x: cells split at the median until they hold at most
 *    fc = floor(n * span * cell) points (ehg126, ehg124, ehg125, ehg106);
 *  - a local regression at each vertex giving the value and the slope, by
 *    a pseudo-inverse of the column-equilibrated weighted design (ehg127);
 *  - cubic Hermite interpolation between vertices (ehg128);
 *  - the trace of the interpolated operator, then delta1 / delta2 from the
 *    empirical approximation of ehg141 (lowesa);
 *  - standard errors from the interpolated operator rows.
 *
 * Arrays below are 1-based where they mirror the Fortran ones.
 *
 * The routines translated here come from dloess, whose notice follows:
 *
 *   The authors of this software are Cleveland, Grosse, and Shyu.
 *   Copyright (c) 1989, 1992 by AT&T.
 *   Permission to use, copy, modify, and distribute this software for any
 *   purpose without fee is hereby granted, provided that this entire notice
 *   is included in all copies of any software which is or includes a copy
 *   or modification of this software and in all copies of the supporting
 *   documentation for such software.
 *   THIS SOFTWARE IS BEING PROVIDED "AS IS", WITHOUT ANY EXPRESS OR IMPLIED
 *   WARRANTY.  IN PARTICULAR, NEITHER THE AUTHORS NOR AT&T MAKE ANY
 *   REPRESENTATION OR WARRANTY OF ANY KIND CONCERNING THE MERCHANTABILITY
 *   OF THIS SOFTWARE OR ITS FITNESS FOR ANY PARTICULAR PURPOSE.
 *
 * SPDX-License-Identifier: MIT
 */
#include "stat/stat.h"

#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* One-dimensional k-d tree                                                 */
/* ------------------------------------------------------------------------ */

typedef struct {
    int nv, nc, nvmax, ncmax;
    double *v;            /* vertex positions, 1..nv */
    int *a;               /* cell split dimension (0: leaf), 1..nc */
    double *xi;           /* split value */
    int *lo, *hi;         /* children; for leaves the point range in pi */
    int *c1, *c2;         /* lower / upper vertex of each cell */
} kdtree;

/* ehg128 in one dimension: Hermite interpolation of vertex values g and
 * slopes s at z. */
static double kd_eval(const kdtree *t, const double *g, const double *s, double z)
{
    int j = 1;
    while (t->a[j] != 0) j = z <= t->xi[j] ? t->lo[j] : t->hi[j];
    int ll = t->c1[j], ur = t->c2[j];
    double w = t->v[ur] - t->v[ll], h = (z - t->v[ll]) / w;
    double phi0 = (1 - h) * (1 - h) * (1 + 2 * h), phi1 = h * h * (3 - 2 * h);
    double psi0 = h * (1 - h) * (1 - h), psi1 = h * h * (h - 1);
    return phi0 * g[ll] + phi1 * g[ur] + (psi0 * s[ll] + psi1 * s[ur]) * w;
}

/* The leaf containing z and its Hermite weights for the two vertices'
 * values (p0, p1) and slopes (q0, q1). */
static int kd_weights(const kdtree *t, double z, double *p0, double *p1, double *q0, double *q1)
{
    int j = 1;
    while (t->a[j] != 0) j = z <= t->xi[j] ? t->lo[j] : t->hi[j];
    int ll = t->c1[j], ur = t->c2[j];
    double w = t->v[ur] - t->v[ll], h = (z - t->v[ll]) / w;
    *p0 = (1 - h) * (1 - h) * (1 + 2 * h);
    *p1 = h * h * (3 - 2 * h);
    *q0 = h * (1 - h) * (1 - h) * w;
    *q1 = h * h * (h - 1) * w;
    return j;
}

/* ehg176: the fitted correction surface of ehg141, a fixed 1-d tree. */
static double ehg176(double z)
{
    static const int a[18] = { 0, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0 };
    static const int lo[18] = { 0, 2, 4, 6, 8, 10, 12, 14, 0, 0, 0, 0, 0, 0, 0, 16, 0, 0 };
    static const int hi[18] = { 0, 3, 5, 7, 9, 11, 13, 15, 0, 0, 0, 0, 0, 0, 0, 17, 0, 0 };
    static const double xi[18] = { 0, 0.3705, 0.2017, 0.5591, 0.1204, 0.2815, 0.4536, 0.7132,
                             0, 0, 0, 0, 0, 0, 0, 0.8751, 0, 0 };
    static const int c1[18] = { 0, 1, 1, 3, 1, 4, 3, 5, 1, 6, 4, 7, 3, 8, 5, 9, 9, 10 };
    static const int c2[18] = { 0, 2, 3, 2, 4, 3, 5, 2, 6, 4, 7, 3, 8, 5, 9, 2, 10, 2 };
    static const double v[11] = { 0, -5e-3, 1.005, 0.3705, 0.2017, 0.5591, 0.1204, 0.2815, 0.4536, 0.7132, 0.8751 };
    static const double g[11] = { 0, -9.0572e-2, -1.0856e-2, -5.3718e-2, 2.6152e-2, -5.8387e-2,
                            9.5807e-2, -3.1926e-2, -6.4170e-2, -2.0636e-2, 4.0172e-2 };
    static const double s[11] = { 0, 4.4844, -0.7736, -0.3495, -0.7286, 0.1611,
                            -0.7978, -0.4457, 3.2813e-2, 0.3350, -4.1032e-2 };
    /* the tree only reads these tables */
    kdtree t = { 10, 17, 10, 17, (double *)v, (int *)a, (double *)xi, (int *)lo, (int *)hi, (int *)c1, (int *)c2 };
    return kd_eval(&t, g, s, z);
}

/* ehg106: Floyd-Rivest selection on p[pi[il..ir]] so that p[pi[k]] is the
 * k-th smallest (1-based). */
static void select_k(int il, int ir, int k, const double *p, int *pi)
{
    int l = il, r = ir;
    while (l < r) {
        double t = p[pi[k]];
        int i = l, j = r, ii;
        ii = pi[l], pi[l] = pi[k], pi[k] = ii;
        if (t < p[pi[r]]) ii = pi[l], pi[l] = pi[r], pi[r] = ii;
        while (i < j) {
            ii = pi[i], pi[i] = pi[j], pi[j] = ii;
            i++, j--;
            while (p[pi[i]] < t) i++;
            while (t < p[pi[j]]) j--;
        }
        if (p[pi[l]] == t) {
            ii = pi[l], pi[l] = pi[j], pi[j] = ii;
        } else {
            j++;
            ii = pi[r], pi[r] = pi[j], pi[j] = ii;
        }
        if (j <= k) l = j + 1;
        if (k <= j) r = j - 1;
    }
}

typedef struct {
    double x;
    int i;
} keyed;

static int cmp_keyed(const void *a, const void *b)
{
    const keyed *p = a, *q = b;
    if (p->x != q->x) return p->x < q->x ? -1 : 1;
    return (p->i > q->i) - (p->i < q->i);
}

/*
 * The k-d tree of dloess in one dimension. The root spans the data range
 * widened by 0.5% on each side; cells are processed breadth first and are
 * split at a point value near their median until they hold at most fc
 * points. With the points sorted once by x (pi, 1-based), every cell is a
 * contiguous run pi[l..u].
 *
 * Split position: the median position m = (l + u) / 2, moved to the
 * nearest position where the sorted values differ across the cut (so that
 * equal values stay together), trying m, m + 1, m - 1, m + 2, m - 2, ...
 * and giving up (keeping m) at the first candidate outside [l, u - 1]. A
 * cell whose split value equals one of its vertices stays a leaf. The two
 * children share a new vertex at the split value.
 */
static void kd_build(kdtree *t, const double *x, int n, int fc, int *pi)
{
    double lo = DBL_MAX, hi = -DBL_MAX;
    for (int i = 1; i <= n; i++) lo = fmin(lo, x[i]), hi = fmax(hi, x[i]);
    double margin = 0.005 * fmax(hi - lo, 1e-10 * fmax(fabs(lo), fabs(hi)) + 1e-30);
    t->v[1] = lo - margin;
    t->v[2] = hi + margin;
    t->nv = 2;
    t->nc = 1;
    t->c1[1] = 1, t->c2[1] = 2;
    t->lo[1] = 1, t->hi[1] = n;
    keyed *k = malloc((size_t)n * sizeof *k);
    if (k) { /* sorted by x, ties in index order */
        for (int i = 0; i < n; i++) k[i].x = x[i + 1], k[i].i = i + 1;
        qsort(k, (size_t)n, sizeof *k, cmp_keyed);
        for (int i = 0; i < n; i++) pi[i + 1] = k[i].i;
        free(k);
    } else { /* out of memory: insertion sort in place (slow but correct) */
        for (int i = 1; i <= n; i++) pi[i] = i;
        for (int i = 2; i <= n; i++)
            for (int j = i; j > 1 && x[pi[j - 1]] > x[pi[j]]; j--) {
                int tmp = pi[j];
                pi[j] = pi[j - 1], pi[j - 1] = tmp;
            }
    }
    for (int p = 1; p <= t->nc; p++) {
        int l = t->lo[p], u = t->hi[p];
        double width = t->v[t->c2[p]] - t->v[t->c1[p]];
        int leaf = u - l + 1 <= fc || width <= 0 || t->ncmax < t->nc + 2 || t->nvmax < t->nv + 1;
        int m = (l + u) / 2;
        if (!leaf) {
            for (int step = 0;; step++) { /* offsets 0, +1, -1, +2, -2, ... */
                int off = step % 2 ? (step + 1) / 2 : -(step / 2);
                int c = m + off;
                if (c < l || c >= u) break;
                if (x[pi[c]] != x[pi[c + 1]]) {
                    m = c;
                    break;
                }
            }
            leaf = x[pi[m]] == t->v[t->c1[p]] || x[pi[m]] == t->v[t->c2[p]];
        }
        if (leaf) {
            t->a[p] = 0;
            continue;
        }
        double split = x[pi[m]];
        int vtx = 0; /* reuse a vertex already at the split value */
        for (int q = 1; q <= t->nv && !vtx; q++)
            if (t->v[q] == split) vtx = q;
        if (!vtx) t->v[vtx = ++t->nv] = split;
        int lc = ++t->nc, hc = ++t->nc;
        t->a[p] = 1;
        t->xi[p] = split;
        t->lo[p] = lc, t->hi[p] = hc;
        t->lo[lc] = l, t->hi[lc] = m, t->c1[lc] = t->c1[p], t->c2[lc] = vtx;
        t->lo[hc] = m + 1, t->hi[hc] = u, t->c1[hc] = vtx, t->c2[hc] = t->c2[p];
    }
}

/* ehg137: the leaves whose closure contains z. Returns their count. */
static int kd_leaves(const kdtree *t, double z, int *leaf, int max)
{
    int stack[64], top = 0, p = 1, n = 0;
    while (p > 0) {
        if (t->a[p] == 0) {
            if (n < max) leaf[n++] = p;
            p = top > 0 ? stack[--top] : 0;
        } else if (z == t->xi[p]) {
            if (top < 64) stack[top++] = t->hi[p];
            p = t->lo[p];
        } else {
            p = z <= t->xi[p] ? t->lo[p] : t->hi[p];
        }
    }
    return n;
}

/* ------------------------------------------------------------------------ */
/* Local regression at one point (ehg127)                                   */
/* ------------------------------------------------------------------------ */

/* Eigen-decomposition of a symmetric k x k matrix (k <= 3) by Jacobi
 * rotations: a is destroyed, eigenvalues in ev, vectors in the columns of
 * vec. */
static void jacobi(double a[3][3], int k, double ev[3], double vec[3][3])
{
    for (int i = 0; i < k; i++)
        for (int j = 0; j < k; j++) vec[i][j] = i == j;
    for (int sweep = 0; sweep < 60; sweep++) {
        double off = 0;
        for (int i = 0; i < k; i++)
            for (int j = i + 1; j < k; j++) off += a[i][j] * a[i][j];
        if (off < 1e-300) break;
        for (int p = 0; p < k; p++)
            for (int q = p + 1; q < k; q++) {
                if (a[p][q] == 0) continue;
                double theta = (a[q][q] - a[p][p]) / (2 * a[p][q]);
                double tt = (theta >= 0 ? 1 : -1) / (fabs(theta) + sqrt(theta * theta + 1));
                double c = 1 / sqrt(tt * tt + 1), s = tt * c;
                for (int r = 0; r < k; r++) {
                    double arp = a[r][p], arq = a[r][q];
                    a[r][p] = c * arp - s * arq;
                    a[r][q] = s * arp + c * arq;
                }
                for (int r = 0; r < k; r++) {
                    double apr = a[p][r], aqr = a[q][r];
                    a[p][r] = c * apr - s * aqr;
                    a[q][r] = s * apr + c * aqr;
                }
                for (int r = 0; r < k; r++) {
                    double vrp = vec[r][p], vrq = vec[r][q];
                    vec[r][p] = c * vrp - s * vrq;
                    vec[r][q] = s * vrp + c * vrq;
                }
            }
    }
    for (int i = 0; i < k; i++) ev[i] = a[i][i];
}

typedef struct {
    const double *x, *y, *rw; /* 1-based */
    int n, nf, k;             /* points, neighbours, columns (degree + 1) */
    double f;                 /* span */
    double *dist;             /* scratch, 1-based */
    int *psi;                 /* neighbour permutation, kept between calls */
    int nsing;                /* pseudo-inverse used */
} lfit;

/*
 * The local fit at q: coef[0] value, coef[1] slope. With lv / ls (1-based,
 * n + 1), also the operator rows: coef = sum_i l[i] * y[i].
 */
static void local_fit(lfit *f, double q, double coef[2], double *lv, double *ls)
{
    int n = f->n, nf = f->nf, k = f->k;
    for (int i = 1; i <= n; i++) f->dist[i] = (f->x[i] - q) * (f->x[i] - q);
    select_k(1, n, nf, f->dist, f->psi);
    double rho = f->dist[f->psi[nf]] * fmax(1.0, f->f);
    /* tricube weights (as squared row weights) and the equilibrated design */
    double colnor[3] = { 0, 0, 0 };
    for (int ii = 1; ii <= nf; ii++) {
        int i = f->psi[ii];
        double u = sqrt(f->dist[i] / rho), t3 = 1 - u * u * u;
        double w2 = f->rw[i] * t3 * t3 * t3;
        if (!(w2 > 0)) continue;
        double t = f->x[i] - q, b[3] = { 1, t, t * t };
        for (int c = 0; c < k; c++) colnor[c] += w2 * b[c] * b[c];
    }
    for (int c = 0; c < k; c++) colnor[c] = colnor[c] > 0 ? sqrt(colnor[c]) : 1;
    double g[3][3] = { { 0 } }, rhs[3] = { 0, 0, 0 };
    for (int ii = 1; ii <= nf; ii++) {
        int i = f->psi[ii];
        double u = sqrt(f->dist[i] / rho), t3 = 1 - u * u * u;
        double w2 = f->rw[i] * t3 * t3 * t3;
        if (!(w2 > 0)) continue;
        double t = f->x[i] - q, b[3] = { 1, t, t * t };
        for (int r = 0; r < k; r++) {
            rhs[r] += w2 * b[r] / colnor[r] * f->y[i];
            for (int c = 0; c < k; c++) g[r][c] += w2 * b[r] / colnor[r] * b[c] / colnor[c];
        }
    }
    /* pseudo-inverse of B~'B~ with R's tolerance on the singular values */
    double ev[3], vec[3][3];
    jacobi(g, k, ev, vec);
    double sigma[3], smax = 0;
    for (int j = 0; j < k; j++) sigma[j] = sqrt(fmax(ev[j], 0)), smax = fmax(smax, sigma[j]);
    double tol = smax * (100 * DBL_EPSILON);
    double pinv[3][3] = { { 0 } };
    int sing = 0;
    for (int j = 0; j < k; j++) {
        if (!(sigma[j] > tol)) {
            sing = 1;
            continue;
        }
        double inv = 1 / (sigma[j] * sigma[j]);
        for (int r = 0; r < k; r++)
            for (int c = 0; c < k; c++) pinv[r][c] += vec[r][j] * vec[c][j] * inv;
    }
    f->nsing += sing;
    for (int r = 0; r < 2; r++) {
        double s = 0;
        if (r < k)
            for (int c = 0; c < k; c++) s += pinv[r][c] * rhs[c];
        coef[r] = r < k ? s / colnor[r] : 0;
    }
    if (!lv) return;
    for (int i = 1; i <= n; i++) lv[i] = ls[i] = 0;
    for (int ii = 1; ii <= nf; ii++) {
        int i = f->psi[ii];
        double u = sqrt(f->dist[i] / rho), t3 = 1 - u * u * u;
        double w2 = f->rw[i] * t3 * t3 * t3;
        if (!(w2 > 0)) continue;
        double t = f->x[i] - q, b[3] = { 1, t, t * t };
        for (int r = 0; r < 2 && r < k; r++) {
            double s = 0;
            for (int c = 0; c < k; c++) s += pinv[r][c] * b[c] / colnor[c];
            (r == 0 ? lv : ls)[i] = w2 * s / colnor[r];
        }
    }
}

/* ------------------------------------------------------------------------ */
/* Statistics approximation (ehg141, lowesa)                                */
/* ------------------------------------------------------------------------ */

static void ehg141(double trl, int n, int deg, int k, int d, double *delta1, double *delta2)
{
    static const double c[48] = {
        .2971620, .3802660, .5886043, .4263766, .3346498, .6271053, .5241198, .3484836,
        .6687687, .6338795, .4076457, .7207693, .1611761, .3091323, .4401023, .2939609,
        .3580278, .5555741, .3972390, .4171278, .6293196, .4675173, .4699070, .6674802,
        .2848308, .2254512, .2914126, .5393624, .2517230, .3898970, .7603231, .2969113,
        .4740130, .9664956, .3629838, .5348889, .2075670, .2822574, .2369957, .3911566,
        .2981154, .3623232, .5508869, .3501989, .4371032, .7002667, .4291632, .4930370
    };
    double corx = sqrt(k / (double)n);
    double z = (sqrt(k / trl) - corx) / (1 - corx);
    z = fmin(1.0, fmax(0.0, z));
    double c4 = exp(ehg176(z));
    int i = 1 + 3 * ((d < 4 ? d : 4) - 1 + 4 * (deg - 1)); /* d <= 4 here */
    double c1 = c[i - 1], c2 = c[i], c3 = c[i + 1];
    *delta1 = n - trl * exp(c1 * pow(z, c2) * pow(1 - z, c3) * c4);
    i += 24;
    c1 = c[i - 1], c2 = c[i], c3 = c[i + 1];
    *delta2 = n - trl * exp(c1 * pow(z, c2) * pow(1 - z, c3) * c4);
}

/* lowesa: interpolates between the degree 1 and degree 2 approximations
 * at tau (the number of local coefficients). */
static void lowesa(double trl, int n, int d, int tau, double *delta1, double *delta2)
{
    double d1a, d2a, d1b, d2b;
    int dka = d + 1, dkb = (d + 2) * (d + 1) / 2;
    ehg141(trl, n, 1, tau, d, &d1a, &d2a);
    ehg141(trl, n, 2, tau, d, &d1b, &d2b);
    double alpha = (double)(tau - dka) / (double)(dkb - dka);
    *delta1 = (1 - alpha) * d1a + alpha * d1b;
    *delta2 = (1 - alpha) * d2a + alpha * d2b;
}

/* ------------------------------------------------------------------------ */
/* cc_loess                                                                 */
/* ------------------------------------------------------------------------ */

int cc_loess(const double *x0, const double *y0, const double *w0, int n, double span, int degree,
             const double *xs, int nout, double *fit, double *se, double *df_out)
{
    if (n < 1 || !(span > 0) || degree < 0 || degree > 2) return -1;
    int nf = (int)floor(n * span + 1e-5);
    if (nf > n) nf = n;
    if (nf <= 0) return -1;
    int k = degree + 1;
    int fc = (int)floor(n * (span * 0.2)); /* ifloor(n * (span * cell)) */
    int nvmax = n > 200 ? n : 200, ncmax = nvmax;
    int rc = -1;

    double *x = malloc((size_t)(n + 1) * sizeof *x), *y = malloc((size_t)(n + 1) * sizeof *y);
    double *rw = malloc((size_t)(n + 1) * sizeof *rw), *dist = malloc((size_t)(n + 1) * sizeof *dist);
    int *pi = malloc((size_t)(n + 1) * sizeof *pi), *psi = malloc((size_t)(n + 1) * sizeof *psi);
    kdtree t;
    memset(&t, 0, sizeof t);
    t.nvmax = nvmax, t.ncmax = ncmax;
    t.v = malloc((size_t)(nvmax + 2) * sizeof *t.v);
    t.a = calloc((size_t)(ncmax + 3), sizeof *t.a);
    t.xi = calloc((size_t)(ncmax + 3), sizeof *t.xi);
    t.lo = calloc((size_t)(ncmax + 3), sizeof *t.lo);
    t.hi = calloc((size_t)(ncmax + 3), sizeof *t.hi);
    t.c1 = calloc((size_t)(ncmax + 3), sizeof *t.c1);
    t.c2 = calloc((size_t)(ncmax + 3), sizeof *t.c2);
    double *gv = NULL, *gs = NULL, *lv = NULL, *ls = NULL, *diag = NULL, *row = NULL;
    int *leaf = NULL;
    if (!x || !y || !rw || !dist || !pi || !psi || !t.v || !t.a || !t.xi || !t.lo || !t.hi || !t.c1 ||
        !t.c2)
        goto done;
    for (int i = 1; i <= n; i++) x[i] = x0[i - 1], y[i] = y0[i - 1], rw[i] = w0 ? w0[i - 1] : 1;

    kd_build(&t, x, n, fc, pi);

    /* vertex values and slopes; operator rows when statistics are wanted */
    int nv = t.nv;
    gv = malloc((size_t)(nv + 1) * sizeof *gv);
    gs = malloc((size_t)(nv + 1) * sizeof *gs);
    if (!gv || !gs) goto done;
    if (se) {
        lv = malloc((size_t)(nv + 1) * (size_t)(n + 1) * sizeof *lv);
        ls = malloc((size_t)(nv + 1) * (size_t)(n + 1) * sizeof *ls);
        diag = calloc((size_t)(n + 1), sizeof *diag);
        row = malloc((size_t)(n + 1) * sizeof *row);
        leaf = malloc((size_t)(ncmax + 1) * sizeof *leaf);
        if (!lv || !ls || !diag || !row || !leaf) goto done;
    }
    lfit lf = { x, y, rw, n, nf, k, span, dist, psi, 0 };
    for (int i = 1; i <= n; i++) psi[i] = i;
    for (int l = 1; l <= nv; l++) {
        double coef[2];
        double *rv = se ? lv + (size_t)l * (n + 1) : NULL, *rs = se ? ls + (size_t)l * (n + 1) : NULL;
        local_fit(&lf, t.v[l], coef, rv, rs);
        gv[l] = coef[0];
        gs[l] = coef[1];
    }

    /* the surface at the requested points (NA outside the data, as
     * predict.loess) */
    double xmin = x[1], xmax = x[1];
    for (int i = 2; i <= n; i++) xmin = fmin(xmin, x[i]), xmax = fmax(xmax, x[i]);
    for (int o = 0; o < nout; o++)
        fit[o] = xs[o] >= xmin && xs[o] <= xmax ? kd_eval(&t, gv, gs, xs[o]) : NAN;

    if (se) {
        /* trace of the interpolated operator (ehg139 with trl != 0): each
         * vertex's share of each nearby fitted value */
        for (int l = 1; l <= nv; l++) {
            const double *rv = lv + (size_t)l * (n + 1), *rs = ls + (size_t)l * (n + 1);
            int nl = kd_leaves(&t, t.v[l], leaf, ncmax);
            for (int e = 0; e < nl; e++)
                for (int ii = t.lo[leaf[e]]; ii <= t.hi[leaf[e]]; ii++) {
                    int i = pi[ii];
                    if (rv[i] == 0 && rs[i] == 0) continue; /* not a neighbour */
                    double p0, p1, q0, q1;
                    int j = kd_weights(&t, x[i], &p0, &p1, &q0, &q1);
                    if (t.c1[j] == l) diag[i] += p0 * rv[i] + q0 * rs[i];
                    else if (t.c2[j] == l) diag[i] += p1 * rv[i] + q1 * rs[i];
                }
        }
        double trl = 0;
        for (int i = n; i >= 1; i--) trl = diag[i] + trl;
        double one_delta, two_delta;
        lowesa(trl, n, 1, k, &one_delta, &two_delta);
        /* residual scale from the interpolated fitted values */
        double rss = 0;
        for (int i = 1; i <= n; i++) {
            double r = y[i] - kd_eval(&t, gv, gs, x[i]);
            rss += rw[i] * r * r;
        }
        double s = sqrt(rss / one_delta);
        /* se.fit = s * sqrt(sum_j L[m, j]^2 / w[j]) with L interpolated from
         * the vertex operator rows (loess_ise) */
        for (int o = 0; o < nout; o++) {
            if (!(xs[o] >= xmin && xs[o] <= xmax)) {
                se[o] = NAN;
                continue;
            }
            double p0, p1, q0, q1;
            int j = kd_weights(&t, xs[o], &p0, &p1, &q0, &q1);
            const double *v0 = lv + (size_t)t.c1[j] * (n + 1), *s0 = ls + (size_t)t.c1[j] * (n + 1);
            const double *v1 = lv + (size_t)t.c2[j] * (n + 1), *s1 = ls + (size_t)t.c2[j] * (n + 1);
            double sum = 0;
            for (int i = 1; i <= n; i++) {
                double li = p0 * v0[i] + p1 * v1[i] + q0 * s0[i] + q1 * s1[i];
                sum += li * li / rw[i];
            }
            se[o] = s * sqrt(sum);
        }
        if (df_out) *df_out = one_delta * one_delta / two_delta;
    }
    rc = 0;
done:
    free(x), free(y), free(rw), free(dist), free(pi), free(psi);
    free(t.v), free(t.a), free(t.xi), free(t.lo), free(t.hi), free(t.c1), free(t.c2);
    free(gv), free(gs), free(lv), free(ls), free(diag), free(row), free(leaf);
    return rc;
}
