/* SPDX-License-Identifier: MIT */
#include "position/position.h"
#include "runtime/rng.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int identity_compute(cy_ldata *d, const cy_pos_params *pp, char *err, size_t errsz) { return 0; }

const cy_position CY_POS_IDENTITY = { "identity", NULL, identity_compute };

/* ------------------------------------------------------------------------ */
/* position_stack (ggplot2's PositionStack, collide() and pos_stack())       */
/* ------------------------------------------------------------------------ */

/* qsort has no context argument: sort (row, key) records instead. */
typedef struct {
    int row;
    double xmin;
    int group;
} stack_rec;

/* collide(): by xmin, then -group (legend order on top) ... */
static int cmp_rec(const void *a, const void *b)
{
    const stack_rec *p = a, *q = b;
    if (p->xmin != q->xmin) return p->xmin < q->xmin ? -1 : 1;
    if (p->group != q->group) return p->group > q->group ? -1 : 1;
    return p->row - q->row;
}

/* ... or by group with reverse = TRUE */
static int cmp_rec_rev(const void *a, const void *b)
{
    const stack_rec *p = a, *q = b;
    if (p->xmin != q->xmin) return p->xmin < q->xmin ? -1 : 1;
    if (p->group != q->group) return p->group < q->group ? -1 : 1;
    return p->row - q->row;
}

/* pos_stack() on the rows listed in `rows` (all with the same sign), one
 * stack per xmin: heights c(0, cumsum(y)), divided by the total with
 * fill, and y = (1 - vjust) * ymin + vjust * ymax. */
static void stack_rows(const int *rows, int m, const double *xmin, const int *group, const double *h,
                       double *ymin, double *ymax, double *y, double vjust, int fill, int reverse)
{
    stack_rec *r = malloc((size_t)(m > 0 ? m : 1) * sizeof *r);
    if (!r) return;
    for (int i = 0; i < m; i++) {
        r[i].row = rows[i];
        r[i].xmin = xmin[rows[i]];
        r[i].group = group ? group[rows[i]] : 0;
    }
    qsort(r, (size_t)m, sizeof *r, reverse ? cmp_rec_rev : cmp_rec);
    for (int i = 0; i < m;) {
        int j = i;
        double total = 0;
        while (j < m && r[j].xmin == r[i].xmin) {
            double hh = h[r[j].row];
            total += hh == hh ? hh : 0; /* NA height -> 0 */
            j++;
        }
        double scale = fill ? 1 / fabs(total) : 1, run = 0;
        for (int k = i; k < j; k++) {
            int row = r[k].row;
            double hh = h[row] == h[row] ? h[row] : 0;
            double a = run * scale, b = (run + hh) * scale;
            ymin[row] = fmin(a, b);
            ymax[row] = fmax(a, b);
            y[row] = (1 - vjust) * ymin[row] + vjust * ymax[row];
            run += hh;
        }
        i = j;
    }
    free(r);
}

static int stack_compute(cy_ldata *d, const cy_pos_params *pp, char *err, size_t errsz)
{
    const double *y0 = cy_ldata_num(d, CY_A_Y);
    const double *ymax0 = cy_ldata_num(d, CY_A_YMAX);
    if (!y0 && !ymax0) return 0; /* nothing to stack (ggplot warns) */
    int n = d->n;
    double *h = malloc((size_t)(n > 0 ? n : 1) * sizeof *h);
    double *xm = malloc((size_t)(n > 0 ? n : 1) * sizeof *xm);
    int *pos = malloc((size_t)(n > 0 ? n : 1) * sizeof *pos);
    int *neg = malloc((size_t)(n > 0 ? n : 1) * sizeof *neg);
    if (!h || !xm || !pos || !neg) goto oom;

    /* stacking variable: ymax (0 replaced by ymin) when present, else y */
    const double *ymin0 = cy_ldata_num(d, CY_A_YMIN);
    const double *x = cy_ldata_num(d, CY_A_X);
    const double *xmin = cy_ldata_num(d, CY_A_XMIN);
    int np = 0, nn = 0;
    for (int i = 0; i < n; i++) {
        double v = ymax0 ? (ymax0[i] == 0 && ymin0 ? ymin0[i] : ymax0[i]) : y0[i];
        /* pos_stack stacks df$y (the height); y falls back to ymax */
        h[i] = y0 ? y0[i] : v;
        xm[i] = xmin ? xmin[i] : (x ? x[i] : 0);
        if (v == v && v < 0) neg[nn++] = i;
        else pos[np++] = i;
    }
    double *ymin = cy_ldata_set_num(d, CY_A_YMIN);
    double *ymax = cy_ldata_set_num(d, CY_A_YMAX);
    double *y = y0 ? (double *)y0 : cy_ldata_set_num(d, CY_A_Y);
    if (!ymin || !ymax || !y) goto oom;
    double vjust = pp->vjust == pp->vjust ? pp->vjust : 1;
    int fill = pp->fill;
    stack_rows(neg, nn, xm, d->group, h, ymin, ymax, y, vjust, fill, pp->reverse);
    stack_rows(pos, np, xm, d->group, h, ymin, ymax, y, vjust, fill, pp->reverse);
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

static void fill_setup(cy_ldata *const *panels, int np, cy_pos_params *pp) { pp->fill = 1; }

const cy_position CY_POS_STACK = { "stack", NULL, stack_compute };
const cy_position CY_POS_FILL = { "fill", fill_setup, stack_compute };

/* ------------------------------------------------------------------------ */
/* position_nudge and position_jitter                                        */
/* ------------------------------------------------------------------------ */

/* Adds dx to every x-like and dy to every y-like numeric aesthetic of row i
 * (ggplot2's transform_position()). */
static void shift_row(cy_ldata *d, int i, double dx, double dy)
{
    for (int a = 0; a < CY_A_COUNT; a++) {
        double *v = cy_ldata_num(d, (cy_aes_id)a);
        if (!v) continue;
        if (dx != 0 && cy_aes_is_x((cy_aes_id)a)) v[i] += dx;
        if (dy != 0 && cy_aes_is_y((cy_aes_id)a)) v[i] += dy;
    }
}

static int nudge_compute(cy_ldata *d, const cy_pos_params *pp, char *err, size_t errsz)
{
    double dx = pp->x == pp->x ? pp->x : 0, dy = pp->y == pp->y ? pp->y : 0;
    for (int i = 0; i < d->n; i++) shift_row(d, i, dx, dy);
    return 0;
}

const cy_position CY_POS_NUDGE = { "nudge", NULL, nudge_compute };

static int cmp_dpos(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

/* resolution(v, zero = FALSE, discrete = TRUE) over the aesthetic in all panels */
static double panels_resolution(cy_ldata *const *panels, int np, cy_aes_id a)
{
    int total = 0;
    for (int p = 0; p < np; p++) {
        if (panels[p]->aes[a].mapped_discrete) return 1;
        if (cy_ldata_num(panels[p], a)) total += panels[p]->n;
    }
    if (total < 2) return 1;
    double *u = malloc((size_t)total * sizeof *u);
    if (!u) return 1;
    int m = 0;
    for (int p = 0; p < np; p++) {
        const double *v = cy_ldata_num(panels[p], a);
        for (int i = 0; v && i < panels[p]->n; i++)
            if (isfinite(v[i])) u[m++] = v[i];
    }
    qsort(u, (size_t)m, sizeof *u, cmp_dpos);
    double r = INFINITY;
    for (int i = 1; i < m; i++)
        if (u[i] > u[i - 1] && u[i] - u[i - 1] < r) r = u[i] - u[i - 1];
    free(u);
    return isfinite(r) ? r : 1;
}

/* All the work happens here, on every panel at once (ggplot2 jitters in
 * compute_layer): width / height default to 0.4 * resolution; with the
 * seed, x offsets are runif(n, -width, width) and then the y offsets,
 * from R's Mersenne Twister. */
static void jitter_setup(cy_ldata *const *panels, int np, cy_pos_params *pp)
{
    double w = pp->width == pp->width ? pp->width : 0.4 * panels_resolution(panels, np, CY_A_X);
    double h = pp->height == pp->height ? pp->height : 0.4 * panels_resolution(panels, np, CY_A_Y);
    int n = 0;
    for (int p = 0; p < np; p++) n += panels[p]->n;
    double *dx = calloc((size_t)(n > 0 ? n : 1), sizeof *dx), *dy = calloc((size_t)(n > 0 ? n : 1), sizeof *dy);
    if (!dx || !dy) {
        free(dx);
        free(dy);
        return;
    }
    cy_rng rng;
    cy_rng_seed(&rng, pp->seed == pp->seed ? (unsigned)(long long)pp->seed : CY_DEFAULT_SEED);
    if (w > 0)
        for (int i = 0; i < n; i++) dx[i] = -w + 2 * w * cy_rng_unif(&rng);
    if (h > 0)
        for (int i = 0; i < n; i++) dy[i] = -h + 2 * h * cy_rng_unif(&rng);
    for (int p = 0, k = 0; p < np; p++)
        for (int i = 0; i < panels[p]->n; i++, k++) shift_row(panels[p], i, dx[k], dy[k]);
    free(dx);
    free(dy);
}

static int jitter_compute(cy_ldata *d, const cy_pos_params *pp, char *err, size_t errsz) { return 0; }

const cy_position CY_POS_JITTER = { "jitter", jitter_setup, jitter_compute };


/* ------------------------------------------------------------------------ */
/* position_dodge / position_dodge2 (ggplot2's collide_setup(), collide(),   */
/* pos_dodge(), collide2(), pos_dodge2() and find_x_overlaps())              */
/* ------------------------------------------------------------------------ */

typedef struct {
    int row;
    double key;
    int group;
} dodge_rec;

static int cmp_dodge(const void *a, const void *b)
{
    const dodge_rec *p = a, *q = b;
    if (p->key != q->key) return p->key < q->key ? -1 : 1;
    if (p->group != q->group) return p->group < q->group ? -1 : 1;
    return p->row - q->row;
}

static int cmp_dodge_rev(const void *a, const void *b)
{
    const dodge_rec *p = a, *q = b;
    if (p->key != q->key) return p->key < q->key ? -1 : 1;
    if (p->group != q->group) return p->group > q->group ? -1 : 1;
    return p->row - q->row;
}

/* Rows sorted by `key` then group (descending when reversed); NaN keys last. */
static dodge_rec *sorted_rows(const cy_ldata *d, const double *key, int reverse)
{
    dodge_rec *r = malloc((size_t)(d->n > 0 ? d->n : 1) * sizeof *r);
    if (!r) return NULL;
    for (int i = 0; i < d->n; i++) {
        r[i].row = i;
        r[i].key = key[i] == key[i] ? key[i] : INFINITY;
        r[i].group = d->group ? d->group[i] : 0;
    }
    qsort(r, (size_t)d->n, sizeof *r, reverse ? cmp_dodge_rev : cmp_dodge);
    return r;
}

/* x from xmin/xmax when absent; then collide_setup(): xmin/xmax from the
 * width parameter, or else from x, with the dodge width taken from the
 * data (the first non-NA xmax - xmin). */
static int dodge_setup(cy_ldata *d, const cy_pos_params *pp, double *width, const char *fn, char *err,
                       size_t errsz)
{
    double *xmin = cy_ldata_num(d, CY_A_XMIN), *xmax = cy_ldata_num(d, CY_A_XMAX);
    double *x = cy_ldata_num(d, CY_A_X);
    if (!x && xmin && xmax) {
        if (!(x = cy_ldata_set_num(d, CY_A_X))) goto oom;
        for (int i = 0; i < d->n; i++) x[i] = (xmin[i] + xmax[i]) / 2;
    }
    if (!x) {
        snprintf(err, errsz, "%s() requires an x aesthetic (or xmin and xmax)", fn);
        return -1;
    }
    if (!cy_ldata_has(d, CY_A_Y) && !cy_ldata_has(d, CY_A_YMAX)) {
        snprintf(err, errsz, "%s(): neither y nor ymax defined", fn);
        return -1;
    }
    double w = pp->width;
    if (!(xmin && xmax)) {
        if (!(xmin = cy_ldata_set_num(d, CY_A_XMIN)) || !(xmax = cy_ldata_set_num(d, CY_A_XMAX)))
            goto oom;
        double h = w == w ? w / 2 : 0;
        for (int i = 0; i < d->n; i++) xmin[i] = x[i] - h, xmax[i] = x[i] + h;
    }
    for (int i = 0; i < d->n && w != w; i++) w = xmax[i] - xmin[i];
    *width = w;
    return 0;
oom:
    snprintf(err, errsz, "out of memory in %s()", fn);
    return -1;
}

/* preserve = "single": the most rows (count_groups = 0) or the most
 * groups (count_groups = 1) at one xmin, over all panels. */
static void preserve_n(cy_ldata *const *panels, int np, cy_pos_params *pp, int count_groups)
{
    pp->n = 0;
    if (!pp->preserve_single) return;
    for (int p = 0; p < np; p++) {
        const cy_ldata *d = panels[p];
        const double *key = cy_ldata_num(d, CY_A_XMIN);
        if (!key) key = cy_ldata_num(d, CY_A_X);
        if (!key || d->n == 0) continue;
        dodge_rec *r = sorted_rows(d, key, 0);
        if (!r) continue;
        for (int i = 0; i < d->n;) {
            int j = i, c = 0;
            for (; j < d->n && r[j].key == r[i].key; j++)
                if (!count_groups || j == i || r[j].group != r[j - 1].group) c++;
            if (c > pp->n) pp->n = c;
            i = j;
        }
        free(r);
    }
}

static void dodge_setup_params(cy_ldata *const *panels, int np, cy_pos_params *pp)
{
    preserve_n(panels, np, pp, 0); /* ggplot2: max(table(xmin)) */
}

static int dodge_compute(cy_ldata *d, const cy_pos_params *pp, char *err, size_t errsz)
{
    if (d->n == 0) return 0;
    double width;
    if (dodge_setup(d, pp, &width, "position_dodge", err, errsz)) return -1;
    double *x = cy_ldata_num(d, CY_A_X);
    double *xmin = cy_ldata_num(d, CY_A_XMIN), *xmax = cy_ldata_num(d, CY_A_XMAX);
    dodge_rec *r = sorted_rows(d, xmin, pp->reverse);
    if (!r) {
        snprintf(err, errsz, "out of memory in position_dodge()");
        return -1;
    }
    for (int i = 0; i < d->n;) { /* one slice per distinct xmin */
        int j = i, ng = 0;
        double dw = 0;
        for (; j < d->n && r[j].key == r[i].key; j++) {
            if (j == i || r[j].group != r[j - 1].group) ng++;
            double wj = xmax[r[j].row] - xmin[r[j].row];
            if (wj > dw) dw = wj;
        }
        int n = pp->preserve_single && pp->n > 0 ? pp->n : ng;
        if (isfinite(r[i].key) && n > 1) {
            int gi = 0;
            for (int k = i; k < j; k++) {
                if (k == i || r[k].group != r[k - 1].group) gi++;
                int row = r[k].row;
                x[row] += width * ((gi - 0.5) / n - 0.5);
                xmin[row] = x[row] - dw / n / 2;
                xmax[row] = x[row] + dw / n / 2;
            }
        }
        i = j;
    }
    free(r);
    return 0;
}

const cy_position CY_POS_DODGE = { "dodge", dodge_setup_params, dodge_compute };

static void dodge2_setup_params(cy_ldata *const *panels, int np, cy_pos_params *pp)
{
    preserve_n(panels, np, pp, 1); /* ggplot2: unique (group, xmin) per xmin */
}

static int dodge2_compute(cy_ldata *d, const cy_pos_params *pp, char *err, size_t errsz)
{
    int n = d->n;
    if (n == 0) return 0;
    double width;
    if (dodge_setup(d, pp, &width, "position_dodge2", err, errsz)) return -1;
    double *x = cy_ldata_num(d, CY_A_X);
    double *xmin = cy_ldata_num(d, CY_A_XMIN), *xmax = cy_ldata_num(d, CY_A_XMAX);
    size_t nz = (size_t)n + 1;
    dodge_rec *r = sorted_rows(d, x, pp->reverse);
    int *xid = malloc(nz * sizeof *xid), *cnt = calloc(nz, sizeof *cnt);
    double *st = malloc(nz * sizeof *st), *en = malloc(nz * sizeof *en), *nw = malloc(nz * sizeof *nw);
    double *gsize = calloc(nz, sizeof *gsize), *gstart = malloc(nz * sizeof *gstart);
    int rc = 0;
    if (!r || !xid || !cnt || !st || !en || !nw || !gsize || !gstart) {
        snprintf(err, errsz, "out of memory in position_dodge2()");
        rc = -1;
        goto done;
    }

    /* find_x_overlaps() over the rows sorted by x and group */
    for (int k = 0; k < n; k++) st[k] = xmin[r[k].row], en[k] = xmax[r[k].row];
    for (int k = 1; k < n; k++) { /* vec_fill_missing("downup") */
        if (st[k] != st[k]) st[k] = st[k - 1];
        if (en[k] != en[k]) en[k] = en[k - 1];
    }
    for (int k = n - 2; k >= 0; k--) {
        if (st[k] != st[k]) st[k] = st[k + 1];
        if (en[k] != en[k]) en[k] = en[k + 1];
    }
    {
        int ov = 0, first = 0, maxid = 0;
        double prev_end = en[0]; /* cummax(c(end[1], end[-n])) */
        for (int k = 0; k < n; k++) {
            if (k > 0 && en[k - 1] > prev_end) prev_end = en[k - 1];
            int row = r[k].row;
            int nonzero = xmax[row] != xmin[row];
            ov += st[k] > prev_end || (st[k] == prev_end && nonzero);
            if (k == 0) first = ov;
            xid[k] = ov - first + 1;
            if (xid[k] > maxid) maxid = xid[k];
        }
        for (int k = 0; k < n; k++) { /* missing ranges get their own id */
            int row = r[k].row;
            if (xmin[row] != xmin[row] || xmax[row] != xmax[row]) xid[k] = ++maxid;
        }
    }
    int dup = 0;
    for (int k = 0; k < n; k++)
        if (++cnt[xid[k]] > 1) dup = 1;
    if (!dup) goto done; /* no elements share a position: unchanged */

    int single = pp->preserve_single && pp->n > 0;
    for (int k = 0; k < n + 1; k++) gstart[k] = INFINITY;
    for (int k = 0; k < n; k++) {
        int row = r[k].row;
        nw[k] = (xmax[row] - xmin[row]) / (single ? pp->n : cnt[xid[k]]);
        gsize[xid[k]] += nw[k];
        if (xmin[row] < gstart[xid[k]]) gstart[xid[k]] = xmin[row];
    }
    if (single) /* positions with fewer than n elements are centred */
        for (int k = 0; k < n; k++) {
            int row = r[k].row;
            if (cnt[xid[k]] > 0) {
                gstart[xid[k]] += (xmax[row] - xmin[row] - gsize[xid[k]]) / 2;
                cnt[xid[k]] = 0;
            }
        }
    double padding = pp->padding == pp->padding ? pp->padding : 0.1;
    for (int k = 0; k < n; k++) { /* place side by side, then shrink */
        int row = r[k].row;
        double a = gstart[xid[k]];
        gstart[xid[k]] = a + nw[k];
        x[row] = a + nw[k] / 2;
        double pw = nw[k] * (1 - padding);
        xmin[row] = x[row] - pw / 2;
        xmax[row] = x[row] + pw / 2;
    }
done:
    free(r);
    free(xid);
    free(cnt);
    free(st);
    free(en);
    free(nw);
    free(gsize);
    free(gstart);
    return rc;
}

const cy_position CY_POS_DODGE2 = { "dodge2", dodge2_setup_params, dodge2_compute };

/* ------------------------------------------------------------------------ */
/* Lookup and parameter specs                                                */
/* ------------------------------------------------------------------------ */

const cy_position *cy_position_find(const char *name)
{
    const cy_position *all[] = { &CY_POS_IDENTITY, &CY_POS_STACK, &CY_POS_DODGE, &CY_POS_DODGE2,
                                  &CY_POS_FILL, &CY_POS_NUDGE, &CY_POS_JITTER };
    for (size_t i = 0; i < sizeof all / sizeof *all; i++)
        if (name && strcmp(name, all[i]->name) == 0) return all[i];
    return NULL;
}

cy_pos_params cy_pos_params_default(void)
{
    cy_pos_params p;
    memset(&p, 0, sizeof p);
    p.width = p.height = p.padding = p.vjust = p.x = p.y = p.seed = NAN;
    return p;
}

/* The arguments each position accepts (ggplot2's). */
static const char *accepted(const cy_position *pos)
{
    if (pos == &CY_POS_DODGE) return ",width,preserve,reverse,";
    if (pos == &CY_POS_DODGE2) return ",width,preserve,padding,reverse,";
    if (pos == &CY_POS_STACK || pos == &CY_POS_FILL) return ",vjust,reverse,";
    if (pos == &CY_POS_NUDGE) return ",x,y,";
    if (pos == &CY_POS_JITTER) return ",width,height,seed,";
    return ",";
}

/* Copies s[0..len) into buf (cap bytes) without surrounding spaces. */
static int token(char *buf, size_t cap, const char *s, size_t len)
{
    while (len > 0 && *s == ' ') s++, len--;
    while (len > 0 && s[len - 1] == ' ') len--;
    if (len == 0 || len >= cap) return -1;
    memcpy(buf, s, len);
    buf[len] = '\0';
    return 0;
}

const cy_position *cy_position_parse(const char *spec, cy_pos_params *pp, char *err, size_t errsz)
{
    *pp = cy_pos_params_default();
    char name[32];
    const char *open = strchr(spec, '(');
    if (token(name, sizeof name, spec, open ? (size_t)(open - spec) : strlen(spec))) goto bad;
    const cy_position *pos = cy_position_find(name);
    if (!pos) {
        snprintf(err, errsz, ".position: unknown position \"%s\"", name);
        return NULL;
    }
    if (!open) return pos;
    const char *close = strchr(open, ')');
    if (!close || close[1 + strspn(close + 1, " ")] != '\0') goto bad;
    for (const char *s = open + 1; s < close;) {
        const char *comma = memchr(s, ',', (size_t)(close - s));
        const char *end = comma ? comma : close;
        const char *eq = memchr(s, '=', (size_t)(end - s));
        char key[24], val[64], probe[32];
        if (!eq || token(key, sizeof key, s, (size_t)(eq - s)) ||
            token(val, sizeof val, eq + 1, (size_t)(end - eq - 1)))
            goto bad;
        s = comma ? comma + 1 : close;
        snprintf(probe, sizeof probe, ",%s,", key);
        if (!strstr(accepted(pos), probe)) {
            snprintf(err, errsz, "position_%s() has no argument \"%s\"", name, key);
            return NULL;
        }
        if (strcmp(key, "preserve") == 0) {
            if (strcmp(val, "single") != 0 && strcmp(val, "total") != 0) {
                snprintf(err, errsz, "position_%s(): preserve must be \"total\" or \"single\"", name);
                return NULL;
            }
            pp->preserve_single = strcmp(val, "single") == 0;
            continue;
        }
        char *num_end;
        double v = strtod(val, &num_end);
        if (*num_end != '\0') {
            snprintf(err, errsz, "position_%s(): %s must be a number", name, key);
            return NULL;
        }
        if (strcmp(key, "width") == 0) pp->width = v;
        else if (strcmp(key, "height") == 0) pp->height = v;
        else if (strcmp(key, "padding") == 0) pp->padding = v;
        else if (strcmp(key, "vjust") == 0) pp->vjust = v;
        else if (strcmp(key, "x") == 0) pp->x = v;
        else if (strcmp(key, "y") == 0) pp->y = v;
        else if (strcmp(key, "seed") == 0) pp->seed = v;
        else if (strcmp(key, "reverse") == 0) pp->reverse = v != 0;
    }
    return pos;
bad:
    snprintf(err, errsz, ".position: invalid position \"%s\"", spec);
    return NULL;
}

/* Appends ",key=value" (no comma after the opening parenthesis). */
static void spec_add(char *buf, size_t cap, const char *key, const char *val)
{
    size_t len = strlen(buf);
    if (len + 1 < cap) snprintf(buf + len, cap - len, "%s%s=%s", buf[len - 1] == '(' ? "" : ",", key, val);
}

static void spec_num(char *buf, size_t cap, const char *key, double v)
{
    if (v != v) return;
    char t[40];
    for (int prec = 1; prec <= 17; prec++) { /* shortest text that reads back exactly */
        snprintf(t, sizeof t, "%.*g", prec, v);
        if (strtod(t, NULL) == v) break;
    }
    spec_add(buf, cap, key, t);
}

/* Public builder behind position_dodge() & co: returns "name(key=value,...)".
 * The text lives in a small per-thread ring of buffers; the layer function
 * that receives it copies it. */
const char *cy_position_(const char *name, CyPositionArgs a)
{
    static CY_THREAD_LOCAL char ring[8][200];
    static CY_THREAD_LOCAL int next;
    char *buf = ring[next];
    size_t cap = sizeof ring[0];
    next = (next + 1) % 8;
    snprintf(buf, cap, "%s(", name);
    spec_num(buf, cap, "width", a.width);
    spec_num(buf, cap, "height", a.height);
    spec_num(buf, cap, "padding", a.padding);
    spec_num(buf, cap, "vjust", a.vjust);
    spec_num(buf, cap, "x", a.x);
    spec_num(buf, cap, "y", a.y);
    spec_num(buf, cap, "seed", a.seed);
    if (a.preserve) spec_add(buf, cap, "preserve", a.preserve);
    if (a.reverse) spec_add(buf, cap, "reverse", "1");
    size_t len = strlen(buf);
    if (len + 1 < cap) buf[len] = ')', buf[len + 1] = '\0';
    return buf;
}
