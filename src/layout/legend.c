/* SPDX-License-Identifier: MIT */
#include "layout/legend.h"
#include "scale/labels.h"
#include "scale/breaks.h"
#include "scale/palettes.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* Building                                                                  */
/* ------------------------------------------------------------------------ */

/* Does layer i take part in a legend for aesthetic a? */
static int layer_shows(const cy_plot_impl *p, const cy_built *b, int i, cy_aes_id a)
{
    int sl = p->layers[i].params.show_legend;
    if (sl == 0) return 0;
    if (sl == 1) return 1;
    /* ggplot2's matched_aes(): mapped, and an aesthetic of the geom */
    unsigned used = p->layers[i].geom->aes_used;
    return cy_built_layer_has(b, i, a) && (used & CY_AES_BIT(a));
}

/* after_scale() colour / fill in a key, as ggplot2 applies it to key data. */
static void key_after_scale(const cy_plot_impl *p, int i, cy_key_data *k)
{
    const cy_layer *l = &p->layers[i];
    CyAes m = cy_aes_merge(&p->mapping, &l->mapping, l->params.inherit_aes);
    cy_key_data src = *k;
    char e[160];
    for (int t = 0; t < 2; t++) {
        cy_aes_id a = t == 0 ? CY_A_COLOUR : CY_A_FILL;
        cy_stage st;
        if (cy_stage_parse(cy_aes_get(&m, a), &st, e, sizeof e) || st.kind != CY_STAGE_AFTER_SCALE) continue;
        cy_rgba c = st.src == CY_A_COLOUR ? src.colour : src.fill;
        if (st.alpha == st.alpha) c = cy_with_alpha(c, st.alpha);
        if (a == CY_A_COLOUR) k->colour = c;
        else k->fill = c;
    }
}

/* Visual value of one legend entry, as cy_scale_map() would map it. */
static void entry_value(cy_legend *lg, int k, cy_aes_id a, const cy_scale *s, int idx, double v)
{
    cy_np_val e;
    if (s->opts && s->opts->np_kind == CY_NP_IDENTITY) { /* the level is the value */
        if (s->kind == CY_SCALE_DISC) {
            cy_np_parse(a, idx >= 0 && idx < s->nlevels ? s->levels[idx] : NULL, &e);
        } else {
            memset(&e, 0, sizeof e);
            e.num = v;
        }
    } else {
        e = s->kind == CY_SCALE_DISC ? cy_scale_value_disc(s, idx)
                                     : cy_scale_value_num(s, v);
    }
    switch (a) {
    case CY_A_COLOUR: lg->colour[k] = e.col; break;
    case CY_A_FILL: lg->fill[k] = e.col; break;
    case CY_A_SIZE: lg->size[k] = e.num; break;
    case CY_A_ALPHA: lg->alpha[k] = e.num; break;
    case CY_A_SHAPE: lg->shape[k] = e.num; break;
    case CY_A_LINETYPE: lg->linetype[k] = e.lt; break;
    case CY_A_LINEWIDTH: lg->linewidth[k] = e.num; break;
    default: break;
    }
}

/* Breaks of a continuous non-position scale: extended breaks on its range,
 * censored to it, labelled like the axes. */
static int cont_breaks(const cy_scale *s, double *pos, char (*lab)[CY_LABEL_MAX], int max)
{
    const cy_scale_opts *o = s->opts;
    if (o && o->nbreaks < 0) return 0;
    double raw[CY_MAX_BREAKS];
    int n, m = 0, idx[CY_MAX_BREAKS];
    if (o && o->nbreaks > 0) {
        n = o->nbreaks < CY_MAX_BREAKS ? o->nbreaks : CY_MAX_BREAKS;
        memcpy(raw, o->breaks, (size_t)n * sizeof *raw);
    } else {
        n = cy_extended_breaks(s->range[0], s->range[1], 5, raw, CY_MAX_BREAKS);
    }
    double eps = 1e-10 * (s->range[1] - s->range[0]);
    for (int i = 0; i < n && m < max; i++)
        if (raw[i] >= s->range[0] - eps && raw[i] <= s->range[1] + eps) idx[m] = i, pos[m++] = raw[i];
    if (o && o->nlabels != 0) {
        for (int i = 0; i < m; i++)
            snprintf(lab[i], CY_LABEL_MAX, "%s", o->nlabels > 0 && idx[i] < o->nlabels ? o->labels[idx[i]] : "");
        return m;
    }
    if (o && o->label_fn.kind_) {
        cy_format_labels(&o->label_fn, pos, m, lab);
        return m;
    }
    char txt[CY_MAX_BREAKS][CY_NUMBUF];
    cy_format_numbers(pos, m, 7, txt);
    for (int i = 0; i < m; i++) { /* truncating copy (labels are short numbers) */
        size_t len = strlen(txt[i]);
        if (len >= CY_LABEL_MAX) len = CY_LABEL_MAX - 1;
        memcpy(lab[i], txt[i], len);
        lab[i][len] = '\0';
    }
    return m;
}

/* guide_*(reverse = TRUE): keys in reverse order; a colour bar upside
 * down */
static void reverse_keys(cy_legend *lg)
{
    for (int i = 0, j = lg->nkeys - 1; i < j; i++, j--) {
        char t[CY_LABEL_MAX];
        memcpy(t, lg->label[i], sizeof t);
        memcpy(lg->label[i], lg->label[j], sizeof t);
        memcpy(lg->label[j], t, sizeof t);
#define SWAP_(arr, T)                                                                              \
    do {                                                                                           \
        T tmp_ = lg->arr[i];                                                                       \
        lg->arr[i] = lg->arr[j];                                                                   \
        lg->arr[j] = tmp_;                                                                         \
    } while (0)
        SWAP_(level, int);
        SWAP_(colour, cy_rgba);
        SWAP_(fill, cy_rgba);
        SWAP_(size, double);
        SWAP_(alpha, double);
        SWAP_(shape, double);
        SWAP_(linewidth, double);
        SWAP_(linetype, const char *);
        SWAP_(bar_frac, double);
#undef SWAP_
    }
    if (lg->colourbar) {
        lg->reverse = 1;
        for (int j = 0; j < lg->nkeys; j++) lg->bar_frac[j] = 1 - lg->bar_frac[j];
    }
}

void cy_legends_order(cy_legend *lg, int n)
{
    /* insertion sort: stable; order 0 / NA count as 99 (ggplot2) */
    for (int i = 1; i < n; i++) {
        cy_legend t = lg[i];
        double ot = t.order > 0 ? t.order : 99;
        int j = i - 1;
        while (j >= 0 && (lg[j].order > 0 ? lg[j].order : 99) > ot) {
            lg[j + 1] = lg[j];
            j--;
        }
        lg[j + 1] = t;
    }
}

int cy_legends_build(const cy_plot_impl *p, const cy_built *b, cy_legend *out, int max)
{
    int n = 0;
    for (int k = 0; k < CY_NP_COUNT && n < max; k++) {
        const cy_scale *s = &b->np[k];
        cy_aes_id a = CY_NP_AES[k];
        if (s->kind == CY_SCALE_NONE) continue;
        const cy_scale_opts *o = s->opts;
        /* guides() wins over the scale's guide; identity scales have none
         * unless asked */
        const CyGuide *gd = p->guide_np[k].type_ ? &p->guide_np[k] : NULL;
        int want = gd ? (!strcmp(gd->type_, "none") ? -1 : !strcmp(gd->type_, "legend") ? 1 : 2)
                      : o ? o->guide : 0;
        if (want < 0 || (o && o->np_kind == CY_NP_IDENTITY && want == 0)) continue;
        int shown = 0;
        for (int i = 0; i < p->nlayers; i++) shown |= layer_shows(p, b, i, a);
        if (!shown) continue;
        cy_legend *lg = &out[n];
        memset(lg, 0, sizeof *lg);
        const char *title = gd && gd->title ? gd->title
                            : o && o->name  ? o->name
                            : p->aes_label[a] ? p->aes_label[a]
                                              : b->title[a];
        snprintf(lg->title, sizeof lg->title, "%s", title ? title : cy_aes_name(a));
        lg->has[k] = 1;
        lg->nrow = gd ? gd->nrow : NAN, lg->ncol = gd ? gd->ncol : NAN;
        lg->byrow = p->theme.legend_byrow;
        lg->order = gd ? gd->order : NAN;
        if (s->kind == CY_SCALE_DISC) {
            lg->discrete = 1;
            /* entries: the breaks (default: every level), labelled in order */
            int nk = 0;
            /* given breaks keep their order (intersect(breaks, limits)) */
            int nent = o && o->ndbreaks != 0 ? (o->ndbreaks > 0 ? o->ndbreaks : 0) : s->nlevels;
            for (int e = 0; e < nent && nk < CY_LEGEND_MAX_KEYS; e++) {
                int j = e;
                if (o && o->ndbreaks > 0) {
                    j = cy_scale_level_index(s, o->dbreaks[e]);
                    if (j < 0) continue;
                }
                const char *lab = s->levels[j];
                if (o && o->nlabels > 0) lab = nk < o->nlabels ? o->labels[nk] : "";
                else if (o && o->nlabels < 0) lab = "";
                snprintf(lg->label[nk], CY_LABEL_MAX, "%s", lab);
                lg->level[nk] = j;
                entry_value(lg, nk, a, s, j, 0);
                nk++;
            }
            lg->nkeys = nk;
            if (nk == 0) continue;
        } else if (o && o->np_kind == CY_NP_BINNED) {
            /* guide_coloursteps(even.steps = TRUE): labels at the inner
             * breaks, evenly spaced */
            int nb = cy_scale_nbins(s), m = 0;
            double pos[CY_MAX_BREAKS];
            for (int i = 0; i < s->nbins && m < CY_LEGEND_MAX_KEYS; i++)
                if (s->bins[i] > s->range[0] && s->bins[i] < s->range[1]) pos[m++] = s->bins[i];
            char txt[CY_MAX_BREAKS][CY_NUMBUF];
            cy_format_numbers(pos, m, 7, txt);
            char fmt[CY_LEGEND_MAX_KEYS][CY_LABEL_MAX];
            if (o->label_fn.kind_) {
                cy_format_labels(&o->label_fn, pos, m, fmt);
                for (int j = 0; j < m; j++) snprintf(txt[j], CY_NUMBUF, "%.*s", CY_NUMBUF - 1, fmt[j]);
            }
            for (int j = 0; j < m; j++) {
                const char *lab = o->nlabels > 0 ? (j < o->nlabels ? o->labels[j] : "") : o->nlabels < 0 ? "" : txt[j];
                snprintf(lg->label[j], CY_LABEL_MAX, "%.*s", CY_LABEL_MAX - 1, lab);
                lg->bar_frac[j] = nb > 0 ? (double)(j + 1) / nb : 0;
            }
            lg->nkeys = m;
            lg->colourbar = 1;
            lg->steps = nb;
            lg->bar_np = k;
        } else {
            double pos[CY_MAX_BREAKS];
            int m = cont_breaks(s, pos, lg->label, CY_LEGEND_MAX_KEYS);
            lg->nkeys = m;
            if ((a == CY_A_COLOUR || a == CY_A_FILL) && want != 1) {
                lg->colourbar = 1;
                lg->bar_np = k;
                for (int j = 0; j < m; j++) lg->bar_frac[j] = cy_rescale(pos[j], s->range[0], s->range[1]);
            } else {
                for (int j = 0; j < m; j++) entry_value(lg, j, a, s, 0, pos[j]);
            }
        }
        if (gd && gd->reverse) reverse_keys(lg);
        /* merge with an earlier key legend of the same title and labels */
        int merged = 0;
        for (int q = 0; q < n && !merged && !lg->colourbar; q++) {
            cy_legend *m = &out[q];
            if (m->colourbar || m->nkeys != lg->nkeys || strcmp(m->title, lg->title) != 0) continue;
            int same = 1;
            for (int j = 0; j < lg->nkeys && same; j++) same = strcmp(m->label[j], lg->label[j]) == 0;
            if (!same) continue;
            m->has[k] = 1;
            for (int j = 0; j < lg->nkeys; j++) entry_value(m, j, a, s, lg->level[j], 0);
            if (s->kind == CY_SCALE_CONT) /* continuous: values at the breaks */
                for (int j = 0; j < lg->nkeys; j++) {
                    m->size[j] = lg->size[j], m->alpha[j] = lg->alpha[j];
                    m->linewidth[j] = lg->linewidth[j];
                }
            merged = 1;
        }
        if (!merged) n++;
    }
    return n;
}

/* ------------------------------------------------------------------------ */
/* Keys                                                                      */
/* ------------------------------------------------------------------------ */

static cy_key_data key_for(const cy_legend *lg, const cy_layer *l, int j, const cy_theme *t)
{
    cy_key_data k = cy_geom_key_defaults(l, t);
    for (int q = 0; q < CY_NP_COUNT; q++) {
        if (!lg->has[q]) continue;
        switch (CY_NP_AES[q]) {
        case CY_A_COLOUR: k.colour = lg->colour[j]; break;
        case CY_A_FILL: k.fill = lg->fill[j]; break;
        case CY_A_SIZE: k.size = lg->size[j]; break;
        case CY_A_ALPHA: k.alpha = lg->alpha[j]; break;
        case CY_A_SHAPE: k.shape = lg->shape[j]; break;
        case CY_A_LINETYPE: k.linetype = lg->linetype[j]; break;
        case CY_A_LINEWIDTH: k.linewidth = lg->linewidth[j]; break;
        default: break;
        }
    }
    return k;
}

/* ggplot2 3.5's keep_key_data(): with show.legend NA, a layer draws the
 * key of a discrete level only when its data holds that level for one of
 * the legend's aesthetics it maps (a layer mapping none of them, and
 * continuous keys, always draw). */
static int key_drawn(const cy_plot_impl *p, const cy_built *b, const cy_legend *lg, int i, int j)
{
    if (!lg->discrete || p->layers[i].params.show_legend > 0) return 1;
    int mapped = 0;
    for (int q = 0; q < CY_NP_COUNT; q++) {
        if (!lg->has[q] || b->np[q].kind != CY_SCALE_DISC) continue;
        const cy_scale *s = &b->np[q];
        if (lg->level[j] < 0 || lg->level[j] >= s->nlevels) continue;
        const char *want = s->levels[lg->level[j]];
        cy_aes_id a = CY_NP_AES[q];
        for (int pn = 0; pn < b->npanels; pn++) {
            const cy_vec *v = &cy_built_ld(b, i, pn)->aes[a];
            if (v->kind == CY_VEC_NONE) continue;
            mapped = 1;
            if (v->kind != CY_VEC_DISC) return 1; /* cannot tell: drawn */
            int k = 0;
            while (k < v->nlevels && strcmp(v->levels[k], want) != 0) k++;
            if (k == v->nlevels) continue;
            for (int r = 0; r < v->n; r++)
                if (v->code[r] == k) return 1;
        }
    }
    return !mapped;
}

static int layer_in(const cy_plot_impl *p, const cy_built *b, const cy_legend *lg, int i)
{
    if (!p->layers[i].geom->draw_key) return 0;
    for (int q = 0; q < CY_NP_COUNT; q++)
        if (lg->has[q] && layer_shows(p, b, i, CY_NP_AES[q])) return 1;
    return 0;
}

/* Key width and height in points: the theme's key size, grown for big
 * glyphs and for arrows (draw_key_path's width and height attributes). */
static void key_size_pt(const cy_theme *t, const cy_plot_impl *p, const cy_built *b, const cy_legend *lg,
                        int j, double *w, double *h)
{
    double s = t->legend_key_size, sw = s, sh = s;
    for (int i = 0; i < p->nlayers; i++) {
        if (!layer_in(p, b, lg, i)) continue;
        cy_key_data k = key_for(lg, &p->layers[i], j, &p->theme);
        double g = 0;
        if (p->layers[i].geom->draw_key == cy_draw_key_point && k.size == k.size)
            g = k.size * CY_PT + (k.stroke == k.stroke ? k.stroke : 0.5) * CY_STROKE / 2;
        else if (k.linewidth == k.linewidth)
            g = k.linewidth * CY_PT;
        sw = fmax(sw, g), sh = fmax(sh, g);
        if (k.arrow) {
            double an = k.arrow->angle * 3.14159265358979323846 / 180, len = k.arrow->length * 72;
            sw = fmax(sw, cos(an) * len * 1.25);
            sh = fmax(sh, sin(an) * len * 2);
        }
    }
    *w = sw, *h = sh;
}

/* ------------------------------------------------------------------------ */
/* Measuring and drawing                                                     */
/* ------------------------------------------------------------------------ */

typedef struct {
    cy_text_el title, text;
    double pt, gap, margin[4];
    double tw, th;             /* title cell */
    double key[CY_LEGEND_MAX_KEYS], keyw[CY_LEGEND_MAX_KEYS]; /* height, width */
    double labw[CY_LEGEND_MAX_KEYS], labh;
    double barw, barh;         /* colour bar */
} legend_geom;

static void measure(cy_fontset *fs, const cy_theme *t, const cy_plot_impl *p, const cy_built *b,
                    const cy_legend *lg, double dpi, int horizontal, legend_geom *g)
{
    memset(g, 0, sizeof *g);
    g->pt = dpi / 72.0;
    g->title = cy_theme_text(t, CY_EL_LEGEND_TITLE);
    g->text = cy_theme_text(t, CY_EL_LEGEND_TEXT);
    g->gap = t->legend_key_spacing * g->pt;
    for (int k = 0; k < 4; k++) g->margin[k] = t->legend_margin[k] * g->pt;
    cy_size ts = cy_text_cell(fs, &g->title, lg->title, g->pt);
    g->tw = ts.w;
    g->th = ts.h;
    for (int j = 0; j < lg->nkeys; j++) {
        cy_size ls = cy_text_cell(fs, &g->text, lg->label[j], g->pt);
        g->labw[j] = ls.w;
        if (ls.h > g->labh) g->labh = ls.h;
        double kw = 0, kh = 0;
        if (!lg->colourbar) key_size_pt(t, p, b, lg, j, &kw, &kh);
        g->key[j] = kh * g->pt;
        g->keyw[j] = kw * g->pt;
    }
    double ks = t->legend_key_size * g->pt;
    g->barw = horizontal ? 5 * ks : ks;
    g->barh = horizontal ? ks : 5 * ks;
}

/* guide_legend's key grid (GuideLegend$setup_params): rows of 5 when
 * horizontal, columns of 20 when vertical, unless nrow / ncol are given;
 * filled by column unless byrow. Column widths are the widest key and
 * label of the column, row heights the tallest key or label of the row;
 * columns are key.spacing apart, and rows too in horizontal legends. */
typedef struct {
    int nr, nc;
    int row[CY_LEGEND_MAX_KEYS], col[CY_LEGEND_MAX_KEYS];
    double kw[CY_LEGEND_MAX_KEYS], lw[CY_LEGEND_MAX_KEYS]; /* per column */
    double rh[CY_LEGEND_MAX_KEYS];                         /* per row */
    double vgap, w, h;                                     /* the keys block */
} key_grid;

static void grid_layout(const cy_legend *lg, const legend_geom *g, int horizontal, key_grid *k)
{
    memset(k, 0, sizeof *k);
    int n = lg->nkeys;
    double r = lg->nrow, c = lg->ncol;
    if (r != r && c != c) {
        if (horizontal) r = ceil(n / 5.0);
        else c = ceil(n / 20.0);
    }
    if (r != r) r = ceil(n / c);
    if (c != c) c = ceil(n / r);
    k->nr = r < 1 ? 1 : (int)r;
    k->nc = c < 1 ? 1 : (int)c;
    if (k->nr > CY_LEGEND_MAX_KEYS) k->nr = CY_LEGEND_MAX_KEYS;
    if (k->nc > CY_LEGEND_MAX_KEYS) k->nc = CY_LEGEND_MAX_KEYS;
    for (int j = 0; j < n; j++) {
        int rr = lg->byrow ? j / k->nc : j % k->nr, cc = lg->byrow ? j % k->nc : j / k->nr;
        if (rr >= k->nr) rr = k->nr - 1;
        if (cc >= k->nc) cc = k->nc - 1;
        k->row[j] = rr, k->col[j] = cc;
        k->kw[cc] = fmax(k->kw[cc], g->keyw[j]);
        k->lw[cc] = fmax(k->lw[cc], g->labw[j]);
        k->rh[rr] = fmax(k->rh[rr], fmax(g->key[j], g->labh));
    }
    k->vgap = horizontal ? g->gap : 0;
    for (int cc = 0; cc < k->nc; cc++) k->w += k->kw[cc] + g->gap + k->lw[cc] + (cc + 1 < k->nc ? g->gap : 0);
    for (int rr = 0; rr < k->nr; rr++) k->h += k->rh[rr] + (rr + 1 < k->nr ? k->vgap : 0);
}

cy_size cy_legend_measure(cy_fontset *fs, const cy_theme *t, const cy_plot_impl *p,
                          const cy_built *b, const cy_legend *lg, double dpi, int horizontal)
{
    legend_geom g;
    measure(fs, t, p, b, lg, dpi, horizontal, &g);
    double w = 0, h = 0, maxlab = 0;
    for (int j = 0; j < lg->nkeys; j++) maxlab = fmax(maxlab, g.labw[j]);
    key_grid kg = { 0 };
    if (!lg->colourbar) grid_layout(lg, &g, horizontal, &kg);
    if (!horizontal) {
        if (lg->colourbar) {
            w = g.barw + g.gap + maxlab;
            h = g.barh;
        } else {
            w = kg.w;
            h = kg.h;
        }
        w = fmax(w, g.tw);
        h += g.th > 0 ? g.th + g.gap : 0;
    } else {
        if (lg->colourbar) {
            w = g.barw;
            h = g.barh + g.gap + g.labh;
        } else {
            w = kg.w;
            h = kg.h;
        }
        w += g.tw > 0 ? g.tw + g.gap : 0;
        h = fmax(h, g.th);
    }
    cy_size s = { w + g.margin[1] + g.margin[3], h + g.margin[0] + g.margin[2] };
    return s;
}

static void draw_bar(const cy_draw_ctx *c, const cy_theme *t, const cy_built *b, const cy_legend *lg,
                     double x0, double y0, double w, double h, int horizontal)
{
    /* One strip per device pixel along the bar, coloured as ggplot2's
     * 300-bin raster at that position. (Sub-pixel strips would leave
     * anti-aliasing seams that let the background show through.) */
    const int nbin = 300;
    double len = horizontal ? w : h, start = horizontal ? x0 : y0;
    CyPath r;
    cy_path_init(&r);
    if (lg->steps > 0) { /* coloursteps: one block per bin, no ticks */
        const cy_scale *s = &b->np[lg->bar_np];
        double e[66];
        int ns = lg->steps;
        for (int i = 0; i < ns; i++) {
            /* the colour of the bin: its midpoint between edges */
            double lo = s->range[0], hi = s->range[1];
            int nb = 0;
            e[nb++] = lo;
            for (int q = 0; q < s->nbins; q++)
                if (s->bins[q] > e[nb - 1] && s->bins[q] < hi) e[nb++] = s->bins[q];
            e[nb++] = hi;
            double mid = i + 1 < nb ? 0.5 * (e[i] + e[i + 1]) : hi;
            cy_rgba col = cy_scale_value_num(s, mid).col;
            int pos = lg->reverse ? ns - 1 - i : i;
            double a = start + len * pos / ns, z = start + len * (pos + 1) / ns;
            cy_path_reset(&r);
            if (horizontal) cy_path_rect(&r, a, y0, z - a, h);
            else cy_path_rect(&r, x0, y0 + h - (z - start), w, z - a);
            cy_canvas_fill_path(c->cv, &r, CY_FILL_NONZERO, col);
        }
        cy_path_free(&r);
        return;
    }
    for (double p0 = floor(start); p0 < start + len; p0 += 1) {
        double a = fmax(p0, start), z = fmin(p0 + 1, start + len);
        double mid = 0.5 * (a + z) - start;
        double f = horizontal ? mid / len : 1 - mid / len;
        if (lg->reverse) f = 1 - f;
        int bin = (int)(f * nbin);
        if (bin > nbin - 1) bin = nbin - 1;
        if (bin < 0) bin = 0;
        const cy_scale *s = &b->np[lg->bar_np];
        cy_rgba col = cy_scale_value_num(s, s->range[0] + (bin + 0.5) / nbin * (s->range[1] - s->range[0])).col;
        cy_path_reset(&r);
        if (horizontal) cy_path_rect(&r, a, y0, z - a, h);
        else cy_path_rect(&r, x0, a, w, z - a);
        cy_canvas_fill_path(c->cv, &r, CY_FILL_NONZERO, col);
    }
    cy_path_free(&r);
    /* ticks: white, a fifth of the bar on both sides (legend.ticks.length) */
    cy_line_el tk = { 0, cy_rgba8(255, 255, 255, 255), 0.5 * t->base_size / 22, "solid", 0 };
    double lw = CY_PT * c->dpi / 96.0;
    for (int j = 0; j < lg->nkeys; j++) {
        double f = lg->bar_frac[j];
        if (horizontal) {
            double x = x0 + f * w, l = h / 5;
            cy_draw_line_el(c->cv, &tk, lw, x, y0, x, y0 + l);
            cy_draw_line_el(c->cv, &tk, lw, x, y0 + h - l, x, y0 + h);
        } else {
            double y = y0 + h - f * h, l = w / 5;
            cy_draw_line_el(c->cv, &tk, lw, x0, y, x0 + l, y);
            cy_draw_line_el(c->cv, &tk, lw, x0 + w - l, y, x0 + w, y);
        }
    }
}

void cy_legend_draw(const cy_draw_ctx *c, const cy_theme *t, const cy_plot_impl *p,
                    const cy_built *b, const cy_legend *lg, cy_box box, int horizontal)
{
    legend_geom g;
    measure(c->fs, t, p, b, lg, c->dpi, horizontal, &g);
    double lw = CY_PT * c->dpi / 96.0;
    cy_rect_el bg = cy_theme_rect(t, CY_EL_LEGEND_BACKGROUND);
    cy_draw_rect_el(c->cv, &bg, lw, box);
    cy_rect_el keybg = cy_theme_rect(t, CY_EL_LEGEND_KEY);
    double x = box.x0 + g.margin[3], y = box.y0 + g.margin[0];

    /* title: above (vertical) or left of (horizontal) the keys */
    cy_text_el title = g.title;
    if (!horizontal) {
        cy_box tc = { x, y, box.x1 - g.margin[1], y + g.th };
        cy_text_in_cell(c->cv, c->fs, &title, lg->title, g.pt, tc);
        if (g.th > 0) y += g.th + g.gap;
    } else {
        double inner_h = box.y1 - g.margin[2] - y;
        cy_box tc = { x, y + 0.5 * (inner_h - g.th), x + g.tw, y + 0.5 * (inner_h + g.th) };
        cy_text_in_cell(c->cv, c->fs, &title, lg->title, g.pt, tc);
        if (g.tw > 0) x += g.tw + g.gap;
    }

    cy_text_el text = g.text;
    text.hjust = 0;
    text.vjust = 0.5;
    if (lg->colourbar) {
        draw_bar(c, t, b, lg, x, y, g.barw, g.barh, horizontal);
        for (int j = 0; j < lg->nkeys; j++) {
            double f = lg->bar_frac[j];
            cy_box cell;
            if (!horizontal) {
                double ly = y + g.barh - f * g.barh;
                cell = (cy_box){ x + g.barw + g.gap, ly - g.labh / 2, x + g.barw + g.gap + g.labw[j],
                                 ly + g.labh / 2 };
            } else {
                double lx = x + f * g.barw;
                cell = (cy_box){ lx - g.labw[j] / 2, y + g.barh + g.gap, lx + g.labw[j] / 2,
                                 y + g.barh + g.gap + g.labh };
                text.hjust = 0.5;
            }
            cy_text_in_cell(c->cv, c->fs, &text, lg->label[j], g.pt, cell);
        }
        return;
    }
    key_grid kg = { 0 };
    grid_layout(lg, &g, horizontal, &kg);
    double colx[CY_LEGEND_MAX_KEYS], rowy[CY_LEGEND_MAX_KEYS];
    if (horizontal) { /* the keys block is centred beside the title */
        double inner_h = box.y1 - g.margin[2] - (box.y0 + g.margin[0]);
        y = box.y0 + g.margin[0] + 0.5 * (inner_h - kg.h);
    }
    for (int cc = 0; cc < kg.nc; cc++) colx[cc] = cc ? colx[cc - 1] + kg.kw[cc - 1] + g.gap + kg.lw[cc - 1] + g.gap : x;
    for (int rr = 0; rr < kg.nr; rr++) rowy[rr] = rr ? rowy[rr - 1] + kg.rh[rr - 1] + kg.vgap : y;
    for (int j = 0; j < lg->nkeys; j++) {
        double kh = g.key[j], row = kg.rh[kg.row[j]];
        double kx0 = colx[kg.col[j]], ky0 = rowy[kg.row[j]] + (row - kh) / 2, ky1 = ky0 + kh;
        /* vertical legends: the key background spans the column's widest
         * key; horizontal ones: the key's own size */
        double kx1 = kx0 + (horizontal ? g.keyw[j] : kg.kw[kg.col[j]]);
        cy_box kb = { kx0, ky0, kx1, ky1 };
        cy_draw_rect_el(c->cv, &keybg, lw, kb);
        for (int i = 0; i < p->nlayers; i++) {
            if (!layer_in(p, b, lg, i) || !key_drawn(p, b, lg, i, j)) continue;
            cy_key_data k = key_for(lg, &p->layers[i], j, &p->theme);
            key_after_scale(p, i, &k);
            if (b->flipped && b->flipped[i] && p->layers[i].geom->key_flips) {
                /* drawn transposed about the key centre */
                double cx = 0.5 * (kx0 + kx1), cy = 0.5 * (ky0 + ky1);
                double hw = 0.5 * (kx1 - kx0), hh = 0.5 * (ky1 - ky0);
                cy_draw_ctx f = *c;
                f.flip = 1;
                cy_canvas_save(c->cv);
                cy_canvas_transform(c->cv, (cy_affine){ 0, -1, -1, 0, cx + cy, cx + cy });
                p->layers[i].geom->draw_key(&f, &k, cx - hh, cy - hw, cx + hh, cy + hw);
                cy_canvas_restore(c->cv);
                continue;
            }
            p->layers[i].geom->draw_key(c, &k, kx0, ky0, kx1, ky1);
        }
        double cy = 0.5 * (ky0 + ky1);
        cy_box cell = { kx1 + g.gap, cy - g.labh / 2, kx1 + g.gap + g.labw[j], cy + g.labh / 2 };
        cy_text_in_cell(c->cv, c->fs, &text, lg->label[j], g.pt, cell);
    }
}
