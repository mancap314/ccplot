/* SPDX-License-Identifier: MIT */
#include "output/png.h"
#include "grammar/plot.h"
#include "draw/svg.h"
#include "draw/pdf.h"
#include "data/frame.h"
#include "geom/geom.h"
#include "layout/render.h"
#include "scale/palettes.h"
#include "scale/date_breaks.h"
#include "data/datetime.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PLOT_MAGIC 0x91077E5Eu

/* ------------------------------------------------------------------------ */
/* Layer parameter ownership                                                 */
/* ------------------------------------------------------------------------ */

static char *dupstr(const char *s)
{
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *r = malloc(n);
    if (r) memcpy(r, s, n);
    return r;
}

/* String fields of CcLayerArgs that the layer owns. */
#define LAYER_STRINGS(X) X(stat) X(position) X(colour) X(color) X(fill) X(linetype) \
                         X(label) X(fontface) X(closed) X(outlier_colour)         \
                         X(outlier_color) X(outlier_fill) X(kernel) X(bw_rule)    \
                         X(scale) X(outline_type) X(method) X(formula)            \
                         X(direction) X(sides) X(contour_var) X(orientation)      \
                         X(quantile_colour) X(quantile_color) X(quantile_linetype) \
                         X(whisker_colour) X(whisker_color) X(whisker_linetype)   \
                         X(staple_colour) X(staple_color) X(staple_linetype)      \
                         X(median_colour) X(median_color) X(median_linetype)      \
                         X(box_colour) X(box_color) X(box_linetype)               \
                         X(border_colour) X(border_color) X(text_colour) X(text_color)

/* CcDoubles parameters, copied like the strings */
#define LAYER_VECTORS(X) X(breaks) X(h) X(quantiles)
#define OWN_VECTOR(f) p->f = own_doubles(p->f);
#define FREE_VECTOR(f) free((double *)p->f.v);

static CcDoubles own_doubles(CcDoubles d)
{
    double *v = NULL;
    if (d.v && d.n > 0 && (v = malloc((size_t)d.n * sizeof *v))) memcpy(v, d.v, (size_t)d.n * sizeof *v);
    return (CcDoubles){ v, v ? d.n : 0 };
}

static void layer_params_own(CcLayerArgs *p)
{
#define X(f) p->f = dupstr(p->f);
    LAYER_STRINGS(X)
#undef X
    if (!p->colour && p->color) p->colour = dupstr(p->color);
    if (!p->outlier_colour && p->outlier_color) p->outlier_colour = dupstr(p->outlier_color);
    memset(&p->mapping, 0, sizeof p->mapping); /* held in cc_layer.mapping */
    p->data = NULL;                             /* held in cc_layer.data */
    /* vectors (cc_c compound literals live only as long as the caller's block) */
    LAYER_VECTORS(OWN_VECTOR)
}

static void layer_params_free(CcLayerArgs *p)
{
#define X(f) free((char *)p->f);
    LAYER_STRINGS(X)
#undef X
    LAYER_VECTORS(FREE_VECTOR)
}

void cc_layer_free(cc_layer *l);
void cc_layer_free(cc_layer *l)
{
    cc_aes_free(&l->mapping);
    layer_params_free(&l->params);
    if (l->data) cc_df_free(l->data);
    memset(l, 0, sizeof *l);
}

/* ------------------------------------------------------------------------ */
/* Type                                                                      */
/* ------------------------------------------------------------------------ */

static void plot_destroy(CcObj *o)
{
    CcPlot *p = (CcPlot *)o;
    cc_plot_impl *d = p->impl_;
    if (d) {
        if (d->data) cc_df_free(d->data);
        cc_aes_free(&d->mapping);
        for (int i = 0; i < d->nlayers; i++) cc_layer_free(&d->layers[i]);
        free(d->layers);
        free(d->title);
        free(d->subtitle);
        free(d->caption);
        for (int i = 0; i < CC_A_COUNT; i++) free(d->aes_label[i]);
        free(d->scale_name[0]);
        free(d->scale_name[1]);
        cc_scale_opts_free(&d->pos[0]);
        cc_scale_opts_free(&d->pos[1]);
        for (int k = 0; k < 7; k++) cc_scale_opts_free(&d->np[k]);
        for (int k = 0; k < 7; k++) free((char *)d->guide_np[k].title);
        free(d);
    }
    free(p);
}

CC_DEFINE_TOP_SLOT(plot_top)
static CcPlot plot_sink;
#define CC_PLOT_SINK (&plot_sink)

static CcPlot *plot_bind(CcPlot *self) { return (CcPlot *)cc_obj_bind(&self->obj); }

#define M(r, n, p, t) CC_TRAP_FN(CC_PLOT_TYPE, r, n, p, t)
CC_PLOT_METHODS(M)
#undef M

static CcPlot *impl_keep(void);
static CcPlot *impl_threads(int n);
static CcPlot *impl_geom_point_(CcLayerArgs a);
static CcPlot *impl_geom_line_(CcLayerArgs a);
static CcPlot *impl_geom_path_(CcLayerArgs a);
static CcPlot *impl_geom_col_(CcLayerArgs a);
static CcPlot *impl_geom_bar_(CcLayerArgs a);
static CcPlot *impl_geom_histogram_(CcLayerArgs a);
static CcPlot *impl_geom_area_(CcLayerArgs a);
static CcPlot *impl_geom_text_(CcLayerArgs a);
static CcPlot *impl_geom_label_(CcLayerArgs a);
static CcPlot *impl_geom_hline_(CcLayerArgs a);
static CcPlot *impl_geom_vline_(CcLayerArgs a);
static CcPlot *impl_geom_abline_(CcLayerArgs a);
static CcPlot *impl_geom_boxplot_(CcLayerArgs a);
static CcPlot *impl_geom_density_(CcLayerArgs a);
static CcPlot *impl_geom_violin_(CcLayerArgs a);
static CcPlot *impl_geom_ribbon_(CcLayerArgs a);
static CcPlot *impl_geom_smooth_(CcLayerArgs a);
static CcPlot *impl_geom_errorbar_(CcLayerArgs a);
static CcPlot *impl_geom_linerange_(CcLayerArgs a);
static CcPlot *impl_geom_pointrange_(CcLayerArgs a);
static CcPlot *impl_geom_crossbar_(CcLayerArgs a);
static CcPlot *impl_geom_segment_(CcLayerArgs a);
static CcPlot *impl_geom_rect_(CcLayerArgs a);
static CcPlot *impl_geom_step_(CcLayerArgs a);
static CcPlot *impl_geom_freqpoly_(CcLayerArgs a);
static CcPlot *impl_geom_jitter_(CcLayerArgs a);
static CcPlot *impl_geom_tile_(CcLayerArgs a);
static CcPlot *impl_geom_raster_(CcLayerArgs a);
static CcPlot *impl_geom_rug_(CcLayerArgs a);
static CcPlot *impl_geom_contour_(CcLayerArgs a);
static CcPlot *impl_geom_density_2d_(CcLayerArgs a);
static CcPlot *impl_geom_bin_2d_(CcLayerArgs a);
static CcPlot *impl_geom_hex_(CcLayerArgs a);
static CcPlot *impl_labs_(CcLabsArgs a);
static CcPlot *impl_xlab_(CcLabelArg a);
static CcPlot *impl_scale_x_continuous_(CcScaleContinuousArgs a);
static CcPlot *impl_scale_y_continuous_(CcScaleContinuousArgs a);
static CcPlot *impl_scale_x_log10_(CcScaleContinuousArgs a);
static CcPlot *impl_scale_y_log10_(CcScaleContinuousArgs a);
static CcPlot *impl_scale_x_sqrt_(CcScaleContinuousArgs a);
static CcPlot *impl_scale_y_sqrt_(CcScaleContinuousArgs a);
static CcPlot *impl_scale_x_reverse_(CcScaleContinuousArgs a);
static CcPlot *impl_scale_y_reverse_(CcScaleContinuousArgs a);

static CcPlot *impl_scale_x_discrete_(CcScaleDiscreteArgs a);
static CcPlot *impl_scale_y_discrete_(CcScaleDiscreteArgs a);
static CcPlot *impl_scale_x_date_(CcScaleDateArgs a);
static CcPlot *impl_scale_y_date_(CcScaleDateArgs a);
static CcPlot *impl_scale_x_datetime_(CcScaleDateArgs a);
static CcPlot *impl_scale_y_datetime_(CcScaleDateArgs a);
static CcPlot *impl_scale_colour_viridis_d_(CcScaleViridisDArgs a);
static CcPlot *impl_scale_fill_viridis_d_(CcScaleViridisDArgs a);
static CcPlot *impl_scale_colour_viridis_c_(CcScaleViridisCArgs a);
static CcPlot *impl_scale_fill_viridis_c_(CcScaleViridisCArgs a);
static CcPlot *impl_scale_colour_viridis_b_(CcScaleViridisCArgs a);
static CcPlot *impl_scale_fill_viridis_b_(CcScaleViridisCArgs a);
static CcPlot *impl_scale_colour_brewer_(CcScaleBrewerArgs a);
static CcPlot *impl_scale_fill_brewer_(CcScaleBrewerArgs a);
static CcPlot *impl_scale_colour_distiller_(CcScaleDistillerArgs a);
static CcPlot *impl_scale_fill_distiller_(CcScaleDistillerArgs a);
static CcPlot *impl_scale_colour_fermenter_(CcScaleDistillerArgs a);
static CcPlot *impl_scale_fill_fermenter_(CcScaleDistillerArgs a);
static CcPlot *impl_scale_colour_gradient_(CcScaleGradientArgs a);
static CcPlot *impl_scale_fill_gradient_(CcScaleGradientArgs a);
static CcPlot *impl_scale_colour_gradient2_(CcScaleGradientArgs a);
static CcPlot *impl_scale_fill_gradient2_(CcScaleGradientArgs a);
static CcPlot *impl_scale_colour_gradientn_(CcScaleGradientArgs a);
static CcPlot *impl_scale_fill_gradientn_(CcScaleGradientArgs a);
static CcPlot *impl_scale_colour_continuous_(CcScaleGradientArgs a);
static CcPlot *impl_scale_fill_continuous_(CcScaleGradientArgs a);
static CcPlot *impl_scale_colour_manual_(CcScaleManualArgs a);
static CcPlot *impl_scale_fill_manual_(CcScaleManualArgs a);
static CcPlot *impl_scale_size_manual_(CcScaleManualArgs a);
static CcPlot *impl_scale_shape_manual_(CcScaleManualArgs a);
static CcPlot *impl_scale_linetype_manual_(CcScaleManualArgs a);
static CcPlot *impl_scale_alpha_manual_(CcScaleManualArgs a);
static CcPlot *impl_scale_linewidth_manual_(CcScaleManualArgs a);
static CcPlot *impl_scale_colour_identity_(CcScaleManualArgs a);
static CcPlot *impl_scale_fill_identity_(CcScaleManualArgs a);
static CcPlot *impl_scale_size_identity_(CcScaleManualArgs a);
static CcPlot *impl_scale_shape_identity_(CcScaleManualArgs a);
static CcPlot *impl_scale_linetype_identity_(CcScaleManualArgs a);
static CcPlot *impl_scale_alpha_identity_(CcScaleManualArgs a);
static CcPlot *impl_scale_linewidth_identity_(CcScaleManualArgs a);
static CcPlot *impl_ylab_(CcLabelArg a);
static CcPlot *impl_ggtitle_(CcTitleArgs a);
static CcPlot *impl_annotate_(CcAnnotateArgs a);
static CcPlot *impl_coord_cartesian_(CcCoordArgs a);
static CcPlot *impl_coord_flip_(CcCoordArgs a);
static CcPlot *impl_coord_fixed_(CcCoordArgs a);
static CcPlot *impl_coord_transform_(CcCoordArgs a);
static CcPlot *impl_coord_polar_(CcCoordArgs a);
#define CC_PI_ 3.14159265358979323846
static CcPlot *impl_coord_radial_(CcCoordArgs a);
static CcPlot *impl_guides_(CcGuidesArgs a);
static CcPlot *impl_theme_grey_(CcThemeBaseArgs a);
static CcPlot *impl_theme_(CcThemeArgs a);
static CcPlot *impl_theme_bw_(CcThemeBaseArgs a);
static CcPlot *impl_theme_minimal_(CcThemeBaseArgs a);
static CcPlot *impl_theme_classic_(CcThemeBaseArgs a);
static CcPlot *impl_theme_light_(CcThemeBaseArgs a);
static CcPlot *impl_theme_dark_(CcThemeBaseArgs a);
static CcPlot *impl_theme_void_(CcThemeBaseArgs a);
static CcPlot *impl_facet_wrap_(CcFacetWrapArgs a);
static CcPlot *impl_facet_grid_(CcFacetGridArgs a);
static CcImage *impl_render(int width, int height);
static CcImage *impl_render_dpi(int width, int height, double dpi);
static int impl_save_png(const char *path, int width, int height);
static char *impl_render_svg_(CcSvgArgs a);
static int impl_save_svg_(CcSvgSaveArgs a);
static int impl_save_pdf_(CcPdfSaveArgs a);
static int impl_ggsave_(CcGgsaveArgs a);

typedef struct { CC_PLOT_METHODS(CC_METHOD_MEMBER) } CcPlotMethods;
static const CcPlotMethods plot_live = { CC_PLOT_METHODS(CC_LIVE_ENTRY) };
static const CcPlotMethods plot_traps = { CC_PLOT_METHODS(CC_TRAP_ENTRY) };

cc_type CC_PLOT_TYPE = {
    "Plot", PLOT_MAGIC, plot_top, plot_destroy,
    offsetof(CcPlot, keep), sizeof(CcPlotMethods),
    &plot_live, &plot_traps, &plot_sink.obj,
};
static CcPlot plot_sink = {
    .obj = { .magic_ = PLOT_MAGIC, .refs_ = 1 << 29, .failed_ = 1, .type_ = &CC_PLOT_TYPE },
    .bind = plot_bind,
    CC_PLOT_METHODS(CC_SINK_ENTRY)
};

/* The current plot (or the sink), for method implementations. */
CcPlot *cc_plot_self(void);
CcPlot *cc_plot_self(void) { return (CcPlot *)cc_obj_self(&CC_PLOT_TYPE); }

static CcPlot *impl_keep(void) { return (CcPlot *)cc_obj_keep_current(&CC_PLOT_TYPE); }

/* threads(n): threads for rendering this plot; 0 (the default) is one per
 * processor, 1 renders on the calling thread only. The output is the same
 * for every count. */
static CcPlot *impl_threads(int n)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    if (n < 0) {
        cc_obj_fail(&p->obj, "threads(): n must be 0 (one per processor) or more");
        return p;
    }
    p->impl_->threads = n;
    return p;
}

/* ------------------------------------------------------------------------ */
/* Construction                                                              */
/* ------------------------------------------------------------------------ */

CcPlot *cc_ccplot_(CcPlotArgs a)
{
    CcPlot *p = calloc(1, sizeof *p);
    cc_plot_impl *d = calloc(1, sizeof *d);
    if (!p || !d) {
        free(p);
        free(d);
        cc_error("Plot: out of memory");
        return &plot_sink;
    }
    cc_obj_init(&p->obj, &CC_PLOT_TYPE);
    p->bind = plot_bind;
    p->impl_ = d;
    d->mapping = cc_aes_copy(&a.mapping);
    d->xlim[0] = d->xlim[1] = d->ylim[0] = d->ylim[1] = CC_NA;
    cc_scale_opts_free(&d->pos[0]); /* clears, with NA limits */
    cc_scale_opts_free(&d->pos[1]);
    for (int k = 0; k < 7; k++) cc_scale_opts_free(&d->np[k]);
    d->expand = 1;
    cc_theme_grey(&d->theme, 11, CC_NA, CC_NA, NULL);
    cc_obj_push(&p->obj);
    if (a.data) {
        if (!cc_obj_is(&a.data->obj, &CC_DATAFRAME_TYPE)) {
            cc_obj_fail(&p->obj, "ccplot(): data is not a data frame");
        } else {
            cc_obj_retain(&a.data->obj); /* owns an ephemeral one, shares a kept one */
            d->data = a.data;
            if (ccplot_failed(a.data))
                cc_obj_fail(&p->obj, "ccplot(): the data frame has an error");
        }
    }
    return p;
}

void ccplot_free(CcPlot *p)
{
    if (p) cc_obj_release(&p->obj);
}

/* Adds a layer (used by the geom_* methods). Returns NULL on failure. */
cc_layer *cc_plot_add_layer(CcPlot *p, const struct cc_geom *geom, const struct cc_stat *stat,
                            const struct cc_position *pos, const CcLayerArgs *args);
cc_layer *cc_plot_add_layer(CcPlot *p, const struct cc_geom *geom, const struct cc_stat *stat,
                            const struct cc_position *pos, const CcLayerArgs *args)
{
    cc_plot_impl *d = p->impl_;
    if (d->nlayers == d->cap) {
        int ncap = d->cap ? d->cap * 2 : 4;
        cc_layer *nl = realloc(d->layers, (size_t)ncap * sizeof *nl);
        if (!nl) {
            cc_obj_fail(&p->obj, "out of memory adding a layer");
            return NULL;
        }
        d->layers = nl;
        d->cap = ncap;
    }
    cc_layer *l = &d->layers[d->nlayers++];
    memset(l, 0, sizeof *l);
    l->geom = geom;
    l->stat = stat;
    l->position = pos;
    l->pos = cc_pos_params_default();
    l->params = *args;
    layer_params_own(&l->params);
    l->mapping = cc_aes_copy(&args->mapping);
    if (args->data) {
        cc_obj_retain(&args->data->obj);
        l->data = args->data;
    }
    return l;
}

/* ------------------------------------------------------------------------ */
/* Layers                                                                    */
/* ------------------------------------------------------------------------ */

/* Adds a layer for geom `g` to the current plot. */
static CcPlot *add_geom(const cc_geom *g, CcLayerArgs a)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    const cc_stat *stat = a.stat ? cc_stat_find(a.stat) : g->stat;
    if (!stat) {
        cc_obj_fail(&p->obj, "geom_%s(): unknown stat \"%s\"", g->name, a.stat);
        return p;
    }
    cc_pos_params pp = cc_pos_params_default();
    const cc_position *pos = g->position;
    if (a.position) {
        char e[160];
        if (!(pos = cc_position_parse(a.position, &pp, e, sizeof e))) {
            cc_obj_fail(&p->obj, "geom_%s(): %s", g->name, e);
            return p;
        }
    }
    if (a.data && (!cc_obj_is(&a.data->obj, &CC_DATAFRAME_TYPE) || ccplot_failed(a.data))) {
        cc_obj_fail(&p->obj, "geom_%s(): invalid or failed layer data", g->name);
        return p;
    }
    if (g->no_inherit) a.inherit_aes = 0; /* reference lines never inherit */
    cc_layer *l = cc_plot_add_layer(p, g, stat, pos, &a);
    if (l) l->pos = pp;
    return p;
}

/* annotate(geom, ...): the given positions become the layer's own data
 * (one column per position, mapped to it), as ggplot2's annotate() does */
static CcPlot *impl_annotate_(CcAnnotateArgs a)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    const cc_geom *g = a.geom ? cc_geom_find(a.geom) : NULL;
    if (!g) {
        cc_obj_fail(&p->obj, "annotate(): unknown geom \"%s\"", a.geom ? a.geom : "");
        return p;
    }
    struct {
        const char *name;
        double one;
        CcDoubles many;
    } pos[8] = { { "x", a.x, a.xs },          { "y", a.y, a.ys },          { "xmin", a.xmin, a.xmins },
                 { "xmax", a.xmax, a.xmaxs }, { "ymin", a.ymin, a.ymins }, { "ymax", a.ymax, a.ymaxs },
                 { "xend", a.xend, a.xends }, { "yend", a.yend, a.yends } };
    const double *val[8];
    int len[8], n = 0;
    for (int k = 0; k < 8; k++) {
        len[k] = 0, val[k] = NULL;
        if (pos[k].many.n > 0) val[k] = pos[k].many.v, len[k] = pos[k].many.n;
        else if (pos[k].one == pos[k].one) val[k] = &pos[k].one, len[k] = 1;
        if (len[k] > n) n = len[k];
    }
    const char *const *labels = a.labels.n > 0 ? a.labels.v : a.label ? &a.label : NULL;
    int nlab = a.labels.n > 0 ? a.labels.n : a.label ? 1 : 0;
    if (nlab > n) n = nlab;
    if (n == 0) {
        cc_obj_fail(&p->obj, "annotate(): no position given (.x, .y, .xmin, ...)");
        return p;
    }
    for (int k = 0; k <= 8; k++) {
        int l = k < 8 ? len[k] : nlab;
        if (l > 1 && l != n) {
            cc_obj_fail(&p->obj, "annotate(): unequal parameter lengths: %s has %d values, others %d",
                        k < 8 ? pos[k].name : "label", l, n);
            return p;
        }
    }
    CcDataFrame *df = cc_df_alloc();
    double *col = malloc((size_t)n * sizeof *col);
    const char **scol = malloc((size_t)n * sizeof *scol);
    int bad = !df || !col || !scol;
    CcLayerArgs l = CC_LAYER_ARGS();
    const char **slot[8] = { &l.mapping.x,    &l.mapping.y,    &l.mapping.xmin, &l.mapping.xmax,
                             &l.mapping.ymin, &l.mapping.ymax, &l.mapping.xend, &l.mapping.yend };
    for (int k = 0; k < 8 && !bad; k++) {
        if (!len[k]) continue;
        for (int i = 0; i < n; i++) col[i] = val[k][len[k] == 1 ? 0 : i];
        bad = cc_df_add_num(df, pos[k].name, col, n) != 0;
        *slot[k] = pos[k].name;
    }
    if (!bad && nlab) {
        for (int i = 0; i < n; i++) scol[i] = labels[nlab == 1 ? 0 : i];
        bad = cc_df_add_str(df, "label", scol, n) != 0;
        l.mapping.label = "label";
    }
    free(col);
    free(scol);
    if (bad) {
        if (df) cc_obj_release(&df->obj);
        cc_obj_fail(&p->obj, "annotate(): out of memory");
        return p;
    }
    /* the constants, as geom parameters */
    l.alpha = a.alpha, l.size = a.size, l.linewidth = a.linewidth, l.stroke = a.stroke, l.shape = a.shape;
    l.hjust = a.hjust, l.vjust = a.vjust, l.angle = a.angle, l.lineheight = a.lineheight;
    l.label_padding = a.label_padding, l.label_r = a.label_r, l.label_size = a.label_size;
    l.colour = a.colour, l.color = a.color, l.fill = a.fill, l.linetype = a.linetype;
    l.fontface = a.fontface, l.na_rm = a.na_rm;
    l.data = df;
    l.inherit_aes = 0;
    l.show_legend = 0;
    /* a new frame has no references: the layer's is the only one */
    if (!cc_plot_add_layer(p, g, &CC_STAT_IDENTITY, &CC_POS_IDENTITY, &l)) cc_obj_release(&df->obj);
    return p;
}

static CcPlot *impl_geom_point_(CcLayerArgs a) { return add_geom(&CC_GEOM_POINT, a); }
static CcPlot *impl_geom_line_(CcLayerArgs a) { return add_geom(&CC_GEOM_LINE, a); }
static CcPlot *impl_geom_path_(CcLayerArgs a) { return add_geom(&CC_GEOM_PATH, a); }
static CcPlot *impl_geom_col_(CcLayerArgs a) { return add_geom(&CC_GEOM_COL, a); }
static CcPlot *impl_geom_bar_(CcLayerArgs a) { return add_geom(&CC_GEOM_BAR, a); }
static CcPlot *impl_geom_histogram_(CcLayerArgs a) { return add_geom(&CC_GEOM_HISTOGRAM, a); }
static CcPlot *impl_geom_area_(CcLayerArgs a) { return add_geom(&CC_GEOM_AREA, a); }
static CcPlot *impl_geom_text_(CcLayerArgs a) { return add_geom(&CC_GEOM_TEXT, a); }
static CcPlot *impl_geom_label_(CcLayerArgs a) { return add_geom(&CC_GEOM_LABEL, a); }
static CcPlot *impl_geom_hline_(CcLayerArgs a) { return add_geom(&CC_GEOM_HLINE, a); }
static CcPlot *impl_geom_vline_(CcLayerArgs a) { return add_geom(&CC_GEOM_VLINE, a); }
static CcPlot *impl_geom_abline_(CcLayerArgs a) { return add_geom(&CC_GEOM_ABLINE, a); }
static CcPlot *impl_geom_boxplot_(CcLayerArgs a) { return add_geom(&CC_GEOM_BOXPLOT, a); }
static CcPlot *impl_geom_density_(CcLayerArgs a) { return add_geom(&CC_GEOM_DENSITY, a); }
static CcPlot *impl_geom_violin_(CcLayerArgs a) { return add_geom(&CC_GEOM_VIOLIN, a); }
static CcPlot *impl_geom_ribbon_(CcLayerArgs a) { return add_geom(&CC_GEOM_RIBBON, a); }
static CcPlot *impl_geom_smooth_(CcLayerArgs a) { return add_geom(&CC_GEOM_SMOOTH, a); }
static CcPlot *impl_geom_errorbar_(CcLayerArgs a) { return add_geom(&CC_GEOM_ERRORBAR, a); }
static CcPlot *impl_geom_linerange_(CcLayerArgs a) { return add_geom(&CC_GEOM_LINERANGE, a); }
static CcPlot *impl_geom_pointrange_(CcLayerArgs a) { return add_geom(&CC_GEOM_POINTRANGE, a); }
static CcPlot *impl_geom_crossbar_(CcLayerArgs a) { return add_geom(&CC_GEOM_CROSSBAR, a); }
static CcPlot *impl_geom_segment_(CcLayerArgs a) { return add_geom(&CC_GEOM_SEGMENT, a); }
static CcPlot *impl_geom_rect_(CcLayerArgs a) { return add_geom(&CC_GEOM_RECT, a); }
static CcPlot *impl_geom_step_(CcLayerArgs a) { return add_geom(&CC_GEOM_STEP, a); }
static CcPlot *impl_geom_tile_(CcLayerArgs a) { return add_geom(&CC_GEOM_TILE, a); }
static CcPlot *impl_geom_raster_(CcLayerArgs a) { return add_geom(&CC_GEOM_RASTER, a); }
static CcPlot *impl_geom_rug_(CcLayerArgs a) { return add_geom(&CC_GEOM_RUG, a); }
static CcPlot *impl_geom_contour_(CcLayerArgs a) { return add_geom(&CC_GEOM_CONTOUR, a); }
static CcPlot *impl_geom_density_2d_(CcLayerArgs a) { return add_geom(&CC_GEOM_DENSITY_2D, a); }
static CcPlot *impl_geom_bin_2d_(CcLayerArgs a) { return add_geom(&CC_GEOM_BIN_2D, a); }
static CcPlot *impl_geom_hex_(CcLayerArgs a) { return add_geom(&CC_GEOM_HEX, a); }
/* geom_jitter: points with position_jitter(width, height) */
static CcPlot *impl_geom_jitter_(CcLayerArgs a)
{
    int wh = a.width == a.width || a.height == a.height;
    if (a.position && wh) {
        CcPlot *p = cc_plot_self();
        if (p != &plot_sink && !cc_obj_failed(&p->obj))
            cc_obj_fail(&p->obj, "geom_jitter(): specify either .position or .width/.height");
        return p;
    }
    if (!a.position)
        a.position = cc_position_("jitter", CC_POSITION_ARGS(.width = a.width, .height = a.height));
    return add_geom(&CC_GEOM_POINT, a);
}

static CcPlot *impl_geom_freqpoly_(CcLayerArgs a)
{
    if (a.pad == -1 && (!a.stat || strcmp(a.stat, "bin") == 0)) a.pad = 1; /* ggplot2: pad = TRUE */
    return add_geom(&CC_GEOM_FREQPOLY, a);
}

/* ------------------------------------------------------------------------ */
/* Rendering                                                                 */
/* ------------------------------------------------------------------------ */

static CcImage *impl_render_dpi(int width, int height, double dpi)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink) return NULL;
    CcImage *img = NULL;
    if (!cc_obj_failed(&p->obj)) {
        char err[512];
        img = cc_plot_render(p->impl_, width, height, dpi, err, sizeof err);
        if (!img) cc_obj_fail(&p->obj, "%s", err);
    }
    cc_obj_consume(&p->obj); /* a one-shot (not kept) plot ends here */
    return img;
}

static CcImage *impl_render(int width, int height) { return impl_render_dpi(width, height, 96); }

/* ------------------------------------------------------------------------ */
/* Labels                                                                    */
/* ------------------------------------------------------------------------ */

/* Replaces *slot with a copy of `v` when `v` is given. */
static void set_label(char **slot, const char *v)
{
    if (!v) return;
    free(*slot);
    *slot = dupstr(v);
}

static CcPlot *impl_labs_(CcLabsArgs a)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    cc_plot_impl *d = p->impl_;
    set_label(&d->title, a.title);
    set_label(&d->subtitle, a.subtitle);
    set_label(&d->caption, a.caption);
    set_label(&d->aes_label[CC_A_X], a.x);
    set_label(&d->aes_label[CC_A_Y], a.y);
    set_label(&d->aes_label[CC_A_COLOUR], a.colour ? a.colour : a.color);
    set_label(&d->aes_label[CC_A_FILL], a.fill);
    set_label(&d->aes_label[CC_A_SIZE], a.size);
    set_label(&d->aes_label[CC_A_SHAPE], a.shape);
    set_label(&d->aes_label[CC_A_ALPHA], a.alpha);
    set_label(&d->aes_label[CC_A_LINETYPE], a.linetype);
    set_label(&d->aes_label[CC_A_LINEWIDTH], a.linewidth);
    return p;
}

static CcPlot *impl_xlab_(CcLabelArg a)
{
    CcLabsArgs l;
    memset(&l, 0, sizeof l);
    l.x = a.label ? a.label : "";
    return impl_labs_(l);
}

static CcPlot *impl_ylab_(CcLabelArg a)
{
    CcLabsArgs l;
    memset(&l, 0, sizeof l);
    l.y = a.label ? a.label : "";
    return impl_labs_(l);
}

static CcPlot *impl_ggtitle_(CcTitleArgs a)
{
    CcLabsArgs l;
    memset(&l, 0, sizeof l);
    l.title = a.label ? a.label : "";
    l.subtitle = a.subtitle;
    return impl_labs_(l);
}

/* ------------------------------------------------------------------------ */
/* Coordinates                                                               */
/* ------------------------------------------------------------------------ */

/* CC_NP_AES order (grammar/build.c): colour, fill, size, alpha, shape,
 * linetype, linewidth */
static const cc_aes_id CC_NP_AES_LIST[7] = { CC_A_COLOUR, CC_A_FILL, CC_A_SIZE, CC_A_ALPHA,
                                             CC_A_SHAPE, CC_A_LINETYPE, CC_A_LINEWIDTH };

/* Owned copies of a string vector (n <= 0: none). 0, or -1 out of memory. */
static int dup_strings(CcStrings s, char ***out, int *n)
{
    *out = NULL;
    *n = s.n < 0 ? -1 : 0;
    if (s.n <= 0 || !s.v) return 0;
    char **v = calloc((size_t)s.n, sizeof *v);
    if (!v) return -1;
    for (int i = 0; i < s.n; i++)
        if (!(v[i] = dupstr(s.v[i] ? s.v[i] : ""))) {
            for (int k = 0; k < i; k++) free(v[k]);
            free(v);
            return -1;
        }
    *out = v;
    *n = s.n;
    return 0;
}

static int set_scale_name(cc_plot_impl *d, int axis, const char *name)
{
    if (!name) return 0;
    char *nm = dupstr(name);
    if (!nm) return -1;
    free(d->scale_name[axis]);
    d->scale_name[axis] = nm;
    return 0;
}

/* An owned copy of a label formatter. 0, or -1 out of memory. */
static int own_label_fn(cc_scale_opts *o, CcLabelFn f)
{
    o->label_fn = f;
    o->label_fn.prefix = o->label_fn.suffix = o->label_fn.big_mark = o->label_fn.decimal_mark = NULL;
    if (!f.kind_) return 0;
    return (f.prefix && !(o->label_fn.prefix = dupstr(f.prefix))) ||
                   (f.suffix && !(o->label_fn.suffix = dupstr(f.suffix))) ||
                   (f.big_mark && !(o->label_fn.big_mark = dupstr(f.big_mark))) ||
                   (f.decimal_mark && !(o->label_fn.decimal_mark = dupstr(f.decimal_mark)))
               ? -1
               : 0;
}

static void set_expansion(cc_scale_opts *o, CcExpansion e)
{
    if (!e.set_) return;
    o->has_expand = 1;
    for (int k = 0; k < 2; k++) o->mult[k] = e.mult[k], o->add[k] = e.add[k];
}

/* scale_*_continuous(): axis 0 = x, 1 = y; `forced` is the transform of
 * the scale_*_log10() & co shortcuts (NULL: from the arguments). The new
 * scale replaces the axis's previous one, as in ggplot2. */
static CcPlot *set_position_scale(int axis, CcScaleContinuousArgs a, const char *fn, const char *forced)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    const char *tn = forced ? forced : a.transform ? a.transform : a.trans;
    int t = cc_trans_parse(tn);
    if (t < 0) {
        cc_obj_fail(&p->obj, "%s(): unknown transform \"%s\" (use \"identity\", \"log10\", \"sqrt\" or "
                             "\"reverse\")", fn, tn);
        return p;
    }
    if (a.breaks.n > 0 && a.labels.n > 0 && a.breaks.n != a.labels.n) {
        cc_obj_fail(&p->obj, "%s(): breaks and labels have different lengths (%d and %d)", fn, a.breaks.n,
                    a.labels.n);
        return p;
    }
    cc_plot_impl *d = p->impl_;
    cc_scale_opts o;
    memset(&o, 0, sizeof o);
    o.trans = (cc_trans)t;
    o.limits[0] = a.limits[0], o.limits[1] = a.limits[1];
    o.nbreaks = a.breaks.n < 0 ? -1 : 0;
    if (a.breaks.n > 0 && a.breaks.v) {
        if (!(o.breaks = malloc((size_t)a.breaks.n * sizeof *o.breaks))) goto oom;
        memcpy(o.breaks, a.breaks.v, (size_t)a.breaks.n * sizeof *o.breaks);
        o.nbreaks = a.breaks.n;
    }
    if (dup_strings(a.labels, &o.labels, &o.nlabels) || own_label_fn(&o, a.label_fn)) goto oom;
    set_expansion(&o, a.expand);
    if (set_scale_name(d, axis, a.name)) goto oom;
    cc_scale_opts_free(&d->pos[axis]);
    d->pos[axis] = o;
    return p;
oom:
    cc_scale_opts_free(&o);
    cc_obj_fail(&p->obj, "out of memory in %s()", fn);
    return p;
}

static CcPlot *set_discrete_scale(int axis, CcScaleDiscreteArgs a, const char *fn)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    int nb = a.breaks.n > 0 ? a.breaks.n : a.limits.n > 0 ? a.limits.n : 0;
    if (a.labels.n > 0 && nb > 0 && a.labels.n != nb) {
        cc_obj_fail(&p->obj, "%s(): breaks and labels have different lengths (%d and %d)", fn, nb, a.labels.n);
        return p;
    }
    cc_plot_impl *d = p->impl_;
    cc_scale_opts o;
    memset(&o, 0, sizeof o);
    o.limits[0] = o.limits[1] = NAN;
    if (dup_strings(a.limits, &o.dlimits, &o.ndlimits) || dup_strings(a.breaks, &o.dbreaks, &o.ndbreaks) ||
        dup_strings(a.labels, &o.labels, &o.nlabels))
        goto oom;
    if (o.ndlimits < 0) o.ndlimits = 0;
    set_expansion(&o, a.expand);
    if (set_scale_name(d, axis, a.name)) goto oom;
    cc_scale_opts_free(&d->pos[axis]);
    d->pos[axis] = o;
    return p;
oom:
    cc_scale_opts_free(&o);
    cc_obj_fail(&p->obj, "out of memory in %s()", fn);
    return p;
}

/* scale_*_manual() / scale_*_identity() on non-position scale k (in
 * CC_NP_AES order). */
static CcPlot *set_np_scale(int k, int kind, CcScaleManualArgs a, const char *fn)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    cc_aes_id aes = CC_NP_AES_LIST[k];
    if (kind == CC_NP_MANUAL && a.values.n <= 0) {
        cc_obj_fail(&p->obj, "%s(): .values is required", fn);
        return p;
    }
    if (a.guide && strcmp(a.guide, "legend") && strcmp(a.guide, "none")) {
        cc_obj_fail(&p->obj, "%s(): guide must be \"legend\" or \"none\", not \"%s\"", fn, a.guide);
        return p;
    }
    for (int i = 0; i < a.values.n; i++) {
        cc_np_val v;
        if (cc_np_parse(aes, a.values.v[i], &v)) {
            cc_obj_fail(&p->obj, "%s(): unknown colour \"%s\"", fn, a.values.v[i]);
            return p;
        }
    }
    int nb = a.breaks.n > 0 ? a.breaks.n : a.limits.n > 0 ? a.limits.n : 0;
    if (a.labels.n > 0 && nb > 0 && a.labels.n != nb) {
        cc_obj_fail(&p->obj, "%s(): breaks and labels have different lengths (%d and %d)", fn, nb, a.labels.n);
        return p;
    }
    cc_scale_opts o;
    memset(&o, 0, sizeof o);
    o.limits[0] = o.limits[1] = NAN;
    o.np_kind = kind;
    o.guide = a.guide ? (strcmp(a.guide, "none") ? 1 : -1) : 0;
    if (dup_strings(a.values, &o.values, &o.nvalues) || dup_strings(a.limits, &o.dlimits, &o.ndlimits) ||
        dup_strings(a.breaks, &o.dbreaks, &o.ndbreaks) || dup_strings(a.labels, &o.labels, &o.nlabels))
        goto oom;
    if (o.nvalues < 0) o.nvalues = 0;
    if (o.ndlimits < 0) o.ndlimits = 0;
    if ((a.na_value && !(o.na_value = dupstr(a.na_value))) || (a.name && !(o.name = dupstr(a.name)))) goto oom;
    cc_scale_opts_free(&p->impl_->np[k]);
    p->impl_->np[k] = o;
    return p;
oom:
    cc_scale_opts_free(&o);
    cc_obj_fail(&p->obj, "out of memory in %s()", fn);
    return p;
}

static CcPlot *impl_scale_colour_manual_(CcScaleManualArgs a) { return set_np_scale(0, CC_NP_MANUAL, a, "scale_colour_manual"); }
static CcPlot *impl_scale_fill_manual_(CcScaleManualArgs a) { return set_np_scale(1, CC_NP_MANUAL, a, "scale_fill_manual"); }
static CcPlot *impl_scale_size_manual_(CcScaleManualArgs a) { return set_np_scale(2, CC_NP_MANUAL, a, "scale_size_manual"); }
static CcPlot *impl_scale_shape_manual_(CcScaleManualArgs a) { return set_np_scale(4, CC_NP_MANUAL, a, "scale_shape_manual"); }
static CcPlot *impl_scale_linetype_manual_(CcScaleManualArgs a) { return set_np_scale(5, CC_NP_MANUAL, a, "scale_linetype_manual"); }
static CcPlot *impl_scale_alpha_manual_(CcScaleManualArgs a) { return set_np_scale(3, CC_NP_MANUAL, a, "scale_alpha_manual"); }
static CcPlot *impl_scale_linewidth_manual_(CcScaleManualArgs a) { return set_np_scale(6, CC_NP_MANUAL, a, "scale_linewidth_manual"); }
static CcPlot *impl_scale_colour_identity_(CcScaleManualArgs a) { return set_np_scale(0, CC_NP_IDENTITY, a, "scale_colour_identity"); }
static CcPlot *impl_scale_fill_identity_(CcScaleManualArgs a) { return set_np_scale(1, CC_NP_IDENTITY, a, "scale_fill_identity"); }
static CcPlot *impl_scale_size_identity_(CcScaleManualArgs a) { return set_np_scale(2, CC_NP_IDENTITY, a, "scale_size_identity"); }
static CcPlot *impl_scale_shape_identity_(CcScaleManualArgs a) { return set_np_scale(4, CC_NP_IDENTITY, a, "scale_shape_identity"); }
static CcPlot *impl_scale_linetype_identity_(CcScaleManualArgs a) { return set_np_scale(5, CC_NP_IDENTITY, a, "scale_linetype_identity"); }
static CcPlot *impl_scale_alpha_identity_(CcScaleManualArgs a) { return set_np_scale(3, CC_NP_IDENTITY, a, "scale_alpha_identity"); }
static CcPlot *impl_scale_linewidth_identity_(CcScaleManualArgs a) { return set_np_scale(6, CC_NP_IDENTITY, a, "scale_linewidth_identity"); }

/* scale_*_gradient() & co on colour (k = 0) or fill (k = 1): variant 1
 * (low/high), 2 (low/mid/high around midpoint) or n (colours at values). */
static CcPlot *set_gradient_scale(int k, int variant, CcScaleGradientArgs a, const char *fn)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    const char *def1[2] = { "#132B43", "#56B1F7" }, *def2[3] = { "#832424", "white", "#3A3A98" };
    const char *cols[64];
    int ncol = 0;
    CcStrings given = a.colours.n > 0 ? a.colours : a.colors;
    if (variant == 1) {
        cols[0] = a.low ? a.low : def1[0], cols[1] = a.high ? a.high : def1[1], ncol = 2;
    } else if (variant == 2) {
        cols[0] = a.low ? a.low : def2[0], cols[1] = a.mid ? a.mid : def2[1];
        cols[2] = a.high ? a.high : def2[2], ncol = 3;
    } else {
        if (given.n <= 0) {
            cc_obj_fail(&p->obj, "%s(): .colours is required", fn);
            return p;
        }
        ncol = given.n < 64 ? given.n : 64;
        for (int i = 0; i < ncol; i++) cols[i] = given.v[i];
        if (a.values.n > 0 && a.values.n != ncol) {
            cc_obj_fail(&p->obj, "%s(): values and colours have different lengths", fn);
            return p;
        }
    }
    for (int i = 0; i < ncol; i++) {
        cc_np_val v;
        if (cc_np_parse(CC_A_COLOUR, cols[i], &v)) {
            cc_obj_fail(&p->obj, "%s(): unknown colour \"%s\"", fn, cols[i]);
            return p;
        }
    }
    int guide = 0;
    if (a.guide) {
        if (!strcmp(a.guide, "none")) guide = -1;
        else if (!strcmp(a.guide, "legend")) guide = 1;
        else if (strcmp(a.guide, "colourbar") && strcmp(a.guide, "colorbar")) {
            cc_obj_fail(&p->obj, "%s(): guide must be \"colourbar\", \"legend\" or \"none\"", fn);
            return p;
        }
    }
    if (a.breaks.n > 0 && a.labels.n > 0 && a.breaks.n != a.labels.n) {
        cc_obj_fail(&p->obj, "%s(): breaks and labels have different lengths (%d and %d)", fn, a.breaks.n,
                    a.labels.n);
        return p;
    }
    cc_scale_opts o;
    memset(&o, 0, sizeof o);
    o.np_kind = CC_NP_GRADIENT;
    o.limits[0] = a.limits[0], o.limits[1] = a.limits[1];
    o.guide = guide;
    o.has_mid = variant == 2;
    o.midpoint = a.midpoint;
    if (dup_strings((CcStrings){ cols, ncol }, &o.values, &o.nvalues)) goto oom;
    if (variant == 0 && a.values.n > 0) {
        if (!(o.gvalues = malloc((size_t)a.values.n * sizeof *o.gvalues))) goto oom;
        memcpy(o.gvalues, a.values.v, (size_t)a.values.n * sizeof *o.gvalues);
        o.ngvalues = a.values.n;
    }
    o.nbreaks = a.breaks.n < 0 ? -1 : 0;
    if (a.breaks.n > 0) {
        if (!(o.breaks = malloc((size_t)a.breaks.n * sizeof *o.breaks))) goto oom;
        memcpy(o.breaks, a.breaks.v, (size_t)a.breaks.n * sizeof *o.breaks);
        o.nbreaks = a.breaks.n;
    }
    if (dup_strings(a.labels, &o.labels, &o.nlabels) || own_label_fn(&o, a.label_fn)) goto oom;
    if ((a.na_value && !(o.na_value = dupstr(a.na_value))) || (a.name && !(o.name = dupstr(a.name)))) goto oom;
    cc_scale_opts_free(&p->impl_->np[k]);
    p->impl_->np[k] = o;
    return p;
oom:
    cc_scale_opts_free(&o);
    cc_obj_fail(&p->obj, "out of memory in %s()", fn);
    return p;
}

static CcPlot *impl_scale_colour_gradient_(CcScaleGradientArgs a) { return set_gradient_scale(0, 1, a, "scale_colour_gradient"); }
static CcPlot *impl_scale_fill_gradient_(CcScaleGradientArgs a) { return set_gradient_scale(1, 1, a, "scale_fill_gradient"); }
static CcPlot *impl_scale_colour_gradient2_(CcScaleGradientArgs a) { return set_gradient_scale(0, 2, a, "scale_colour_gradient2"); }
static CcPlot *impl_scale_fill_gradient2_(CcScaleGradientArgs a) { return set_gradient_scale(1, 2, a, "scale_fill_gradient2"); }
static CcPlot *impl_scale_colour_gradientn_(CcScaleGradientArgs a) { return set_gradient_scale(0, 0, a, "scale_colour_gradientn"); }
static CcPlot *impl_scale_fill_gradientn_(CcScaleGradientArgs a) { return set_gradient_scale(1, 0, a, "scale_fill_gradientn"); }
static CcPlot *impl_scale_colour_continuous_(CcScaleGradientArgs a) { return set_gradient_scale(0, 1, a, "scale_colour_continuous"); }
static CcPlot *impl_scale_fill_continuous_(CcScaleGradientArgs a) { return set_gradient_scale(1, 1, a, "scale_fill_continuous"); }

/* Resolves a ColorBrewer palette for fn(); NULL with the plot failed. */
static const char *brewer_palette(CcPlot *p, const char *type, const char *palette, const char *fn)
{
    if (type && strcmp(type, "seq") && strcmp(type, "div") && strcmp(type, "qual")) {
        cc_obj_fail(&p->obj, "%s(): type must be \"seq\", \"div\" or \"qual\", not \"%s\"", fn, type);
        return NULL;
    }
    const char *name = cc_brewer_name(palette, type);
    if (!name) cc_obj_fail(&p->obj, "%s(): unknown palette \"%s\"", fn, palette ? palette : "1");
    return name;
}

static CcPlot *set_brewer_scale(int k, CcScaleBrewerArgs a, const char *fn)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    const char *name = brewer_palette(p, a.type, a.palette, fn);
    if (!name) return p;
    CcScaleManualArgs m;
    memset(&m, 0, sizeof m);
    m.name = a.name, m.limits = a.limits, m.breaks = a.breaks, m.labels = a.labels;
    m.na_value = a.na_value, m.guide = a.guide;
    m.values = (CcStrings){ (const char *const[]){ "black" }, 1 }; /* placeholder, replaced below */
    set_np_scale(k, CC_NP_MANUAL, m, fn);
    if (cc_obj_failed(&p->obj)) return p;
    cc_scale_opts *o = &p->impl_->np[k];
    for (int i = 0; i < o->nvalues; i++) free(o->values[i]);
    free(o->values);
    o->values = NULL, o->nvalues = 0;
    o->np_kind = CC_NP_BREWER;
    o->direction = a.direction ? a.direction : 1;
    if (!(o->palette = dupstr(name))) cc_obj_fail(&p->obj, "out of memory in %s()", fn);
    return p;
}

/* distiller (binned = 0) and fermenter (binned = 1) */
static CcPlot *set_distiller_scale(int k, int binned, CcScaleDistillerArgs a, const char *fn)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    const char *name = brewer_palette(p, a.type, a.palette, fn);
    if (!name) return p;
    int dir = a.direction ? a.direction : -1;
    char hex[7][8];
    const char *cols[7];
    if (!binned) { /* pal_gradient_n(pal_brewer(type, palette, direction)(7), values) */
        cc_rgba c[7];
        cc_brewer_colours(name, 7, dir, (cc_rgba){ 0, 0, 0, 0 }, c);
        for (int i = 0; i < 7; i++) {
            snprintf(hex[i], sizeof hex[i], "#%02X%02X%02X", (int)(c[i].r * 255 + 0.5), (int)(c[i].g * 255 + 0.5),
                     (int)(c[i].b * 255 + 0.5));
            cols[i] = hex[i];
        }
    }
    CcScaleGradientArgs g;
    memset(&g, 0, sizeof g);
    g.name = a.name, g.colours = (CcStrings){ cols, 7 }, g.values = binned ? (CcDoubles){ NULL, 0 } : a.values;
    g.limits[0] = a.limits[0], g.limits[1] = a.limits[1];
    g.breaks = a.breaks, g.labels = a.labels, g.na_value = a.na_value, g.label_fn = a.label_fn;
    g.guide = a.guide && !strcmp(a.guide, "coloursteps") ? NULL : a.guide;
    if (binned) { /* colours come from the bins at build time */
        for (int i = 0; i < 7; i++) cols[i] = "black";
    }
    set_gradient_scale(k, 0, g, fn);
    if (cc_obj_failed(&p->obj) || !binned) return p;
    cc_scale_opts *o = &p->impl_->np[k];
    o->np_kind = CC_NP_BINNED;
    o->direction = dir;
    if (!(o->palette = dupstr(name))) cc_obj_fail(&p->obj, "out of memory in %s()", fn);
    return p;
}

static CcPlot *impl_scale_colour_brewer_(CcScaleBrewerArgs a) { return set_brewer_scale(0, a, "scale_colour_brewer"); }
static CcPlot *impl_scale_fill_brewer_(CcScaleBrewerArgs a) { return set_brewer_scale(1, a, "scale_fill_brewer"); }
static CcPlot *impl_scale_colour_distiller_(CcScaleDistillerArgs a) { return set_distiller_scale(0, 0, a, "scale_colour_distiller"); }
static CcPlot *impl_scale_fill_distiller_(CcScaleDistillerArgs a) { return set_distiller_scale(1, 0, a, "scale_fill_distiller"); }
static CcPlot *impl_scale_colour_fermenter_(CcScaleDistillerArgs a) { return set_distiller_scale(0, 1, a, "scale_colour_fermenter"); }
static CcPlot *impl_scale_fill_fermenter_(CcScaleDistillerArgs a) { return set_distiller_scale(1, 1, a, "scale_fill_fermenter"); }

/* viridis_d (binned = -1), viridis_c (0), viridis_b (1) */
static int viridis_check(CcPlot *p, const char *option, double begin, double end, double alpha, const char *fn)
{
    int opt = cc_viridis_option(option);
    if (opt < 0) {
        cc_obj_fail(&p->obj, "%s(): unknown option \"%s\"", fn, option);
        return -1;
    }
    if (!(begin >= 0 && begin <= 1 && end >= 0 && end <= 1) || !(alpha >= 0 && alpha <= 1)) {
        cc_obj_fail(&p->obj, "%s(): begin, end and alpha must be in [0, 1]", fn);
        return -1;
    }
    return opt;
}

static void set_viridis_opts(cc_scale_opts *o, int opt, double begin, double end, double alpha, int direction)
{
    free(o->palette);
    o->palette = NULL;
    o->viridis = opt;
    o->vbegin = begin, o->vend = end, o->valpha = alpha;
    o->direction = direction ? direction : 1;
}

static CcPlot *set_viridis_d(int k, CcScaleViridisDArgs a, const char *fn)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    int opt = viridis_check(p, a.option, a.begin, a.end, a.alpha, fn);
    if (opt < 0) return p;
    CcScaleBrewerArgs b;
    memset(&b, 0, sizeof b);
    b.name = a.name, b.palette = "Blues", b.limits = a.limits, b.breaks = a.breaks, b.labels = a.labels;
    b.na_value = a.na_value, b.guide = a.guide;
    set_brewer_scale(k, b, fn);
    if (!cc_obj_failed(&p->obj)) set_viridis_opts(&p->impl_->np[k], opt, a.begin, a.end, a.alpha, a.direction);
    return p;
}

static CcPlot *set_viridis_cb(int k, int binned, CcScaleViridisCArgs a, const char *fn)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    int opt = viridis_check(p, a.option, a.begin, a.end, a.alpha, fn);
    if (opt < 0) return p;
    /* _c: pal_gradient_n(pal_viridis(...)(6), values) */
    cc_rgba c[6];
    char hex[6][10];
    const char *cols[6];
    cc_viridis_colours(opt, 6, a.begin, a.end, a.direction ? a.direction : 1, c);
    for (int i = 0; i < 6; i++) {
        snprintf(hex[i], sizeof hex[i], "#%02X%02X%02X%02X", (int)(c[i].r * 255 + 0.5), (int)(c[i].g * 255 + 0.5),
                 (int)(c[i].b * 255 + 0.5), (int)(a.alpha * 255 + 0.5));
        cols[i] = hex[i];
    }
    CcScaleGradientArgs g;
    memset(&g, 0, sizeof g);
    g.name = a.name, g.colours = (CcStrings){ cols, 6 }, g.values = binned ? (CcDoubles){ NULL, 0 } : a.values;
    g.limits[0] = a.limits[0], g.limits[1] = a.limits[1];
    g.breaks = a.breaks, g.labels = a.labels, g.na_value = a.na_value, g.label_fn = a.label_fn;
    g.guide = a.guide && !strcmp(a.guide, "coloursteps") ? NULL : a.guide;
    set_gradient_scale(k, 0, g, fn);
    if (cc_obj_failed(&p->obj) || !binned) return p;
    cc_scale_opts *o = &p->impl_->np[k];
    o->np_kind = CC_NP_BINNED;
    set_viridis_opts(o, opt, a.begin, a.end, a.alpha, a.direction);
    return p;
}

static CcPlot *impl_scale_colour_viridis_d_(CcScaleViridisDArgs a) { return set_viridis_d(0, a, "scale_colour_viridis_d"); }
static CcPlot *impl_scale_fill_viridis_d_(CcScaleViridisDArgs a) { return set_viridis_d(1, a, "scale_fill_viridis_d"); }
static CcPlot *impl_scale_colour_viridis_c_(CcScaleViridisCArgs a) { return set_viridis_cb(0, 0, a, "scale_colour_viridis_c"); }
static CcPlot *impl_scale_fill_viridis_c_(CcScaleViridisCArgs a) { return set_viridis_cb(1, 0, a, "scale_fill_viridis_c"); }
static CcPlot *impl_scale_colour_viridis_b_(CcScaleViridisCArgs a) { return set_viridis_cb(0, 1, a, "scale_colour_viridis_b"); }
static CcPlot *impl_scale_fill_viridis_b_(CcScaleViridisCArgs a) { return set_viridis_cb(1, 1, a, "scale_fill_viridis_b"); }

/* A date (datetime = 0) or date-time string; NULL or "NA" is NA. 0 on a
 * parse failure. */
static int parse_time_value(const char *s, int datetime, double *v)
{
    if (!s || !strcmp(s, "NA")) {
        *v = NAN;
        return 1;
    }
    if (!datetime) return cc_parse_date(s, v);
    if (cc_parse_datetime(s, v)) return 1;
    if (cc_parse_date(s, v)) {
        *v *= 86400;
        return 1;
    }
    return 0;
}

static CcPlot *set_date_scale(int axis, int datetime, CcScaleDateArgs a, const char *fn)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    int k;
    char u;
    const char *specs[2] = { a.date_breaks, a.date_minor_breaks };
    for (int i = 0; i < 2; i++)
        if (specs[i] && (!cc_date_width_parse(specs[i], &k, &u) || (!datetime && (u == 's' || u == 'm' || u == 'h')))) {
            cc_obj_fail(&p->obj, "%s(): invalid width \"%s\" (e.g. \"1 month\", \"5 years\"%s)", fn, specs[i],
                        datetime ? ", \"6 hours\"" : "");
            return p;
        }
    if (a.limits.n > 0 && a.limits.n != 2) {
        cc_obj_fail(&p->obj, "%s(): limits takes two values", fn);
        return p;
    }
    if (a.breaks.n > 0 && a.labels.n > 0 && a.breaks.n != a.labels.n) {
        cc_obj_fail(&p->obj, "%s(): breaks and labels have different lengths (%d and %d)", fn, a.breaks.n,
                    a.labels.n);
        return p;
    }
    cc_scale_opts o;
    memset(&o, 0, sizeof o);
    o.limits[0] = o.limits[1] = NAN;
    for (int i = 0; i < a.limits.n && i < 2; i++)
        if (!parse_time_value(a.limits.v[i], datetime, &o.limits[i])) {
            cc_obj_fail(&p->obj, "%s(): cannot parse the limit \"%s\"", fn, a.limits.v[i]);
            return p;
        }
    o.nbreaks = a.breaks.n < 0 ? -1 : 0;
    if (a.breaks.n > 0) {
        if (!(o.breaks = malloc((size_t)a.breaks.n * sizeof *o.breaks))) goto oom;
        for (int i = 0; i < a.breaks.n; i++)
            if (!parse_time_value(a.breaks.v[i], datetime, &o.breaks[i])) {
                cc_obj_fail(&p->obj, "%s(): cannot parse the break \"%s\"", fn, a.breaks.v[i]);
                cc_scale_opts_free(&o);
                return p;
            }
        o.nbreaks = a.breaks.n;
    }
    if (dup_strings(a.labels, &o.labels, &o.nlabels)) goto oom;
    if ((a.date_breaks && !(o.date_breaks = dupstr(a.date_breaks))) ||
        (a.date_minor_breaks && !(o.date_minor_breaks = dupstr(a.date_minor_breaks))) ||
        (a.date_labels && !(o.date_labels = dupstr(a.date_labels))))
        goto oom;
    set_expansion(&o, a.expand);
    if (set_scale_name(p->impl_, axis, a.name)) goto oom;
    cc_scale_opts_free(&p->impl_->pos[axis]);
    p->impl_->pos[axis] = o;
    return p;
oom:
    cc_scale_opts_free(&o);
    cc_obj_fail(&p->obj, "out of memory in %s()", fn);
    return p;
}

static CcPlot *impl_scale_x_date_(CcScaleDateArgs a) { return set_date_scale(0, 0, a, "scale_x_date"); }
static CcPlot *impl_scale_y_date_(CcScaleDateArgs a) { return set_date_scale(1, 0, a, "scale_y_date"); }
static CcPlot *impl_scale_x_datetime_(CcScaleDateArgs a) { return set_date_scale(0, 1, a, "scale_x_datetime"); }
static CcPlot *impl_scale_y_datetime_(CcScaleDateArgs a) { return set_date_scale(1, 1, a, "scale_y_datetime"); }

static CcPlot *impl_scale_x_discrete_(CcScaleDiscreteArgs a) { return set_discrete_scale(0, a, "scale_x_discrete"); }
static CcPlot *impl_scale_y_discrete_(CcScaleDiscreteArgs a) { return set_discrete_scale(1, a, "scale_y_discrete"); }

static CcPlot *impl_scale_x_continuous_(CcScaleContinuousArgs a) { return set_position_scale(0, a, "scale_x_continuous", NULL); }
static CcPlot *impl_scale_y_continuous_(CcScaleContinuousArgs a) { return set_position_scale(1, a, "scale_y_continuous", NULL); }
static CcPlot *impl_scale_x_log10_(CcScaleContinuousArgs a) { return set_position_scale(0, a, "scale_x_log10", "log10"); }
static CcPlot *impl_scale_y_log10_(CcScaleContinuousArgs a) { return set_position_scale(1, a, "scale_y_log10", "log10"); }
static CcPlot *impl_scale_x_sqrt_(CcScaleContinuousArgs a) { return set_position_scale(0, a, "scale_x_sqrt", "sqrt"); }
static CcPlot *impl_scale_y_sqrt_(CcScaleContinuousArgs a) { return set_position_scale(1, a, "scale_y_sqrt", "sqrt"); }
static CcPlot *impl_scale_x_reverse_(CcScaleContinuousArgs a) { return set_position_scale(0, a, "scale_x_reverse", "reverse"); }
static CcPlot *impl_scale_y_reverse_(CcScaleContinuousArgs a) { return set_position_scale(1, a, "scale_y_reverse", "reverse"); }

static CcPlot *impl_coord_cartesian_(CcCoordArgs a)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    cc_plot_impl *d = p->impl_;
    for (int k = 0; k < 2; k++) {
        d->xlim[k] = a.xlim[k];
        d->ylim[k] = a.ylim[k];
    }
    /* a reversed pair is accepted, as in ggplot */
    if (d->xlim[0] > d->xlim[1]) { double t = d->xlim[0]; d->xlim[0] = d->xlim[1]; d->xlim[1] = t; }
    if (d->ylim[0] > d->ylim[1]) { double t = d->ylim[0]; d->ylim[0] = d->ylim[1]; d->ylim[1] = t; }
    d->expand = a.expand != 0;
    d->flip = 0; /* a new coordinate system replaces the previous one */
    d->ratio = 0;
    d->ctrans[0] = d->ctrans[1] = CC_TRANS_IDENTITY;
    d->polar = 0;
    d->radial = 0;
    return p;
}

/* coord_fixed(ratio, xlim, ylim, expand): Cartesian with a fixed aspect. */
static CcPlot *impl_coord_fixed_(CcCoordArgs a)
{
    CcPlot *p = impl_coord_cartesian_(a);
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    if (!(a.ratio > 0) || !isfinite(a.ratio)) {
        cc_obj_fail(&p->obj, "coord_fixed(): ratio must be a positive number");
        return p;
    }
    p->impl_->ratio = a.ratio;
    return p;
}

/* coord_trans(x, y, xlim, ylim, expand): positions transformed by the
 * coordinate system, after the statistics. */
static CcPlot *impl_coord_transform_(CcCoordArgs a)
{
    CcPlot *p = impl_coord_cartesian_(a);
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    const char *names[2] = { a.x, a.y };
    for (int k = 0; k < 2; k++) {
        int t = cc_trans_parse(names[k]);
        if (t < 0) {
            cc_obj_fail(&p->obj, "%s(): unknown transformation \"%s\"",
                        a.deprecated_ ? "coord_trans" : "coord_transform", names[k]);
            return p;
        }
        p->impl_->ctrans[k] = t;
    }
    return p;
}

/* coord_polar(theta, start, direction) */
static CcPlot *impl_coord_polar_(CcCoordArgs a)
{
    CcPlot *p = impl_coord_cartesian_(a);
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    int theta = !a.theta || !strcmp(a.theta, "x") ? 1 : !strcmp(a.theta, "y") ? 2 : 0;
    if (!theta) {
        cc_obj_fail(&p->obj, "coord_polar(): theta must be \"x\" or \"y\", not \"%s\"", a.theta);
        return p;
    }
    if (!isfinite(a.start) || !isfinite(a.direction)) {
        cc_obj_fail(&p->obj, "coord_polar(): start and direction must be finite numbers");
        return p;
    }
    p->impl_->polar = theta;
    p->impl_->polar_start = a.start;
    p->impl_->polar_dir = a.direction < 0 ? -1 : a.direction > 0 ? 1 : 0; /* sign() */
    p->impl_->rarc[0] = a.start, p->impl_->rarc[1] = a.start + 2 * CC_PI_;
    p->impl_->rinner[0] = 0, p->impl_->rinner[1] = 0.4;
    return p;
}

/* coord_radial(theta, start, end, thetalim, rlim, expand, r.axis.inside,
 * inner.radius, reverse), as ggplot2's coord_radial() sets it up */
static CcPlot *impl_coord_radial_(CcCoordArgs a)
{
    int theta = !a.theta || !strcmp(a.theta, "x") ? 1 : !strcmp(a.theta, "y") ? 2 : 0;
    CcCoordArgs c = a; /* thetalim and rlim are the x / y limits */
    for (int k = 0; k < 2; k++) {
        c.xlim[k] = theta == 2 ? a.rlim[k] : a.thetalim[k];
        c.ylim[k] = theta == 2 ? a.thetalim[k] : a.rlim[k];
    }
    CcPlot *p = impl_coord_cartesian_(c);
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    if (!theta) {
        cc_obj_fail(&p->obj, "coord_radial(): theta must be \"x\" or \"y\", not \"%s\"", a.theta);
        return p;
    }
    /* .direction = -1 is the deprecated form of reverse = "theta" (ggplot2 4.0) */
    const char *rv = a.reverse ? a.reverse : a.direction == -1 ? "theta" : "none";
    int rev_theta = !strcmp(rv, "theta") || !strcmp(rv, "thetar");
    int rev_r = !strcmp(rv, "r") || !strcmp(rv, "thetar");
    if (!rev_theta && !rev_r && strcmp(rv, "none") != 0) {
        cc_obj_fail(&p->obj, "coord_radial(): reverse must be \"none\", \"theta\", \"r\" or \"thetar\", not \"%s\"",
                    rv);
        return p;
    }
    if (!isfinite(a.start) || isinf(a.end)) {
        cc_obj_fail(&p->obj, "coord_radial(): start and end must be finite numbers");
        return p;
    }
    if (!(a.inner_radius >= 0 && a.inner_radius <= 1)) {
        cc_obj_fail(&p->obj, "coord_radial(): inner_radius must be between 0 and 1");
        return p;
    }
    double arc[2] = { a.start, a.end == a.end ? a.end : a.start + 2 * CC_PI_ };
    if (arc[0] > arc[1]) arc[0] -= (floor((arc[0] - arc[1]) / (2 * CC_PI_)) + 1) * 2 * CC_PI_;
    if (rev_theta) {
        double t = arc[0];
        arc[0] = arc[1], arc[1] = t;
    }
    int inside = a.r_axis_inside == a.r_axis_inside ? a.r_axis_inside != 0
                                                    : !(fabs(arc[1] - arc[0]) >= 1.999 * CC_PI_);
    /* outside, the r axis goes on the left when the arc passes 12 or 6
     * o'clock; ggplot2's bottom placement otherwise is not supported */
    if (!inside && !cc_in_arc(0, arc) && !cc_in_arc(CC_PI_, arc)) inside = 1;
    cc_plot_impl *d = p->impl_;
    d->polar = theta;
    d->radial = 1;
    d->polar_dir = 1;
    d->rarc[0] = arc[0], d->rarc[1] = arc[1];
    d->rinner[0] = a.inner_radius * 0.4, d->rinner[1] = 0.4;
    if (rev_r) d->rinner[0] = 0.4, d->rinner[1] = a.inner_radius * 0.4;
    d->r_inside = inside;
    d->rev_theta = rev_theta;
    return p;
}

/* coord_flip(xlim, ylim, expand): Cartesian with x drawn vertically. The
 * limits still refer to the x and y scales. */
static CcPlot *impl_coord_flip_(CcCoordArgs a)
{
    CcPlot *p = impl_coord_cartesian_(a);
    if (p != &plot_sink && !cc_obj_failed(&p->obj)) p->impl_->flip = 1;
    return p;
}

static CcPlot *impl_guides_(CcGuidesArgs a)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    if (a.x.set_) p->impl_->guide_x = a.x;
    if (a.y.set_) p->impl_->guide_y = a.y;
    /* legend guides, in CC_NP_AES order (colour, fill, size, alpha, shape,
     * linetype, linewidth) */
    const CcGuide *g[7] = { a.colour.type_ ? &a.colour : &a.color, &a.fill, &a.size, &a.alpha,
                            &a.shape,  &a.linetype, &a.linewidth };
    static const char *const names[7] = { "colour", "fill", "size", "alpha", "shape", "linetype", "linewidth" };
    for (int k = 0; k < 7; k++) {
        if (!g[k]->type_) continue;
        const CcGuide *q = g[k];
        double n = (q->nrow == q->nrow ? q->nrow : 1) * (q->ncol == q->ncol ? q->ncol : 1);
        if ((q->nrow == q->nrow && !(q->nrow >= 1)) || (q->ncol == q->ncol && !(q->ncol >= 1)) || !(n > 0)) {
            cc_obj_fail(&p->obj, "guides(): %s: nrow and ncol must be at least 1", names[k]);
            return p;
        }
        if ((!strcmp(q->type_, "colourbar") || !strcmp(q->type_, "coloursteps")) &&
            (k == 2 || k == 4 || k == 5 || k == 6 || k == 3)) {
            cc_obj_fail(&p->obj, "guides(): %s: guide_%s() is for colour and fill", names[k], q->type_);
            return p;
        }
        cc_plot_impl *d = p->impl_;
        char *t = NULL;
        if (q->title) {
            size_t len = strlen(q->title) + 1;
            if (!(t = malloc(len))) {
                cc_obj_fail(&p->obj, "guides(): out of memory");
                return p;
            }
            memcpy(t, q->title, len);
        }
        free((char *)d->guide_np[k].title);
        d->guide_np[k] = *q;
        d->guide_np[k].title = t;
    }
    return p;
}

/* ------------------------------------------------------------------------ */
/* Themes                                                                    */
/* ------------------------------------------------------------------------ */

typedef void (*theme_fn)(cc_theme *, double, double, double, const cc_ink *);

/* A complete theme replaces the whole theme, as `+ theme_bw()` does. */
static CcPlot *set_theme(theme_fn fn, CcThemeBaseArgs a)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    if (a.base_size == a.base_size && !(a.base_size > 0)) {
        cc_obj_fail(&p->obj, "theme: base_size must be positive");
        return p;
    }
    cc_ink ink = { cc_rgba8(0, 0, 0, 255), cc_rgba8(255, 255, 255, 255), cc_rgba8(0x33, 0x66, 0xFF, 255) };
    const char *names[3] = { a.ink, a.paper, a.accent };
    cc_rgba *slots[3] = { &ink.ink, &ink.paper, &ink.accent };
    static const char *const what[3] = { "ink", "paper", "accent" };
    for (int k = 0; k < 3; k++)
        if (names[k] && cc_color_parse(names[k], slots[k]) != 0) {
            cc_obj_fail(&p->obj, "theme: unknown %s colour \"%s\"", what[k], names[k]);
            return p;
        }
    fn(&p->impl_->theme, a.base_size, a.base_line_size, a.base_rect_size, &ink);
    return p;
}

static CcPlot *impl_theme_grey_(CcThemeBaseArgs a) { return set_theme(cc_theme_grey, a); }

static CcPlot *impl_theme_(CcThemeArgs a)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    char err[256];
    if (cc_theme_apply(&p->impl_->theme, &a, err, sizeof err)) cc_obj_fail(&p->obj, "%s", err);
    return p;
}

static CcPlot *impl_theme_bw_(CcThemeBaseArgs a) { return set_theme(cc_theme_bw, a); }
static CcPlot *impl_theme_minimal_(CcThemeBaseArgs a) { return set_theme(cc_theme_minimal, a); }
static CcPlot *impl_theme_classic_(CcThemeBaseArgs a) { return set_theme(cc_theme_classic, a); }
static CcPlot *impl_theme_light_(CcThemeBaseArgs a) { return set_theme(cc_theme_light, a); }
static CcPlot *impl_theme_dark_(CcThemeBaseArgs a) { return set_theme(cc_theme_dark, a); }
static CcPlot *impl_theme_void_(CcThemeBaseArgs a) { return set_theme(cc_theme_void, a); }

/* ------------------------------------------------------------------------ */
/* Facets                                                                    */
/* ------------------------------------------------------------------------ */

static CcPlot *impl_facet_wrap_(CcFacetWrapArgs a)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    cc_facet_spec f;
    memset(&f, 0, sizeof f);
    char err[200];
    if (cc_facet_parse_scales(&f, a.scales, err, sizeof err) ||
        cc_facet_parse(&f, CC_FACET_WRAP, a.facets, err, sizeof err)) {
        cc_obj_fail(&p->obj, "facet_wrap(): %s", err);
        return p;
    }
    if (a.nrow < 0 || a.ncol < 0) {
        cc_obj_fail(&p->obj, "facet_wrap(): nrow and ncol must be positive");
        return p;
    }
    f.nrow = a.nrow;
    f.ncol = a.ncol;
    p->impl_->facet = f;
    return p;
}

static CcPlot *impl_facet_grid_(CcFacetGridArgs a)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink || cc_obj_failed(&p->obj)) return p;
    cc_facet_spec f;
    memset(&f, 0, sizeof f);
    char err[200];
    if (cc_facet_parse_scales(&f, a.scales, err, sizeof err) ||
        cc_facet_parse(&f, CC_FACET_GRID, a.rows, err, sizeof err)) {
        cc_obj_fail(&p->obj, "facet_grid(): %s", err);
        return p;
    }
    p->impl_->facet = f;
    return p;
}

void cc_string_free(char *s) { free(s); }

/* The SVG of the current plot (consumes a one-shot plot). */
static char *svg_of(const char *fn, int width, int height, double dpi, int text_as_paths)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink) return NULL;
    char *svg = NULL;
    if (!cc_obj_failed(&p->obj)) {
        char err[512];
        cc_fontset *fs = cc_fontset_new();
        cc_dlist dl;
        cc_dlist_init(&dl, width, height);
        if (!fs) {
            snprintf(err, sizeof err, "out of memory");
        } else if (cc_plot_record(p->impl_, dpi, fs, &dl, err, sizeof err) == 0) {
            cc_svg_opts o = { text_as_paths, 0, 0 };
            if (!(svg = cc_svg_write(&dl, fs, &o, NULL))) snprintf(err, sizeof err, "out of memory");
        }
        if (!svg) cc_obj_fail(&p->obj, "%s(): %s", fn, err);
        cc_dlist_free(&dl);
        cc_fontset_free(fs);
    }
    cc_obj_consume(&p->obj);
    return svg;
}

static char *impl_render_svg_(CcSvgArgs a) { return svg_of("render_svg", a.width, a.height, a.dpi, a.text_as_paths); }

static int impl_save_svg_(CcSvgSaveArgs a)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink) return -1;
    if (!a.path) {
        cc_obj_fail(&p->obj, "save_svg(): path is NULL");
        cc_obj_consume(&p->obj);
        return -1;
    }
    char *svg = svg_of("save_svg", a.width, a.height, a.dpi, a.text_as_paths);
    if (!svg) return -1;
    FILE *f = fopen(a.path, "wb");
    int rc = -1;
    if (f) {
        size_t n = strlen(svg);
        rc = fwrite(svg, 1, n, f) == n ? 0 : -1;
        if (fclose(f)) rc = -1;
    }
    free(svg);
    if (rc) cc_error("Plot: save_svg(): cannot write \"%s\"", a.path);
    return rc;
}

static int impl_save_pdf_(CcPdfSaveArgs a)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink) return -1;
    if (!a.path) {
        cc_obj_fail(&p->obj, "save_pdf(): path is NULL");
        cc_obj_consume(&p->obj);
        return -1;
    }
    unsigned char *pdf = NULL;
    size_t n = 0;
    if (!cc_obj_failed(&p->obj)) {
        char err[512];
        double dpi = a.dpi > 0 ? a.dpi : 96;
        cc_fontset *fs = cc_fontset_new();
        cc_dlist dl;
        cc_dlist_init(&dl, a.width, a.height);
        if (!fs) {
            snprintf(err, sizeof err, "out of memory");
        } else if (cc_plot_record(p->impl_, dpi, fs, &dl, err, sizeof err) == 0) {
            cc_pdf_opts o = { a.width * 72.0 / dpi, a.height * 72.0 / dpi };
            if (!(pdf = cc_pdf_write(&dl, fs, &o, &n))) snprintf(err, sizeof err, "out of memory");
        }
        if (!pdf) cc_obj_fail(&p->obj, "save_pdf(): %s", err);
        cc_dlist_free(&dl);
        cc_fontset_free(fs);
    }
    cc_obj_consume(&p->obj);
    if (!pdf) return -1;
    FILE *f = fopen(a.path, "wb");
    int rc = -1;
    if (f) {
        rc = fwrite(pdf, 1, n, f) == n ? 0 : -1;
        if (fclose(f)) rc = -1;
    }
    free(pdf);
    if (rc) cc_error("Plot: save_pdf(): cannot write \"%s\"", a.path);
    return rc;
}

static int write_bytes(const char *path, const void *data, size_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    int rc = fwrite(data, 1, n, f) == n ? 0 : -1;
    if (fclose(f)) rc = -1;
    return rc;
}

/* ggsave(filename, width, height, units, dpi, device) */
static int impl_ggsave_(CcGgsaveArgs a)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink) return -1;
    char err[512] = "";
    int rc = -1;
    const char *dev = a.device;
    const char *ext = a.filename ? strrchr(a.filename, '.') : NULL;
    char low[8] = "";
    if (!dev && ext && strlen(ext) < sizeof low) {
        for (size_t i = 0; ext[i + 1]; i++) low[i] = (char)tolower((unsigned char)ext[i + 1]);
        dev = low;
    }
    const char *units = a.units ? a.units : "in";
    double per_in = !strcmp(units, "in") ? 1 : !strcmp(units, "cm") ? 2.54 : !strcmp(units, "mm") ? 25.4
                  : !strcmp(units, "px") ? a.dpi : 0;
    double w = a.width == a.width ? a.width : 7 * per_in, h = a.height == a.height ? a.height : 7 * per_in;
    if (cc_obj_failed(&p->obj)) goto done;
    if (!a.filename) {
        snprintf(err, sizeof err, "filename is NULL");
    } else if (!dev || (strcmp(dev, "png") && strcmp(dev, "svg") && strcmp(dev, "pdf"))) {
        snprintf(err, sizeof err, "unknown device \"%s\" (use .png, .svg or .pdf, or .device)", dev ? dev : "");
    } else if (!(a.dpi > 0) || !isfinite(a.dpi)) {
        snprintf(err, sizeof err, "dpi must be a positive number");
    } else if (per_in == 0) {
        snprintf(err, sizeof err, "units must be \"in\", \"cm\", \"mm\" or \"px\", not \"%s\"", units);
    } else if (!(w > 0) || !(h > 0) || !isfinite(w) || !isfinite(h)) {
        snprintf(err, sizeof err, "width and height must be positive");
    } else {
        double win = w / per_in, hin = h / per_in;   /* inches */
        double pw = floor(win * a.dpi + 0.5), ph = floor(hin * a.dpi + 0.5);
        if (pw < 1 || ph < 1 || pw > 16384 || ph > 16384) {
            snprintf(err, sizeof err, "%g x %g %s at %g dpi is %.0f x %.0f pixels (1 to 16384 allowed)", w, h, units,
                     a.dpi, pw, ph);
        } else if (!strcmp(dev, "png")) {
            CcImage *img = cc_plot_render(p->impl_, (int)pw, (int)ph, a.dpi, err, sizeof err);
            if (img) {
                rc = cc_image_save_png_threads(img, a.filename, a.dpi, a.compression, p->impl_->threads);
                if (rc) snprintf(err, sizeof err, "cannot write \"%s\"", a.filename);
                cc_image_free(img);
            }
        } else {
            cc_fontset *fs = cc_fontset_new();
            cc_dlist dl;
            cc_dlist_init(&dl, (int)pw, (int)ph);
            if (!fs) {
                snprintf(err, sizeof err, "out of memory");
            } else if (cc_plot_record(p->impl_, a.dpi, fs, &dl, err, sizeof err) == 0) {
                void *bytes = NULL;
                size_t n = 0;
                if (!strcmp(dev, "svg")) {
                    cc_svg_opts o = { a.text_as_paths, win * 72, hin * 72 };
                    bytes = cc_svg_write(&dl, fs, &o, &n);
                } else {
                    cc_pdf_opts o = { win * 72, hin * 72 };
                    bytes = cc_pdf_write(&dl, fs, &o, &n);
                }
                if (!bytes) snprintf(err, sizeof err, "out of memory");
                else if ((rc = write_bytes(a.filename, bytes, n)) != 0)
                    snprintf(err, sizeof err, "cannot write \"%s\"", a.filename);
                free(bytes);
            }
            cc_dlist_free(&dl);
            cc_fontset_free(fs);
        }
    }
    if (rc && err[0]) cc_obj_fail(&p->obj, "ggsave(): %s", err);
done:
    cc_obj_consume(&p->obj);
    return rc;
}

static int impl_save_png(const char *path, int width, int height)
{
    CcPlot *p = cc_plot_self();
    if (p == &plot_sink) return -1;
    if (!path) {
        cc_obj_fail(&p->obj, "save_png(): path is NULL");
        cc_obj_consume(&p->obj);
        return -1;
    }
    int threads = p->impl_->threads;                   /* (the plot may be gone below) */
    CcImage *img = impl_render_dpi(width, height, 96); /* consumes a one-shot plot */
    if (!img) return -1;
    int rc = cc_image_save_png_threads(img, path, 0, -1, threads);
    cc_image_free(img);
    /* a write failure is reported but leaves a kept plot usable */
    if (rc) cc_error("Plot: save_png(): cannot write \"%s\"", path);
    return rc;
}
