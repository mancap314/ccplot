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
static int layer_shows(const cc_plot_impl *p, const cc_built *b, int i, cc_aes_id a)
{
    int sl = p->layers[i].params.show_legend;
    if (sl == 0) return 0;
    if (sl == 1) return 1;
    /* ggplot2's matched_aes(): mapped, and an aesthetic of the geom */
    unsigned used = p->layers[i].geom->aes_used;
    return cc_built_layer_has(b, i, a) && (used & CC_AES_BIT(a));
}

/* after_scale() colour / fill in a key, as ggplot2 applies it to key data. */
static void key_after_scale(const cc_plot_impl *p, int i, cc_key_data *k)
{
    const cc_layer *l = &p->layers[i];
    CcAes m = cc_aes_merge(&p->mapping, &l->mapping, l->params.inherit_aes);
    cc_key_data src = *k;
    char e[160];
    for (int t = 0; t < 2; t++) {
        cc_aes_id a = t == 0 ? CC_A_COLOUR : CC_A_FILL;
        cc_stage st;
        if (cc_stage_parse(cc_aes_get(&m, a), &st, e, sizeof e) || st.kind != CC_STAGE_AFTER_SCALE) continue;
        cc_rgba c = st.src == CC_A_COLOUR ? src.colour : src.fill;
        if (st.alpha == st.alpha) c = cc_with_alpha(c, st.alpha);
        if (a == CC_A_COLOUR) k->colour = c;
        else k->fill = c;
    }
}

/* Visual value of one legend entry, as cc_scale_map() would map it. */
static void entry_value(cc_legend *lg, int k, cc_aes_id a, const cc_scale *s, int idx, double v)
{
    cc_np_val e;
    if (s->opts && s->opts->np_kind == CC_NP_IDENTITY) { /* the level is the value */
        if (s->kind == CC_SCALE_DISC) {
            cc_np_parse(a, idx >= 0 && idx < s->nlevels ? s->levels[idx] : NULL, &e);
        } else {
            memset(&e, 0, sizeof e);
            e.num = v;
        }
    } else {
        e = s->kind == CC_SCALE_DISC ? cc_scale_value_disc(s, idx)
                                     : cc_scale_value_num(s, v);
    }
    switch (a) {
    case CC_A_COLOUR: lg->colour[k] = e.col; break;
    case CC_A_FILL: lg->fill[k] = e.col; break;
    case CC_A_SIZE: lg->size[k] = e.num; break;
    case CC_A_ALPHA: lg->alpha[k] = e.num; break;
    case CC_A_SHAPE: lg->shape[k] = e.num; break;
    case CC_A_LINETYPE: lg->linetype[k] = e.lt; break;
    case CC_A_LINEWIDTH: lg->linewidth[k] = e.num; break;
    default: break;
    }
}

/* Breaks of a continuous non-position scale: extended breaks on its range,
 * censored to it, labelled like the axes. */
static int cont_breaks(const cc_scale *s, double *pos, char (*lab)[CC_LABEL_MAX], int max)
{
    const cc_scale_opts *o = s->opts;
    if (o && o->nbreaks < 0) return 0;
    double raw[CC_MAX_BREAKS];
    int n, m = 0, idx[CC_MAX_BREAKS];
    if (o && o->nbreaks > 0) {
        n = o->nbreaks < CC_MAX_BREAKS ? o->nbreaks : CC_MAX_BREAKS;
        memcpy(raw, o->breaks, (size_t)n * sizeof *raw);
    } else {
        n = cc_extended_breaks(s->range[0], s->range[1], 5, raw, CC_MAX_BREAKS);
    }
    double eps = 1e-10 * (s->range[1] - s->range[0]);
    for (int i = 0; i < n && m < max; i++)
        if (raw[i] >= s->range[0] - eps && raw[i] <= s->range[1] + eps) idx[m] = i, pos[m++] = raw[i];
    if (o && o->nlabels != 0) {
        for (int i = 0; i < m; i++)
            snprintf(lab[i], CC_LABEL_MAX, "%s", o->nlabels > 0 && idx[i] < o->nlabels ? o->labels[idx[i]] : "");
        return m;
    }
    if (o && o->label_fn.kind_) {
        cc_format_labels(&o->label_fn, pos, m, lab);
        return m;
    }
    char txt[CC_MAX_BREAKS][CC_NUMBUF];
    cc_format_numbers(pos, m, 7, txt);
    for (int i = 0; i < m; i++) { /* truncating copy (labels are short numbers) */
        size_t len = strlen(txt[i]);
        if (len >= CC_LABEL_MAX) len = CC_LABEL_MAX - 1;
        memcpy(lab[i], txt[i], len);
        lab[i][len] = '\0';
    }
    return m;
}

int cc_legends_build(const cc_plot_impl *p, const cc_built *b, cc_legend *out, int max)
{
    int n = 0;
    for (int k = 0; k < CC_NP_COUNT && n < max; k++) {
        const cc_scale *s = &b->np[k];
        cc_aes_id a = CC_NP_AES[k];
        if (s->kind == CC_SCALE_NONE) continue;
        const cc_scale_opts *o = s->opts;
        /* guide: identity scales have none unless asked */
        if (o && (o->guide < 0 || (o->np_kind == CC_NP_IDENTITY && o->guide == 0))) continue;
        int shown = 0;
        for (int i = 0; i < p->nlayers; i++) shown |= layer_shows(p, b, i, a);
        if (!shown) continue;
        cc_legend *lg = &out[n];
        memset(lg, 0, sizeof *lg);
        const char *title = o && o->name ? o->name : p->aes_label[a] ? p->aes_label[a] : b->title[a];
        snprintf(lg->title, sizeof lg->title, "%s", title ? title : cc_aes_name(a));
        lg->has[k] = 1;
        if (s->kind == CC_SCALE_DISC) {
            /* entries: the breaks (default: every level), labelled in order */
            int nk = 0;
            /* given breaks keep their order (intersect(breaks, limits)) */
            int nent = o && o->ndbreaks != 0 ? (o->ndbreaks > 0 ? o->ndbreaks : 0) : s->nlevels;
            for (int e = 0; e < nent && nk < CC_LEGEND_MAX_KEYS; e++) {
                int j = e;
                if (o && o->ndbreaks > 0) {
                    j = cc_scale_level_index(s, o->dbreaks[e]);
                    if (j < 0) continue;
                }
                const char *lab = s->levels[j];
                if (o && o->nlabels > 0) lab = nk < o->nlabels ? o->labels[nk] : "";
                else if (o && o->nlabels < 0) lab = "";
                snprintf(lg->label[nk], CC_LABEL_MAX, "%s", lab);
                lg->level[nk] = j;
                entry_value(lg, nk, a, s, j, 0);
                nk++;
            }
            lg->nkeys = nk;
            if (nk == 0) continue;
        } else if (o && o->np_kind == CC_NP_BINNED) {
            /* guide_coloursteps(even.steps = TRUE): labels at the inner
             * breaks, evenly spaced */
            int nb = cc_scale_nbins(s), m = 0;
            double pos[CC_MAX_BREAKS];
            for (int i = 0; i < s->nbins && m < CC_LEGEND_MAX_KEYS; i++)
                if (s->bins[i] > s->range[0] && s->bins[i] < s->range[1]) pos[m++] = s->bins[i];
            char txt[CC_MAX_BREAKS][CC_NUMBUF];
            cc_format_numbers(pos, m, 7, txt);
            char fmt[CC_LEGEND_MAX_KEYS][CC_LABEL_MAX];
            if (o->label_fn.kind_) {
                cc_format_labels(&o->label_fn, pos, m, fmt);
                for (int j = 0; j < m; j++) snprintf(txt[j], CC_NUMBUF, "%.*s", CC_NUMBUF - 1, fmt[j]);
            }
            for (int j = 0; j < m; j++) {
                const char *lab = o->nlabels > 0 ? (j < o->nlabels ? o->labels[j] : "") : o->nlabels < 0 ? "" : txt[j];
                snprintf(lg->label[j], CC_LABEL_MAX, "%.*s", CC_LABEL_MAX - 1, lab);
                lg->bar_frac[j] = nb > 0 ? (double)(j + 1) / nb : 0;
            }
            lg->nkeys = m;
            lg->colourbar = 1;
            lg->steps = nb;
            lg->bar_np = k;
        } else {
            double pos[CC_MAX_BREAKS];
            int m = cont_breaks(s, pos, lg->label, CC_LEGEND_MAX_KEYS);
            lg->nkeys = m;
            if ((a == CC_A_COLOUR || a == CC_A_FILL) && !(o && o->guide > 0)) {
                lg->colourbar = 1;
                lg->bar_np = k;
                for (int j = 0; j < m; j++) lg->bar_frac[j] = cc_rescale(pos[j], s->range[0], s->range[1]);
            } else {
                for (int j = 0; j < m; j++) entry_value(lg, j, a, s, 0, pos[j]);
            }
        }
        /* merge with an earlier key legend of the same title and labels */
        int merged = 0;
        for (int q = 0; q < n && !merged && !lg->colourbar; q++) {
            cc_legend *m = &out[q];
            if (m->colourbar || m->nkeys != lg->nkeys || strcmp(m->title, lg->title) != 0) continue;
            int same = 1;
            for (int j = 0; j < lg->nkeys && same; j++) same = strcmp(m->label[j], lg->label[j]) == 0;
            if (!same) continue;
            m->has[k] = 1;
            for (int j = 0; j < lg->nkeys; j++) entry_value(m, j, a, s, lg->level[j], 0);
            if (s->kind == CC_SCALE_CONT) /* continuous: values at the breaks */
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

static cc_key_data key_for(const cc_legend *lg, const cc_layer *l, int j)
{
    cc_key_data k = cc_geom_key_defaults(l);
    for (int q = 0; q < CC_NP_COUNT; q++) {
        if (!lg->has[q]) continue;
        switch (CC_NP_AES[q]) {
        case CC_A_COLOUR: k.colour = lg->colour[j]; break;
        case CC_A_FILL: k.fill = lg->fill[j]; break;
        case CC_A_SIZE: k.size = lg->size[j]; break;
        case CC_A_ALPHA: k.alpha = lg->alpha[j]; break;
        case CC_A_SHAPE: k.shape = lg->shape[j]; break;
        case CC_A_LINETYPE: k.linetype = lg->linetype[j]; break;
        case CC_A_LINEWIDTH: k.linewidth = lg->linewidth[j]; break;
        default: break;
        }
    }
    return k;
}

static int layer_in(const cc_plot_impl *p, const cc_built *b, const cc_legend *lg, int i)
{
    if (!p->layers[i].geom->draw_key) return 0;
    for (int q = 0; q < CC_NP_COUNT; q++)
        if (lg->has[q] && layer_shows(p, b, i, CC_NP_AES[q])) return 1;
    return 0;
}

/* Key size in points: the theme's key size, grown for big glyphs. */
static double key_size_pt(const cc_theme *t, const cc_plot_impl *p, const cc_built *b,
                          const cc_legend *lg, int j)
{
    double s = t->legend_key_size;
    for (int i = 0; i < p->nlayers; i++) {
        if (!layer_in(p, b, lg, i)) continue;
        cc_key_data k = key_for(lg, &p->layers[i], j);
        double g = 0;
        if (p->layers[i].geom->draw_key == cc_draw_key_point && k.size == k.size)
            g = k.size * CC_PT + (k.stroke == k.stroke ? k.stroke : 0.5) * CC_STROKE / 2;
        else if (k.linewidth == k.linewidth)
            g = k.linewidth * CC_PT;
        if (g > s) s = g;
    }
    return s;
}

/* ------------------------------------------------------------------------ */
/* Measuring and drawing                                                     */
/* ------------------------------------------------------------------------ */

typedef struct {
    cc_text_el title, text;
    double pt, gap, margin[4];
    double tw, th;             /* title cell */
    double key[CC_LEGEND_MAX_KEYS];
    double labw[CC_LEGEND_MAX_KEYS], labh;
    double barw, barh;         /* colour bar */
} legend_geom;

static void measure(cc_fontset *fs, const cc_theme *t, const cc_plot_impl *p, const cc_built *b,
                    const cc_legend *lg, double dpi, int horizontal, legend_geom *g)
{
    memset(g, 0, sizeof *g);
    g->pt = dpi / 72.0;
    g->title = cc_theme_text(t, CC_EL_LEGEND_TITLE);
    g->text = cc_theme_text(t, CC_EL_LEGEND_TEXT);
    g->gap = t->legend_key_spacing * g->pt;
    for (int k = 0; k < 4; k++) g->margin[k] = t->legend_margin[k] * g->pt;
    cc_size ts = cc_text_cell(fs, &g->title, lg->title, g->pt);
    g->tw = ts.w;
    g->th = ts.h;
    for (int j = 0; j < lg->nkeys; j++) {
        cc_size ls = cc_text_cell(fs, &g->text, lg->label[j], g->pt);
        g->labw[j] = ls.w;
        if (ls.h > g->labh) g->labh = ls.h;
        g->key[j] = lg->colourbar ? 0 : key_size_pt(t, p, b, lg, j) * g->pt;
    }
    double ks = t->legend_key_size * g->pt;
    g->barw = horizontal ? 5 * ks : ks;
    g->barh = horizontal ? ks : 5 * ks;
}

cc_size cc_legend_measure(cc_fontset *fs, const cc_theme *t, const cc_plot_impl *p,
                          const cc_built *b, const cc_legend *lg, double dpi, int horizontal)
{
    legend_geom g;
    measure(fs, t, p, b, lg, dpi, horizontal, &g);
    double w = 0, h = 0, maxlab = 0;
    for (int j = 0; j < lg->nkeys; j++) maxlab = fmax(maxlab, g.labw[j]);
    if (!horizontal) {
        if (lg->colourbar) {
            w = g.barw + g.gap + maxlab;
            h = g.barh;
        } else {
            double kw = 0;
            for (int j = 0; j < lg->nkeys; j++) {
                kw = fmax(kw, g.key[j]);
                h += fmax(g.key[j], g.labh);
            }
            w = kw + g.gap + maxlab;
        }
        w = fmax(w, g.tw);
        h += g.th > 0 ? g.th + g.gap : 0;
    } else {
        if (lg->colourbar) {
            w = g.barw;
            h = g.barh + g.gap + g.labh;
        } else {
            for (int j = 0; j < lg->nkeys; j++) {
                w += g.key[j] + g.gap + g.labw[j] + (j + 1 < lg->nkeys ? g.gap : 0);
                h = fmax(h, fmax(g.key[j], g.labh));
            }
        }
        w += g.tw > 0 ? g.tw + g.gap : 0;
        h = fmax(h, g.th);
    }
    cc_size s = { w + g.margin[1] + g.margin[3], h + g.margin[0] + g.margin[2] };
    return s;
}

static void draw_bar(const cc_draw_ctx *c, const cc_theme *t, const cc_built *b, const cc_legend *lg,
                     double x0, double y0, double w, double h, int horizontal)
{
    /* One strip per device pixel along the bar, coloured as ggplot2's
     * 300-bin raster at that position. (Sub-pixel strips would leave
     * anti-aliasing seams that let the background show through.) */
    const int nbin = 300;
    double len = horizontal ? w : h, start = horizontal ? x0 : y0;
    CcPath r;
    cc_path_init(&r);
    if (lg->steps > 0) { /* coloursteps: one block per bin, no ticks */
        const cc_scale *s = &b->np[lg->bar_np];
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
            cc_rgba col = cc_scale_value_num(s, mid).col;
            double a = start + len * i / ns, z = start + len * (i + 1) / ns;
            cc_path_reset(&r);
            if (horizontal) cc_path_rect(&r, a, y0, z - a, h);
            else cc_path_rect(&r, x0, y0 + h - (z - start), w, z - a);
            cc_canvas_fill_path(c->cv, &r, CC_FILL_NONZERO, col);
        }
        cc_path_free(&r);
        return;
    }
    for (double p0 = floor(start); p0 < start + len; p0 += 1) {
        double a = fmax(p0, start), z = fmin(p0 + 1, start + len);
        double mid = 0.5 * (a + z) - start;
        double f = horizontal ? mid / len : 1 - mid / len;
        int bin = (int)(f * nbin);
        if (bin > nbin - 1) bin = nbin - 1;
        if (bin < 0) bin = 0;
        const cc_scale *s = &b->np[lg->bar_np];
        cc_rgba col = cc_scale_value_num(s, s->range[0] + (bin + 0.5) / nbin * (s->range[1] - s->range[0])).col;
        cc_path_reset(&r);
        if (horizontal) cc_path_rect(&r, a, y0, z - a, h);
        else cc_path_rect(&r, x0, a, w, z - a);
        cc_canvas_fill_path(c->cv, &r, CC_FILL_NONZERO, col);
    }
    cc_path_free(&r);
    /* ticks: white, a fifth of the bar on both sides (legend.ticks.length) */
    cc_line_el tk = { 0, cc_rgba8(255, 255, 255, 255), 0.5 * t->base_size / 22, "solid", 0 };
    double lw = CC_PT * c->dpi / 96.0;
    for (int j = 0; j < lg->nkeys; j++) {
        double f = lg->bar_frac[j];
        if (horizontal) {
            double x = x0 + f * w, l = h / 5;
            cc_draw_line_el(c->cv, &tk, lw, x, y0, x, y0 + l);
            cc_draw_line_el(c->cv, &tk, lw, x, y0 + h - l, x, y0 + h);
        } else {
            double y = y0 + h - f * h, l = w / 5;
            cc_draw_line_el(c->cv, &tk, lw, x0, y, x0 + l, y);
            cc_draw_line_el(c->cv, &tk, lw, x0 + w - l, y, x0 + w, y);
        }
    }
}

void cc_legend_draw(const cc_draw_ctx *c, const cc_theme *t, const cc_plot_impl *p,
                    const cc_built *b, const cc_legend *lg, cc_box box, int horizontal)
{
    legend_geom g;
    measure(c->fs, t, p, b, lg, c->dpi, horizontal, &g);
    double lw = CC_PT * c->dpi / 96.0;
    cc_rect_el bg = cc_theme_rect(t, CC_EL_LEGEND_BACKGROUND);
    cc_draw_rect_el(c->cv, &bg, lw, box);
    cc_rect_el keybg = cc_theme_rect(t, CC_EL_LEGEND_KEY);
    double x = box.x0 + g.margin[3], y = box.y0 + g.margin[0];

    /* title: above (vertical) or left of (horizontal) the keys */
    cc_text_el title = g.title;
    if (!horizontal) {
        cc_box tc = { x, y, box.x1 - g.margin[1], y + g.th };
        cc_text_in_cell(c->cv, c->fs, &title, lg->title, g.pt, tc);
        if (g.th > 0) y += g.th + g.gap;
    } else {
        double inner_h = box.y1 - g.margin[2] - y;
        cc_box tc = { x, y + 0.5 * (inner_h - g.th), x + g.tw, y + 0.5 * (inner_h + g.th) };
        cc_text_in_cell(c->cv, c->fs, &title, lg->title, g.pt, tc);
        if (g.tw > 0) x += g.tw + g.gap;
    }

    cc_text_el text = g.text;
    text.hjust = 0;
    text.vjust = 0.5;
    if (lg->colourbar) {
        draw_bar(c, t, b, lg, x, y, g.barw, g.barh, horizontal);
        for (int j = 0; j < lg->nkeys; j++) {
            double f = lg->bar_frac[j];
            cc_box cell;
            if (!horizontal) {
                double ly = y + g.barh - f * g.barh;
                cell = (cc_box){ x + g.barw + g.gap, ly - g.labh / 2, x + g.barw + g.gap + g.labw[j],
                                 ly + g.labh / 2 };
            } else {
                double lx = x + f * g.barw;
                cell = (cc_box){ lx - g.labw[j] / 2, y + g.barh + g.gap, lx + g.labw[j] / 2,
                                 y + g.barh + g.gap + g.labh };
                text.hjust = 0.5;
            }
            cc_text_in_cell(c->cv, c->fs, &text, lg->label[j], g.pt, cell);
        }
        return;
    }
    double kw = 0;
    for (int j = 0; j < lg->nkeys; j++) kw = fmax(kw, g.key[j]);
    for (int j = 0; j < lg->nkeys; j++) {
        double kh = g.key[j], row = fmax(kh, g.labh);
        double kx0, ky0, kx1, ky1;
        if (!horizontal) {
            kx0 = x, kx1 = x + kw, ky0 = y + (row - kh) / 2, ky1 = ky0 + kh;
        } else {
            double inner_h = box.y1 - g.margin[2] - (box.y0 + g.margin[0]);
            kx0 = x, kx1 = x + kh, ky0 = box.y0 + g.margin[0] + (inner_h - kh) / 2, ky1 = ky0 + kh;
        }
        cc_box kb = { kx0, ky0, kx1, ky1 };
        cc_draw_rect_el(c->cv, &keybg, lw, kb);
        for (int i = 0; i < p->nlayers; i++) {
            if (!layer_in(p, b, lg, i)) continue;
            cc_key_data k = key_for(lg, &p->layers[i], j);
            key_after_scale(p, i, &k);
            if (b->flipped && b->flipped[i] && p->layers[i].geom->key_flips) {
                /* drawn transposed about the key centre */
                double cx = 0.5 * (kx0 + kx1), cy = 0.5 * (ky0 + ky1);
                double hw = 0.5 * (kx1 - kx0), hh = 0.5 * (ky1 - ky0);
                cc_draw_ctx f = *c;
                f.flip = 1;
                cc_canvas_save(c->cv);
                cc_canvas_transform(c->cv, (cc_affine){ 0, -1, -1, 0, cx + cy, cx + cy });
                p->layers[i].geom->draw_key(&f, &k, cx - hh, cy - hw, cx + hh, cy + hw);
                cc_canvas_restore(c->cv);
                continue;
            }
            p->layers[i].geom->draw_key(c, &k, kx0, ky0, kx1, ky1);
        }
        double cy = 0.5 * (ky0 + ky1);
        cc_box cell = { kx1 + g.gap, cy - g.labh / 2, kx1 + g.gap + g.labw[j], cy + g.labh / 2 };
        cc_text_in_cell(c->cv, c->fs, &text, lg->label[j], g.pt, cell);
        if (!horizontal) y += row;
        else x = cell.x1 + g.gap;
    }
}
