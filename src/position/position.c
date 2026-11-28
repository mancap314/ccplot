/* SPDX-License-Identifier: MIT */
#include "position/position.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int identity_compute(cc_ldata *d, const cc_layer *l, char *err, size_t errsz) { return 0; }

const cc_position CC_POS_IDENTITY = { "identity", identity_compute };

/* ------------------------------------------------------------------------ */
/* position_stack (ggplot2's PositionStack, collide() and pos_stack())       */
/* ------------------------------------------------------------------------ */

/* qsort has no context argument: sort (row, key) records instead. */
typedef struct {
    int row;
    double xmin;
    int group;
} stack_rec;

static int cmp_rec(const void *a, const void *b)
{
    const stack_rec *p = a, *q = b;
    if (p->xmin != q->xmin) return p->xmin < q->xmin ? -1 : 1;
    if (p->group != q->group) return p->group > q->group ? -1 : 1; /* -group */
    return p->row - q->row;
}

/* Stacks the rows listed in `rows` (all with the same sign). */
static void stack_rows(const int *rows, int m, const double *xmin, const int *group,
                       const double *h, double *ymin, double *ymax, double *y)
{
    stack_rec *r = malloc((size_t)(m > 0 ? m : 1) * sizeof *r);
    if (!r) return;
    for (int i = 0; i < m; i++) {
        r[i].row = rows[i];
        r[i].xmin = xmin[rows[i]];
        r[i].group = group ? group[rows[i]] : 0;
    }
    qsort(r, (size_t)m, sizeof *r, cmp_rec);
    for (int i = 0; i < m;) {
        int j = i;
        double total = 0; /* heights = c(0, cumsum(y)) per xmin */
        while (j < m && r[j].xmin == r[i].xmin) {
            int row = r[j].row;
            double hh = h[row] == h[row] ? h[row] : 0; /* NA height -> 0 */
            double a = total, b = total + hh;
            ymin[row] = fmin(a, b);
            ymax[row] = fmax(a, b);
            y[row] = ymax[row]; /* vjust = 1 */
            total = b;
            j++;
        }
        i = j;
    }
    free(r);
}

static int stack_compute(cc_ldata *d, const cc_layer *l, char *err, size_t errsz)
{
    const double *y0 = cc_ldata_num(d, CC_A_Y);
    const double *ymax0 = cc_ldata_num(d, CC_A_YMAX);
    if (!y0 && !ymax0) return 0; /* nothing to stack (ggplot warns) */
    int n = d->n;
    double *h = malloc((size_t)(n > 0 ? n : 1) * sizeof *h);
    double *xm = malloc((size_t)(n > 0 ? n : 1) * sizeof *xm);
    int *pos = malloc((size_t)(n > 0 ? n : 1) * sizeof *pos);
    int *neg = malloc((size_t)(n > 0 ? n : 1) * sizeof *neg);
    if (!h || !xm || !pos || !neg) goto oom;

    /* stacking variable: ymax (0 replaced by ymin) when present, else y */
    const double *ymin0 = cc_ldata_num(d, CC_A_YMIN);
    const double *x = cc_ldata_num(d, CC_A_X);
    const double *xmin = cc_ldata_num(d, CC_A_XMIN);
    int np = 0, nn = 0;
    for (int i = 0; i < n; i++) {
        double v = ymax0 ? (ymax0[i] == 0 && ymin0 ? ymin0[i] : ymax0[i]) : y0[i];
        /* pos_stack stacks df$y (the height); y falls back to ymax */
        h[i] = y0 ? y0[i] : v;
        xm[i] = xmin ? xmin[i] : (x ? x[i] : 0);
        if (v == v && v < 0) neg[nn++] = i;
        else pos[np++] = i;
    }
    double *ymin = cc_ldata_set_num(d, CC_A_YMIN);
    double *ymax = cc_ldata_set_num(d, CC_A_YMAX);
    double *y = y0 ? (double *)y0 : cc_ldata_set_num(d, CC_A_Y);
    if (!ymin || !ymax || !y) goto oom;
    stack_rows(neg, nn, xm, d->group, h, ymin, ymax, y);
    stack_rows(pos, np, xm, d->group, h, ymin, ymax, y);
    free(h);
    free(xm);
    free(pos);
    free(neg);
    return 0;
oom:
    free(h);
    free(xm);
    free(pos);
    free(neg);
    snprintf(err, errsz, "out of memory in position_stack");
    return -1;
}

const cc_position CC_POS_STACK = { "stack", stack_compute };

const cc_position *cc_position_find(const char *name)
{
    if (name && strcmp(name, "identity") == 0) return &CC_POS_IDENTITY;
    if (name && strcmp(name, "stack") == 0) return &CC_POS_STACK;
    return NULL;
}
