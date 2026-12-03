/* SPDX-License-Identifier: MIT */
#include "raster/text.h"
#include "draw/dlist.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Static stb copy: never clashes with a user's own stb_truetype. */
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_truetype.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

/* ------------------------------------------------------------------------ */
/* Fonts and glyph cache                                                     */
/* ------------------------------------------------------------------------ */

typedef struct {
    unsigned int codepoint; /* key; 0xFFFFFFFF = empty slot */
    int glyph;              /* glyph index */
    int advance;            /* font units */
    int has_box;
    int y0, y1;             /* ink box, font units (y up) */
    stbtt_vertex *verts;    /* outline, owned (stbtt) */
    int nverts;
} glyph_entry;

typedef struct {
    stbtt_fontinfo info;
    float scale1;          /* pixels per font unit at size 1 */
    int ascent, descent, line_gap;
    glyph_entry *tab;      /* open-addressing hash by code point */
    int cap, count;
} cy_font;

struct cy_fontset {
    cy_font fonts[4]; /* faces 1..4 */
};

#define EMPTY_KEY 0xFFFFFFFFu

static int font_init(cy_font *f, cy_font_face face)
{
    size_t n;
    const unsigned char *data = cy_font_data(face, &n);
    memset(f, 0, sizeof *f);
    if (!stbtt_InitFont(&f->info, data, stbtt_GetFontOffsetForIndex(data, 0))) return -1;
    f->scale1 = stbtt_ScaleForMappingEmToPixels(&f->info, 1.0f);
    stbtt_GetFontVMetrics(&f->info, &f->ascent, &f->descent, &f->line_gap);
    f->cap = 256;
    f->tab = malloc((size_t)f->cap * sizeof *f->tab);
    if (!f->tab) return -1;
    for (int i = 0; i < f->cap; i++) f->tab[i].codepoint = EMPTY_KEY;
    return 0;
}

static void font_free(cy_font *f)
{
    if (!f->tab) return;
    for (int i = 0; i < f->cap; i++)
        if (f->tab[i].codepoint != EMPTY_KEY && f->tab[i].verts)
            stbtt_FreeShape(&f->info, f->tab[i].verts);
    free(f->tab);
    f->tab = NULL;
}

static unsigned int hash_cp(unsigned int cp) { return cp * 2654435761u; }

static int font_grow(cy_font *f)
{
    int ncap = f->cap * 2;
    glyph_entry *nt = malloc((size_t)ncap * sizeof *nt);
    if (!nt) return -1;
    for (int i = 0; i < ncap; i++) nt[i].codepoint = EMPTY_KEY;
    for (int i = 0; i < f->cap; i++) {
        if (f->tab[i].codepoint == EMPTY_KEY) continue;
        unsigned int h = hash_cp(f->tab[i].codepoint) & (unsigned)(ncap - 1);
        while (nt[h].codepoint != EMPTY_KEY) h = (h + 1) & (unsigned)(ncap - 1);
        nt[h] = f->tab[i];
    }
    free(f->tab);
    f->tab = nt;
    f->cap = ncap;
    return 0;
}

/* Returns the cached glyph for a code point, loading it on first use. */
static const glyph_entry *font_glyph(cy_font *f, unsigned int cp)
{
    unsigned int mask = (unsigned)(f->cap - 1);
    unsigned int h = hash_cp(cp) & mask;
    while (f->tab[h].codepoint != EMPTY_KEY) {
        if (f->tab[h].codepoint == cp) return &f->tab[h];
        h = (h + 1) & mask;
    }
    if ((f->count + 1) * 2 > f->cap) { /* keep load factor <= 0.5 */
        if (font_grow(f)) return NULL;
        return font_glyph(f, cp);
    }
    glyph_entry *e = &f->tab[h];
    memset(e, 0, sizeof *e);
    e->codepoint = cp;
    e->glyph = stbtt_FindGlyphIndex(&f->info, (int)cp);
    int lsb;
    stbtt_GetGlyphHMetrics(&f->info, e->glyph, &e->advance, &lsb);
    int x0, x1;
    e->has_box = stbtt_GetGlyphBox(&f->info, e->glyph, &x0, &e->y0, &x1, &e->y1);
    e->nverts = stbtt_GetGlyphShape(&f->info, e->glyph, &e->verts);
    f->count++;
    return e;
}

cy_fontset *cy_fontset_new(void)
{
    cy_fontset *fs = calloc(1, sizeof *fs);
    if (!fs) return NULL;
    for (int i = 0; i < 4; i++) {
        if (font_init(&fs->fonts[i], (cy_font_face)(i + 1))) {
            cy_fontset_free(fs);
            return NULL;
        }
    }
    return fs;
}

void cy_fontset_free(cy_fontset *fs)
{
    if (!fs) return;
    for (int i = 0; i < 4; i++) font_free(&fs->fonts[i]);
    free(fs);
}

static cy_font *get_font(cy_fontset *fs, cy_font_face face)
{
    int i = (int)face - 1;
    if (i < 0 || i > 3) i = 0;
    return &fs->fonts[i];
}

/* ------------------------------------------------------------------------ */
/* UTF-8                                                                     */
/* ------------------------------------------------------------------------ */

unsigned int cy_utf8_next(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    unsigned int c = p[0];
    if (c < 0x80) { *s += 1; return c; }
    int n = c >= 0xF0 && c < 0xF8 ? 3 : c >= 0xE0 ? 2 : c >= 0xC2 ? 1 : -1;
    if (n < 0 || c >= 0xF8) { *s += 1; return 0xFFFD; }
    unsigned int cp = c & (0x3F >> n);
    for (int i = 1; i <= n; i++) {
        if ((p[i] & 0xC0) != 0x80) { *s += i; return 0xFFFD; }
        cp = (cp << 6) | (p[i] & 0x3F);
    }
    *s += n + 1;
    /* reject overlong forms, surrogates and out-of-range values */
    if ((n == 2 && cp < 0x800) || (n == 3 && cp < 0x10000) || cp > 0x10FFFF ||
        (cp >= 0xD800 && cp <= 0xDFFF))
        return 0xFFFD;
    return cp;
}

/* ------------------------------------------------------------------------ */
/* Measurement                                                               */
/* ------------------------------------------------------------------------ */

cy_font_vmetrics cy_font_metrics(cy_fontset *fs, cy_font_face face, double size)
{
    cy_font *f = get_font(fs, face);
    double s = f->scale1 * size;
    cy_font_vmetrics m = { f->ascent * s, -f->descent * s, f->line_gap * s };
    return m;
}

/* Measures one line (up to '\n' or end), in font units. Returns the advance
 * width and sets the ink extents (y up, font units). */
static int line_units(cy_font *f, const char *s, const char **end, int *ymax, int *ymin)
{
    int w = 0, prev = -1;
    *ymax = 0;
    *ymin = 0;
    while (*s && *s != '\n') {
        unsigned int cp = cy_utf8_next(&s);
        const glyph_entry *g = font_glyph(f, cp);
        if (!g) break;
        if (prev >= 0) w += stbtt_GetGlyphKernAdvance(&f->info, prev, g->glyph);
        if (g->has_box) {
            if (g->y1 > *ymax) *ymax = g->y1;
            if (g->y0 < *ymin) *ymin = g->y0;
        }
        w += g->advance;
        prev = g->glyph;
    }
    if (end) *end = s;
    return w;
}

double cy_text_width(cy_fontset *fs, cy_font_face face, double size, const char *utf8)
{
    cy_font *f = get_font(fs, face);
    int ymax, ymin;
    return line_units(f, utf8 ? utf8 : "", NULL, &ymax, &ymin) * f->scale1 * size;
}

cy_text_metrics cy_text_measure(cy_fontset *fs, cy_font_face face, double size,
                                double lineheight, const char *utf8)
{
    cy_font *f = get_font(fs, face);
    double s = f->scale1 * size, step = cy_text_line_step(lineheight, size);
    cy_text_metrics m = { 0, 0, 0, 0 };
    const char *p = utf8 ? utf8 : "";
    int nlines = 0;
    double top = 0, bottom = 0; /* relative to the FIRST baseline, y up */
    for (;;) {
        const char *end;
        int ymax, ymin;
        int w = line_units(f, p, &end, &ymax, &ymin);
        double base = -nlines * step;
        if (w * s > m.width) m.width = w * s;
        if (nlines == 0 || base + ymax * s > top) top = base + ymax * s;
        if (nlines == 0 || base + ymin * s < bottom) bottom = base + ymin * s;
        nlines++;
        if (*end != '\n') break;
        p = end + 1;
    }
    double last = -(nlines - 1) * step;
    m.ascent = top - last;
    m.descent = last - bottom;
    if (m.descent < 0) m.descent = 0;
    m.nlines = nlines;
    return m;
}

/* ------------------------------------------------------------------------ */
/* Outlines and drawing                                                      */
/* ------------------------------------------------------------------------ */

/* Appends one line's glyph outlines, origin at (ox, oy) in y-down pixels. */
static double line_path(cy_font *f, double size, const char *s, const char **end, double ox,
                        double oy, CyPath *p)
{
    double sc = f->scale1 * size;
    double pen = 0;
    int prev = -1;
    while (*s && *s != '\n') {
        unsigned int cp = cy_utf8_next(&s);
        const glyph_entry *g = font_glyph(f, cp);
        if (!g) break;
        if (prev >= 0) pen += stbtt_GetGlyphKernAdvance(&f->info, prev, g->glyph) * sc;
        double gx = ox + pen;
        for (int i = 0; i < g->nverts; i++) {
            const stbtt_vertex *v = &g->verts[i];
            double x = gx + v->x * sc, y = oy - v->y * sc;
            switch (v->type) {
            case STBTT_vmove:
                cy_path_close(p);
                cy_path_move_to(p, x, y);
                break;
            case STBTT_vline:
                cy_path_line_to(p, x, y);
                break;
            case STBTT_vcurve:
                cy_path_quad_to(p, gx + v->cx * sc, oy - v->cy * sc, x, y);
                break;
            case STBTT_vcubic:
                cy_path_cubic_to(p, gx + v->cx * sc, oy - v->cy * sc, gx + v->cx1 * sc,
                                 oy - v->cy1 * sc, x, y);
                break;
            }
        }
        cy_path_close(p);
        pen += g->advance * sc;
        prev = g->glyph;
    }
    if (end) *end = s;
    return pen;
}

int cy_text_glyphs(cy_fontset *fs, cy_font_face face, double size, const char *utf8, cy_glyph_pos *out,
                   int max)
{
    cy_font *f = get_font(fs, face);
    double sc = f->scale1 * size, pen = 0;
    int prev = -1, n = 0;
    const char *s = utf8 ? utf8 : "";
    while (*s && *s != '\n') {
        unsigned int cp = cy_utf8_next(&s);
        const glyph_entry *g = font_glyph(f, cp);
        if (!g) break;
        if (prev >= 0) pen += stbtt_GetGlyphKernAdvance(&f->info, prev, g->glyph) * sc;
        if (n < max) {
            out[n].glyph = g->glyph;
            out[n].cp = cp;
            out[n].x = pen;
        }
        n++;
        pen += g->advance * sc;
        prev = g->glyph;
    }
    return n;
}

int cy_font_units_per_em(cy_fontset *fs, cy_font_face face)
{
    cy_font *f = get_font(fs, face);
    return f->scale1 > 0 ? (int)floor(1.0 / f->scale1 + 0.5) : 2048;
}

int cy_font_glyph_advance(cy_fontset *fs, cy_font_face face, int glyph)
{
    int adv, lsb;
    stbtt_GetGlyphHMetrics(&get_font(fs, face)->info, glyph, &adv, &lsb);
    return adv;
}

double cy_text_path(cy_fontset *fs, cy_font_face face, double size, const char *utf8,
                    CyPath *p)
{
    return line_path(get_font(fs, face), size, utf8 ? utf8 : "", NULL, 0, 0, p);
}

void cy_fontset_preload(cy_fontset *fs, cy_font_face face, const char *utf8)
{
    if (!fs || !utf8) return;
    cy_font *f = get_font(fs, face);
    for (const char *s = utf8; *s;) font_glyph(f, cy_utf8_next(&s));
    /* and the strings that drawing measures (cy_text_m_ascent,
     * cy_text_g_descent) */
    for (const char *s = "MgjpqyQ"; *s;) font_glyph(f, cy_utf8_next(&s));
}

void cy_canvas_text(CyCanvas *cv, cy_fontset *fs, cy_font_face face, double size,
                    double lineheight, const char *utf8, double x, double y, double hjust,
                    double vjust, double angle, cy_rgba col)
{
    if (!utf8 || !*utf8 || !(size > 0) || col.a <= 0) return;
    if (cv->rec) { /* recorded whole: vector backends write it as text */
        cy_dl_text(cv->rec, face, size, lineheight, utf8, x, y, hjust, vjust, angle, col);
        return;
    }
    cy_font *f = get_font(fs, face);
    cy_text_metrics m = cy_text_measure(fs, face, size, lineheight, utf8);
    double step = cy_text_line_step(lineheight, size);
    double box = (m.nlines - 1) * step + cy_text_m_ascent(fs, face, size);
    if (cv->band_y0 > 0 || cv->band_y1 < cv->height) {
        /* a band canvas: skip text that misses the band, before making its
         * glyphs. The block, grown by the size on every side, holds them. */
        CyPath r;
        cy_path_init(&r);
        double x0 = -hjust * m.width - size, y0 = vjust * box - (m.nlines - 1) * step - 2 * size;
        cy_path_rect(&r, x0, y0, m.width + 2 * size, (m.nlines - 1) * step + 4 * size);
        cy_canvas_save(cv);
        cy_canvas_translate(cv, x, y);
        if (angle != 0) cy_canvas_rotate_deg(cv, angle);
        int misses = cy_canvas_misses_band(cv, &r, 1.0);
        cy_canvas_restore(cv);
        cy_path_free(&r);
        if (misses) return;
    }

    /* Text-local coordinates: last baseline at y = 0, block from x = 0
     * (the canvas's scratch path: its memory is reused) */
    CyPath *p = &cv->scratch_path;
    cy_path_reset(p);
    const char *s = utf8;
    for (int line = 0; line < m.nlines; line++) {
        double lw = cy_text_width(fs, face, size, s);
        double oy = -(m.nlines - 1 - line) * step;
        /* each line justified within the block width, as grid does */
        double ox = hjust * (m.width - lw);
        const char *end;
        line_path(f, size, s, &end, ox, oy, p);
        s = *end == '\n' ? end + 1 : end;
    }

    /* grid justifies vertically against `box`: from the last baseline up to
     * (nlines - 1) line steps plus the ascent of "M", whatever the string */
    cy_canvas_save(cv);
    cy_canvas_translate(cv, x, y);
    if (angle != 0) cy_canvas_rotate_deg(cv, angle);
    cy_canvas_translate(cv, -hjust * m.width, vjust * box);
    cy_canvas_fill_path(cv, p, CY_FILL_NONZERO, col);
    cy_canvas_restore(cv);
}

double cy_text_m_ascent(cy_fontset *fs, cy_font_face face, double size)
{
    return cy_text_measure(fs, face, size, 1.0, "M").ascent;
}

double cy_text_g_descent(cy_fontset *fs, cy_font_face face, double size)
{
    return cy_text_measure(fs, face, size, 1.0, "gjpqyQ").descent;
}
