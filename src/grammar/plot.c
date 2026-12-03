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

/* String fields of CyLayerArgs that the layer owns. */
#define LAYER_STRINGS(X) X(stat) X(position) X(colour) X(color) X(fill) X(linetype) \
                         X(label) X(fontface) X(closed) X(outlier_colour)         \
                         X(outlier_color) X(outlier_fill) X(kernel) X(bw_rule)    \
                         X(scale) X(outline_type) X(method) X(formula)            \
                         X(direction) X(sides) X(rule) X(contour_var) X(orientation) \
                         X(quantile_colour) X(quantile_color) X(quantile_linetype) \
                         X(whisker_colour) X(whisker_color) X(whisker_linetype)   \
                         X(staple_colour) X(staple_color) X(staple_linetype)      \
                         X(median_colour) X(median_color) X(median_linetype)      \
                         X(box_colour) X(box_color) X(box_linetype)               \
                         X(border_colour) X(border_color) X(text_colour) X(text_color) \
                         X(arrow_fill)

/* CyDoubles parameters, copied like the strings */
#define LAYER_VECTORS(X) X(breaks) X(h) X(quantiles)
#define OWN_VECTOR(f) p->f = own_doubles(p->f);
#define FREE_VECTOR(f) free((double *)p->f.v);

static CyDoubles own_doubles(CyDoubles d)
{
    double *v = NULL;
    if (d.v && d.n > 0 && (v = malloc((size_t)d.n * sizeof *v))) memcpy(v, d.v, (size_t)d.n * sizeof *v);
    return (CyDoubles){ v, v ? d.n : 0 };
}

static void layer_params_own(CyLayerArgs *p)
{
#define X(f) p->f = dupstr(p->f);
    LAYER_STRINGS(X)
#undef X
    if (!p->colour && p->color) p->colour = dupstr(p->color);
    if (!p->outlier_colour && p->outlier_color) p->outlier_colour = dupstr(p->outlier_color);
    memset(&p->mapping, 0, sizeof p->mapping); /* held in cy_layer.mapping */
    p->data = NULL;                             /* held in cy_layer.data */
    /* vectors (cy_c compound literals live only as long as the caller's block) */
    LAYER_VECTORS(OWN_VECTOR)
}

static void layer_params_free(CyLayerArgs *p)
{
#define X(f) free((char *)p->f);
    LAYER_STRINGS(X)
#undef X
    LAYER_VECTORS(FREE_VECTOR)
}

void cy_layer_free(cy_layer *l);
void cy_layer_free(cy_layer *l)
{
    cy_aes_free(&l->mapping);
    layer_params_free(&l->params);
    if (l->data) cy_df_free(l->data);
    memset(l, 0, sizeof *l);
}

/* ------------------------------------------------------------------------ */
/* Type                                                                      */
/* ------------------------------------------------------------------------ */

static void plot_destroy(CyObj *o)
{
    CyPlot *p = (CyPlot *)o;
    cy_plot_impl *d = p->impl_;
    if (d) {
        if (d->data) cy_df_free(d->data);
        cy_aes_free(&d->mapping);
        cy_labeller_free(d->facet.labeller);
        free(d->facet.labeller);
        for (int i = 0; i < d->nlayers; i++) cy_layer_free(&d->layers[i]);
        free(d->layers);
        free(d->title);
        free(d->subtitle);
        free(d->caption);
        free(d->tag);
        for (int i = 0; i < CY_A_COUNT; i++) free(d->aes_label[i]);
        free(d->scale_name[0]);
        free(d->scale_name[1]);
        free(d->scale_name[2]);
        cy_scale_opts_free(&d->pos[0]);
        cy_scale_opts_free(&d->pos[1]);
        cy_scale_opts_free(&d->pos[2]);
        for (int k = 0; k < 7; k++) cy_scale_opts_free(&d->np[k]);
        for (int k = 0; k < 7; k++) free((char *)d->guide_np[k].title);
        free(d);
    }
    free(p);
}

CY_DEFINE_TOP_SLOT(plot_top)
static CyPlot plot_sink;
#define CY_PLOT_SINK (&plot_sink)

static CyPlot *plot_bind(CyPlot *self) { return (CyPlot *)cy_obj_bind(&self->obj); }

#define M(r, n, p, t) CY_TRAP_FN(CY_PLOT_TYPE, r, n, p, t)
CY_PLOT_METHODS(M)
#undef M

static CyPlot *impl_keep(void);
static CyPlot *impl_threads(int n);
static CyPlot *impl_geom_point_(CyLayerArgs a);
static CyPlot *impl_geom_line_(CyLayerArgs a);
static CyPlot *impl_geom_path_(CyLayerArgs a);
static CyPlot *impl_geom_col_(CyLayerArgs a);
static CyPlot *impl_geom_bar_(CyLayerArgs a);
static CyPlot *impl_geom_histogram_(CyLayerArgs a);
static CyPlot *impl_geom_area_(CyLayerArgs a);
static CyPlot *impl_geom_text_(CyLayerArgs a);
static CyPlot *impl_geom_label_(CyLayerArgs a);
static CyPlot *impl_geom_hline_(CyLayerArgs a);
static CyPlot *impl_geom_vline_(CyLayerArgs a);
static CyPlot *impl_geom_abline_(CyLayerArgs a);
static CyPlot *impl_geom_boxplot_(CyLayerArgs a);
static CyPlot *impl_geom_density_(CyLayerArgs a);
static CyPlot *impl_geom_violin_(CyLayerArgs a);
static CyPlot *impl_geom_ribbon_(CyLayerArgs a);
static CyPlot *impl_geom_smooth_(CyLayerArgs a);
static CyPlot *impl_geom_errorbar_(CyLayerArgs a);
static CyPlot *impl_geom_linerange_(CyLayerArgs a);
static CyPlot *impl_geom_pointrange_(CyLayerArgs a);
static CyPlot *impl_geom_crossbar_(CyLayerArgs a);
static CyPlot *impl_geom_segment_(CyLayerArgs a);
static CyPlot *impl_geom_rect_(CyLayerArgs a);
static CyPlot *impl_geom_step_(CyLayerArgs a);
static CyPlot *impl_geom_freqpoly_(CyLayerArgs a);
static CyPlot *impl_geom_jitter_(CyLayerArgs a);
static CyPlot *impl_geom_tile_(CyLayerArgs a);
static CyPlot *impl_geom_raster_(CyLayerArgs a);
static CyPlot *impl_geom_rug_(CyLayerArgs a);
static CyPlot *impl_geom_contour_(CyLayerArgs a);
static CyPlot *impl_geom_density_2d_(CyLayerArgs a);
static CyPlot *impl_geom_bin_2d_(CyLayerArgs a);
static CyPlot *impl_geom_hex_(CyLayerArgs a);
static CyPlot *impl_geom_polygon_(CyLayerArgs a);
static CyPlot *impl_geom_surface_(CyLayerArgs a);
static CyPlot *impl_labs_(CyLabsArgs a);
static CyPlot *impl_xlab_(CyLabelArg a);
static CyPlot *impl_scale_x_continuous_(CyScaleContinuousArgs a);
static CyPlot *impl_scale_y_continuous_(CyScaleContinuousArgs a);
static CyPlot *impl_scale_z_continuous_(CyScaleContinuousArgs a);
static CyPlot *impl_zlim(double lo, double hi);
static CyPlot *impl_scale_x_log10_(CyScaleContinuousArgs a);
static CyPlot *impl_scale_y_log10_(CyScaleContinuousArgs a);
static CyPlot *impl_scale_x_sqrt_(CyScaleContinuousArgs a);
static CyPlot *impl_scale_y_sqrt_(CyScaleContinuousArgs a);
static CyPlot *impl_scale_x_reverse_(CyScaleContinuousArgs a);
static CyPlot *impl_scale_y_reverse_(CyScaleContinuousArgs a);

static CyPlot *impl_scale_x_discrete_(CyScaleDiscreteArgs a);
static CyPlot *impl_scale_y_discrete_(CyScaleDiscreteArgs a);
static CyPlot *impl_scale_x_date_(CyScaleDateArgs a);
static CyPlot *impl_scale_y_date_(CyScaleDateArgs a);
static CyPlot *impl_scale_x_datetime_(CyScaleDateArgs a);
static CyPlot *impl_scale_y_datetime_(CyScaleDateArgs a);
static CyPlot *impl_scale_colour_viridis_d_(CyScaleViridisDArgs a);
static CyPlot *impl_scale_fill_viridis_d_(CyScaleViridisDArgs a);
static CyPlot *impl_scale_colour_viridis_c_(CyScaleViridisCArgs a);
static CyPlot *impl_scale_fill_viridis_c_(CyScaleViridisCArgs a);
static CyPlot *impl_scale_colour_viridis_b_(CyScaleViridisCArgs a);
static CyPlot *impl_scale_fill_viridis_b_(CyScaleViridisCArgs a);
static CyPlot *impl_scale_colour_brewer_(CyScaleBrewerArgs a);
static CyPlot *impl_scale_fill_brewer_(CyScaleBrewerArgs a);
static CyPlot *impl_scale_colour_distiller_(CyScaleDistillerArgs a);
static CyPlot *impl_scale_fill_distiller_(CyScaleDistillerArgs a);
static CyPlot *impl_scale_colour_fermenter_(CyScaleDistillerArgs a);
static CyPlot *impl_scale_fill_fermenter_(CyScaleDistillerArgs a);
static CyPlot *impl_scale_colour_gradient_(CyScaleGradientArgs a);
static CyPlot *impl_scale_fill_gradient_(CyScaleGradientArgs a);
static CyPlot *impl_scale_colour_gradient2_(CyScaleGradientArgs a);
static CyPlot *impl_scale_fill_gradient2_(CyScaleGradientArgs a);
static CyPlot *impl_scale_colour_gradientn_(CyScaleGradientArgs a);
static CyPlot *impl_scale_fill_gradientn_(CyScaleGradientArgs a);
static CyPlot *impl_scale_colour_continuous_(CyScaleGradientArgs a);
static CyPlot *impl_scale_fill_continuous_(CyScaleGradientArgs a);
static CyPlot *impl_scale_colour_manual_(CyScaleManualArgs a);
static CyPlot *impl_scale_fill_manual_(CyScaleManualArgs a);
static CyPlot *impl_scale_size_manual_(CyScaleManualArgs a);
static CyPlot *impl_scale_shape_manual_(CyScaleManualArgs a);
static CyPlot *impl_scale_linetype_manual_(CyScaleManualArgs a);
static CyPlot *impl_scale_alpha_manual_(CyScaleManualArgs a);
static CyPlot *impl_scale_linewidth_manual_(CyScaleManualArgs a);
static CyPlot *impl_scale_colour_identity_(CyScaleManualArgs a);
static CyPlot *impl_scale_fill_identity_(CyScaleManualArgs a);
static CyPlot *impl_scale_size_identity_(CyScaleManualArgs a);
static CyPlot *impl_scale_shape_identity_(CyScaleManualArgs a);
static CyPlot *impl_scale_linetype_identity_(CyScaleManualArgs a);
static CyPlot *impl_scale_alpha_identity_(CyScaleManualArgs a);
static CyPlot *impl_scale_linewidth_identity_(CyScaleManualArgs a);
static CyPlot *impl_ylab_(CyLabelArg a);
static CyPlot *impl_ggtitle_(CyTitleArgs a);
static CyPlot *impl_annotate_(CyAnnotateArgs a);
static CyPlot *impl_coord_cartesian_(CyCoordArgs a);
static CyPlot *impl_coord_flip_(CyCoordArgs a);
static CyPlot *impl_coord_fixed_(CyCoordArgs a);
static CyPlot *impl_coord_transform_(CyCoordArgs a);
static CyPlot *impl_coord_polar_(CyCoordArgs a);
static CyPlot *impl_coord_3d_(CyCoord3dArgs a);
#define CY_PI_ 3.14159265358979323846
static CyPlot *impl_coord_radial_(CyCoordArgs a);
static CyPlot *impl_guides_(CyGuidesArgs a);
static CyPlot *impl_theme_grey_(CyThemeBaseArgs a);
static CyPlot *impl_theme_(CyThemeArgs a);
static CyPlot *impl_theme_bw_(CyThemeBaseArgs a);
static CyPlot *impl_theme_minimal_(CyThemeBaseArgs a);
static CyPlot *impl_theme_classic_(CyThemeBaseArgs a);
static CyPlot *impl_theme_light_(CyThemeBaseArgs a);
static CyPlot *impl_theme_dark_(CyThemeBaseArgs a);
static CyPlot *impl_theme_void_(CyThemeBaseArgs a);
static CyPlot *impl_facet_wrap_(CyFacetWrapArgs a);
static CyPlot *impl_facet_grid_(CyFacetGridArgs a);
static CyImage *impl_render(int width, int height);
static CyImage *impl_render_dpi(int width, int height, double dpi);
static int impl_save_png(const char *path, int width, int height);
static char *impl_render_svg_(CySvgArgs a);
static int impl_save_svg_(CySvgSaveArgs a);
static int impl_save_pdf_(CyPdfSaveArgs a);
static int impl_ggsave_(CyGgsaveArgs a);

typedef struct { CY_PLOT_METHODS(CY_METHOD_MEMBER) } CyPlotMethods;
static const CyPlotMethods plot_live = { CY_PLOT_METHODS(CY_LIVE_ENTRY) };
static const CyPlotMethods plot_traps = { CY_PLOT_METHODS(CY_TRAP_ENTRY) };

cy_type CY_PLOT_TYPE = {
    "Plot", PLOT_MAGIC, plot_top, plot_destroy,
    offsetof(CyPlot, keep), sizeof(CyPlotMethods),
    &plot_live, &plot_traps, &plot_sink.obj,
};
static CyPlot plot_sink = {
    .obj = { .magic_ = PLOT_MAGIC, .refs_ = 1 << 29, .failed_ = 1, .type_ = &CY_PLOT_TYPE },
    .bind = plot_bind,
    CY_PLOT_METHODS(CY_SINK_ENTRY)
};

/* The current plot (or the sink), for method implementations. */
CyPlot *cy_plot_self(void);
CyPlot *cy_plot_self(void) { return (CyPlot *)cy_obj_self(&CY_PLOT_TYPE); }

static CyPlot *impl_keep(void) { return (CyPlot *)cy_obj_keep_current(&CY_PLOT_TYPE); }

/* threads(n): threads for rendering this plot; 0 (the default) is one per
 * processor, 1 renders on the calling thread only. The output is the same
 * for every count. */
static CyPlot *impl_threads(int n)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    if (n < 0) {
        cy_obj_fail(&p->obj, "threads(): n must be 0 (one per processor) or more");
        return p;
    }
    p->impl_->threads = n;
    return p;
}

/* ------------------------------------------------------------------------ */
/* Construction                                                              */
/* ------------------------------------------------------------------------ */

CyPlot *cy_cyplot_(CyPlotArgs a)
{
    CyPlot *p = calloc(1, sizeof *p);
    cy_plot_impl *d = calloc(1, sizeof *d);
    if (!p || !d) {
        free(p);
        free(d);
        cy_error("Plot: out of memory");
        return &plot_sink;
    }
    cy_obj_init(&p->obj, &CY_PLOT_TYPE);
    p->bind = plot_bind;
    p->impl_ = d;
    d->mapping = cy_aes_copy(&a.mapping);
    d->xlim[0] = d->xlim[1] = d->ylim[0] = d->ylim[1] = CY_NA;
    cy_scale_opts_free(&d->pos[0]); /* clears, with NA limits */
    cy_scale_opts_free(&d->pos[1]);
    cy_scale_opts_free(&d->pos[2]);
    for (int k = 0; k < 7; k++) cy_scale_opts_free(&d->np[k]);
    d->expand = 1;
    cy_theme_grey(&d->theme, 11, CY_NA, CY_NA, NULL);
    cy_obj_push(&p->obj);
    if (a.data) {
        if (!cy_obj_is(&a.data->obj, &CY_DATAFRAME_TYPE)) {
            cy_obj_fail(&p->obj, "cyplot(): data is not a data frame");
        } else {
            cy_obj_retain(&a.data->obj); /* owns an ephemeral one, shares a kept one */
            d->data = a.data;
            if (cyplot_failed(a.data))
                cy_obj_fail(&p->obj, "cyplot(): the data frame has an error");
        }
    }
    return p;
}

void cyplot_free(CyPlot *p)
{
    if (p) cy_obj_release(&p->obj);
}

/* Adds a layer (used by the geom_* methods). Returns NULL on failure. */
cy_layer *cy_plot_add_layer(CyPlot *p, const struct cy_geom *geom, const struct cy_stat *stat,
                            const struct cy_position *pos, const CyLayerArgs *args);
/* Checks arrow() and rewrites it with static strings and the length in
 * inches. 0, or -1 with `err` set. */
static int arrow_check(CyArrow *a, char *err, size_t errsz)
{
    if (!a->set_) return 0;
    static const char *const ENDS[3] = { "first", "last", "both" }, *const TYPES[2] = { "open", "closed" };
    static const char *const UNITS[6] = { "inches", "in", "cm", "mm", "pt", "points" };
    static const double PER_INCH[6] = { 1, 1, 2.54, 25.4, 72.27, 72.27 };
    const char *e = NULL, *t = NULL;
    for (int k = 0; k < 3; k++)
        if (strcmp(a->ends ? a->ends : "last", ENDS[k]) == 0) e = ENDS[k];
    for (int k = 0; k < 2; k++)
        if (strcmp(a->type ? a->type : "open", TYPES[k]) == 0) t = TYPES[k];
    int u = -1;
    for (int k = 0; k < 6; k++)
        if (strcmp(a->units ? a->units : "inches", UNITS[k]) == 0) u = k;
    if (!e) {
        snprintf(err, errsz, "ends must be \"last\", \"first\" or \"both\", not \"%s\"", a->ends);
        return -1;
    }
    if (!t) {
        snprintf(err, errsz, "type must be \"open\" or \"closed\", not \"%s\"", a->type);
        return -1;
    }
    if (u < 0) {
        snprintf(err, errsz, "units must be \"inches\", \"cm\", \"mm\" or \"pt\", not \"%s\"", a->units);
        return -1;
    }
    if (!(a->length >= 0) || !(a->angle == a->angle)) {
        snprintf(err, errsz, "length must be zero or more, and angle a number");
        return -1;
    }
    a->ends = e, a->type = t, a->units = "inches";
    a->length /= PER_INCH[u];
    return 0;
}

cy_layer *cy_plot_add_layer(CyPlot *p, const struct cy_geom *geom, const struct cy_stat *stat,
                            const struct cy_position *pos, const CyLayerArgs *args)
{
    cy_plot_impl *d = p->impl_;
    CyArrow arw = args->arrow;
    char aerr[160];
    if (arrow_check(&arw, aerr, sizeof aerr)) {
        cy_obj_fail(&p->obj, "geom_%s(.arrow): %s", geom->name, aerr);
        return NULL;
    }
    if (d->nlayers == d->cap) {
        int ncap = d->cap ? d->cap * 2 : 4;
        cy_layer *nl = realloc(d->layers, (size_t)ncap * sizeof *nl);
        if (!nl) {
            cy_obj_fail(&p->obj, "out of memory adding a layer");
            return NULL;
        }
        d->layers = nl;
        d->cap = ncap;
    }
    cy_layer *l = &d->layers[d->nlayers++];
    memset(l, 0, sizeof *l);
    l->geom = geom;
    l->stat = stat;
    l->position = pos;
    l->pos = cy_pos_params_default();
    l->params = *args;
    l->params.arrow = arw;
    layer_params_own(&l->params);
    l->mapping = cy_aes_copy(&args->mapping);
    if (args->data) {
        cy_obj_retain(&args->data->obj);
        l->data = args->data;
    }
    return l;
}

/* ------------------------------------------------------------------------ */
/* Layers                                                                    */
/* ------------------------------------------------------------------------ */

/* Adds a layer for geom `g` to the current plot. */
static CyPlot *add_geom(const cy_geom *g, CyLayerArgs a)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    const cy_stat *stat = a.stat ? cy_stat_find(a.stat) : g->stat;
    if (!stat) {
        cy_obj_fail(&p->obj, "geom_%s(.stat): unknown stat \"%s\"", g->name, a.stat);
        return p;
    }
    cy_pos_params pp = cy_pos_params_default();
    const cy_position *pos = g->position;
    if (a.position) {
        char e[160];
        if (!(pos = cy_position_parse(a.position, &pp, e, sizeof e))) {
            cy_obj_fail(&p->obj, "geom_%s(): %s", g->name, e);
            return p;
        }
    }
    if (a.data && (!cy_obj_is(&a.data->obj, &CY_DATAFRAME_TYPE) || cyplot_failed(a.data))) {
        cy_obj_fail(&p->obj, "geom_%s(.data): invalid or failed data frame", g->name);
        return p;
    }
    if (g->no_inherit) a.inherit_aes = 0; /* reference lines never inherit */
    cy_layer *l = cy_plot_add_layer(p, g, stat, pos, &a);
    if (l) l->pos = pp;
    return p;
}

/* annotate(geom, ...): the given positions become the layer's own data
 * (one column per position, mapped to it), as ggplot2's annotate() does */
static CyPlot *impl_annotate_(CyAnnotateArgs a)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    const cy_geom *g = a.geom ? cy_geom_find(a.geom) : NULL;
    if (!g) {
        cy_obj_fail(&p->obj, "annotate(): unknown geom \"%s\"", a.geom ? a.geom : "");
        return p;
    }
    struct {
        const char *name;
        double one;
        CyDoubles many;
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
        cy_obj_fail(&p->obj, "annotate(): no position given (.x, .y, .xmin, ...)");
        return p;
    }
    for (int k = 0; k <= 8; k++) {
        int l = k < 8 ? len[k] : nlab;
        if (l > 1 && l != n) {
            cy_obj_fail(&p->obj, "annotate(): unequal parameter lengths: %s has %d values, others %d",
                        k < 8 ? pos[k].name : "label", l, n);
            return p;
        }
    }
    CyDataFrame *df = cy_df_alloc();
    double *col = malloc((size_t)n * sizeof *col);
    const char **scol = malloc((size_t)n * sizeof *scol);
    int bad = !df || !col || !scol;
    CyLayerArgs l = CY_LAYER_ARGS();
    const char **slot[8] = { &l.mapping.x,    &l.mapping.y,    &l.mapping.xmin, &l.mapping.xmax,
                             &l.mapping.ymin, &l.mapping.ymax, &l.mapping.xend, &l.mapping.yend };
    for (int k = 0; k < 8 && !bad; k++) {
        if (!len[k]) continue;
        for (int i = 0; i < n; i++) col[i] = val[k][len[k] == 1 ? 0 : i];
        bad = cy_df_add_num(df, pos[k].name, col, n) != 0;
        *slot[k] = pos[k].name;
    }
    if (!bad && nlab) {
        for (int i = 0; i < n; i++) scol[i] = labels[nlab == 1 ? 0 : i];
        bad = cy_df_add_str(df, "label", scol, n) != 0;
        l.mapping.label = "label";
    }
    free(col);
    free(scol);
    if (bad) {
        if (df) cy_obj_release(&df->obj);
        cy_obj_fail(&p->obj, "annotate(): out of memory");
        return p;
    }
    /* the constants, as geom parameters */
    l.alpha = a.alpha, l.size = a.size, l.linewidth = a.linewidth, l.stroke = a.stroke, l.shape = a.shape;
    l.hjust = a.hjust, l.vjust = a.vjust, l.angle = a.angle, l.lineheight = a.lineheight;
    l.label_padding = a.label_padding, l.label_r = a.label_r, l.label_size = a.label_size;
    l.colour = a.colour, l.color = a.color, l.fill = a.fill, l.linetype = a.linetype;
    l.fontface = a.fontface, l.na_rm = a.na_rm;
    l.arrow = a.arrow, l.arrow_fill = a.arrow_fill;
    l.data = df;
    l.inherit_aes = 0;
    l.show_legend = 0;
    /* a new frame has no references: the layer's is the only one */
    if (!cy_plot_add_layer(p, g, &CY_STAT_IDENTITY, &CY_POS_IDENTITY, &l)) cy_obj_release(&df->obj);
    return p;
}

static CyPlot *impl_geom_point_(CyLayerArgs a) { return add_geom(&CY_GEOM_POINT, a); }
static CyPlot *impl_geom_line_(CyLayerArgs a) { return add_geom(&CY_GEOM_LINE, a); }
static CyPlot *impl_geom_path_(CyLayerArgs a) { return add_geom(&CY_GEOM_PATH, a); }
static CyPlot *impl_geom_col_(CyLayerArgs a) { return add_geom(&CY_GEOM_COL, a); }
static CyPlot *impl_geom_bar_(CyLayerArgs a) { return add_geom(&CY_GEOM_BAR, a); }
static CyPlot *impl_geom_histogram_(CyLayerArgs a) { return add_geom(&CY_GEOM_HISTOGRAM, a); }
static CyPlot *impl_geom_area_(CyLayerArgs a) { return add_geom(&CY_GEOM_AREA, a); }
static CyPlot *impl_geom_text_(CyLayerArgs a) { return add_geom(&CY_GEOM_TEXT, a); }
static CyPlot *impl_geom_label_(CyLayerArgs a) { return add_geom(&CY_GEOM_LABEL, a); }
static CyPlot *impl_geom_hline_(CyLayerArgs a) { return add_geom(&CY_GEOM_HLINE, a); }
static CyPlot *impl_geom_vline_(CyLayerArgs a) { return add_geom(&CY_GEOM_VLINE, a); }
static CyPlot *impl_geom_abline_(CyLayerArgs a) { return add_geom(&CY_GEOM_ABLINE, a); }
static CyPlot *impl_geom_boxplot_(CyLayerArgs a) { return add_geom(&CY_GEOM_BOXPLOT, a); }
static CyPlot *impl_geom_density_(CyLayerArgs a) { return add_geom(&CY_GEOM_DENSITY, a); }
static CyPlot *impl_geom_violin_(CyLayerArgs a) { return add_geom(&CY_GEOM_VIOLIN, a); }
static CyPlot *impl_geom_ribbon_(CyLayerArgs a) { return add_geom(&CY_GEOM_RIBBON, a); }
static CyPlot *impl_geom_smooth_(CyLayerArgs a) { return add_geom(&CY_GEOM_SMOOTH, a); }
static CyPlot *impl_geom_errorbar_(CyLayerArgs a) { return add_geom(&CY_GEOM_ERRORBAR, a); }
static CyPlot *impl_geom_linerange_(CyLayerArgs a) { return add_geom(&CY_GEOM_LINERANGE, a); }
static CyPlot *impl_geom_pointrange_(CyLayerArgs a) { return add_geom(&CY_GEOM_POINTRANGE, a); }
static CyPlot *impl_geom_crossbar_(CyLayerArgs a) { return add_geom(&CY_GEOM_CROSSBAR, a); }
static CyPlot *impl_geom_segment_(CyLayerArgs a) { return add_geom(&CY_GEOM_SEGMENT, a); }
static CyPlot *impl_geom_rect_(CyLayerArgs a) { return add_geom(&CY_GEOM_RECT, a); }
static CyPlot *impl_geom_step_(CyLayerArgs a) { return add_geom(&CY_GEOM_STEP, a); }
static CyPlot *impl_geom_tile_(CyLayerArgs a) { return add_geom(&CY_GEOM_TILE, a); }
static CyPlot *impl_geom_raster_(CyLayerArgs a) { return add_geom(&CY_GEOM_RASTER, a); }
static CyPlot *impl_geom_rug_(CyLayerArgs a) { return add_geom(&CY_GEOM_RUG, a); }
static CyPlot *impl_geom_contour_(CyLayerArgs a) { return add_geom(&CY_GEOM_CONTOUR, a); }
static CyPlot *impl_geom_density_2d_(CyLayerArgs a) { return add_geom(&CY_GEOM_DENSITY_2D, a); }
static CyPlot *impl_geom_bin_2d_(CyLayerArgs a) { return add_geom(&CY_GEOM_BIN_2D, a); }
static CyPlot *impl_geom_hex_(CyLayerArgs a) { return add_geom(&CY_GEOM_HEX, a); }
static CyPlot *impl_geom_polygon_(CyLayerArgs a) { return add_geom(&CY_GEOM_POLYGON, a); }
static CyPlot *impl_geom_surface_(CyLayerArgs a) { return add_geom(&CY_GEOM_SURFACE, a); }
/* geom_jitter: points with position_jitter(width, height) */
static CyPlot *impl_geom_jitter_(CyLayerArgs a)
{
    int wh = a.width == a.width || a.height == a.height;
    if (a.position && wh) {
        CyPlot *p = cy_plot_self();
        if (p != &plot_sink && !cy_obj_failed(&p->obj))
            cy_obj_fail(&p->obj, "geom_jitter(): specify either .position or .width/.height");
        return p;
    }
    if (!a.position)
        a.position = cy_position_("jitter", CY_POSITION_ARGS(.width = a.width, .height = a.height));
    return add_geom(&CY_GEOM_POINT, a);
}

static CyPlot *impl_geom_freqpoly_(CyLayerArgs a)
{
    if (a.pad == -1 && (!a.stat || strcmp(a.stat, "bin") == 0)) a.pad = 1; /* ggplot2: pad = TRUE */
    return add_geom(&CY_GEOM_FREQPOLY, a);
}

/* ------------------------------------------------------------------------ */
/* Rendering                                                                 */
/* ------------------------------------------------------------------------ */

static CyImage *impl_render_dpi(int width, int height, double dpi)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink) return NULL;
    CyImage *img = NULL;
    if (!cy_obj_failed(&p->obj)) {
        char err[512];
        img = cy_plot_render(p->impl_, width, height, dpi, err, sizeof err);
        if (!img) cy_obj_fail(&p->obj, "%s", err);
    }
    cy_obj_consume(&p->obj); /* a one-shot (not kept) plot ends here */
    return img;
}

static CyImage *impl_render(int width, int height) { return impl_render_dpi(width, height, 96); }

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

static CyPlot *impl_labs_(CyLabsArgs a)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    cy_plot_impl *d = p->impl_;
    set_label(&d->title, a.title);
    set_label(&d->subtitle, a.subtitle);
    set_label(&d->caption, a.caption);
    set_label(&d->tag, a.tag);
    set_label(&d->aes_label[CY_A_X], a.x);
    set_label(&d->aes_label[CY_A_Y], a.y);
    set_label(&d->aes_label[CY_A_Z], a.z);
    set_label(&d->aes_label[CY_A_COLOUR], a.colour ? a.colour : a.color);
    set_label(&d->aes_label[CY_A_FILL], a.fill);
    set_label(&d->aes_label[CY_A_SIZE], a.size);
    set_label(&d->aes_label[CY_A_SHAPE], a.shape);
    set_label(&d->aes_label[CY_A_ALPHA], a.alpha);
    set_label(&d->aes_label[CY_A_LINETYPE], a.linetype);
    set_label(&d->aes_label[CY_A_LINEWIDTH], a.linewidth);
    return p;
}

static CyPlot *impl_xlab_(CyLabelArg a)
{
    CyLabsArgs l;
    memset(&l, 0, sizeof l);
    l.x = a.label ? a.label : "";
    return impl_labs_(l);
}

static CyPlot *impl_ylab_(CyLabelArg a)
{
    CyLabsArgs l;
    memset(&l, 0, sizeof l);
    l.y = a.label ? a.label : "";
    return impl_labs_(l);
}

static CyPlot *impl_ggtitle_(CyTitleArgs a)
{
    CyLabsArgs l;
    memset(&l, 0, sizeof l);
    l.title = a.label ? a.label : "";
    l.subtitle = a.subtitle;
    return impl_labs_(l);
}

/* ------------------------------------------------------------------------ */
/* Coordinates                                                               */
/* ------------------------------------------------------------------------ */

/* CY_NP_AES order (grammar/build.c): colour, fill, size, alpha, shape,
 * linetype, linewidth */
static const cy_aes_id CY_NP_AES_LIST[7] = { CY_A_COLOUR, CY_A_FILL, CY_A_SIZE, CY_A_ALPHA,
                                             CY_A_SHAPE, CY_A_LINETYPE, CY_A_LINEWIDTH };

/* Owned copies of a string vector (n <= 0: none). 0, or -1 out of memory. */
static int dup_strings(CyStrings s, char ***out, int *n)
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

static int set_scale_name(cy_plot_impl *d, int axis, const char *name)
{
    if (!name) return 0;
    char *nm = dupstr(name);
    if (!nm) return -1;
    free(d->scale_name[axis]);
    d->scale_name[axis] = nm;
    return 0;
}

/* An owned copy of a label formatter. 0, or -1 out of memory. */
static int own_label_fn(cy_scale_opts *o, CyLabelFn f)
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

static void set_expansion(cy_scale_opts *o, CyExpansion e)
{
    if (!e.set_) return;
    o->has_expand = 1;
    for (int k = 0; k < 2; k++) o->mult[k] = e.mult[k], o->add[k] = e.add[k];
}

/* scale_*_continuous(): axis 0 = x, 1 = y; `forced` is the transform of
 * the scale_*_log10() & co shortcuts (NULL: from the arguments). The new
 * scale replaces the axis's previous one, as in ggplot2. */
static CyPlot *set_position_scale(int axis, CyScaleContinuousArgs a, const char *fn, const char *forced)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    const char *tn = forced ? forced : a.transform ? a.transform : a.trans;
    int t = cy_trans_parse(tn);
    if (t < 0) {
        cy_obj_fail(&p->obj, "%s(.transform): unknown transform \"%s\" (use \"identity\", \"log10\", \"sqrt\" or "
                             "\"reverse\")", fn, tn);
        return p;
    }
    if (a.breaks.n > 0 && a.labels.n > 0 && a.breaks.n != a.labels.n) {
        cy_obj_fail(&p->obj, "%s(.labels): breaks and labels have different lengths (%d and %d)", fn, a.breaks.n,
                    a.labels.n);
        return p;
    }
    cy_plot_impl *d = p->impl_;
    cy_scale_opts o;
    memset(&o, 0, sizeof o);
    o.trans = (cy_trans)t;
    o.fn = fn;
    o.limits[0] = a.limits[0], o.limits[1] = a.limits[1];
    o.nbreaks = a.breaks.n < 0 ? -1 : 0;
    if (a.breaks.n > 0 && a.breaks.v) {
        if (!(o.breaks = malloc((size_t)a.breaks.n * sizeof *o.breaks))) goto oom;
        memcpy(o.breaks, a.breaks.v, (size_t)a.breaks.n * sizeof *o.breaks);
        o.nbreaks = a.breaks.n;
    }
    if (dup_strings(a.labels, &o.labels, &o.nlabels) || own_label_fn(&o, a.label_fn)) goto oom;
    set_expansion(&o, a.expand);
    char serr[200];
    if (cy_sec_axis_set(&o.sec, &a.sec_axis, serr, sizeof serr)) {
        cy_scale_opts_free(&o);
        cy_obj_fail(&p->obj, "%s(.sec_axis): %s", fn, serr);
        return p;
    }
    if (set_scale_name(d, axis, a.name)) goto oom;
    cy_scale_opts_free(&d->pos[axis]);
    d->pos[axis] = o;
    return p;
oom:
    cy_scale_opts_free(&o);
    cy_obj_fail(&p->obj, "out of memory in %s()", fn);
    return p;
}

static CyPlot *set_discrete_scale(int axis, CyScaleDiscreteArgs a, const char *fn)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    int nb = a.breaks.n > 0 ? a.breaks.n : a.limits.n > 0 ? a.limits.n : 0;
    if (a.labels.n > 0 && nb > 0 && a.labels.n != nb) {
        cy_obj_fail(&p->obj, "%s(.labels): breaks and labels have different lengths (%d and %d)", fn, nb, a.labels.n);
        return p;
    }
    cy_plot_impl *d = p->impl_;
    cy_scale_opts o;
    memset(&o, 0, sizeof o);
    o.fn = fn;
    o.limits[0] = o.limits[1] = NAN;
    if (dup_strings(a.limits, &o.dlimits, &o.ndlimits) || dup_strings(a.breaks, &o.dbreaks, &o.ndbreaks) ||
        dup_strings(a.labels, &o.labels, &o.nlabels))
        goto oom;
    if (o.ndlimits < 0) o.ndlimits = 0;
    set_expansion(&o, a.expand);
    if (set_scale_name(d, axis, a.name)) goto oom;
    cy_scale_opts_free(&d->pos[axis]);
    d->pos[axis] = o;
    return p;
oom:
    cy_scale_opts_free(&o);
    cy_obj_fail(&p->obj, "out of memory in %s()", fn);
    return p;
}

/* scale_*_manual() / scale_*_identity() on non-position scale k (in
 * CY_NP_AES order). */
static CyPlot *set_np_scale(int k, int kind, CyScaleManualArgs a, const char *fn)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    cy_aes_id aes = CY_NP_AES_LIST[k];
    if (kind == CY_NP_MANUAL && a.values.n <= 0) {
        cy_obj_fail(&p->obj, "%s(.values): values are required", fn);
        return p;
    }
    if (a.guide && strcmp(a.guide, "legend") && strcmp(a.guide, "none")) {
        cy_obj_fail(&p->obj, "%s(.guide): guide must be \"legend\" or \"none\", not \"%s\"", fn, a.guide);
        return p;
    }
    for (int i = 0; i < a.values.n; i++) {
        cy_np_val v;
        if (cy_np_parse(aes, a.values.v[i], &v)) {
            cy_obj_fail(&p->obj, "%s(.values): unknown colour \"%s\"", fn, a.values.v[i]);
            return p;
        }
    }
    int nb = a.breaks.n > 0 ? a.breaks.n : a.limits.n > 0 ? a.limits.n : 0;
    if (a.labels.n > 0 && nb > 0 && a.labels.n != nb) {
        cy_obj_fail(&p->obj, "%s(.labels): breaks and labels have different lengths (%d and %d)", fn, nb, a.labels.n);
        return p;
    }
    cy_scale_opts o;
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
    cy_scale_opts_free(&p->impl_->np[k]);
    p->impl_->np[k] = o;
    return p;
oom:
    cy_scale_opts_free(&o);
    cy_obj_fail(&p->obj, "out of memory in %s()", fn);
    return p;
}

static CyPlot *impl_scale_colour_manual_(CyScaleManualArgs a) { return set_np_scale(0, CY_NP_MANUAL, a, "scale_colour_manual"); }
static CyPlot *impl_scale_fill_manual_(CyScaleManualArgs a) { return set_np_scale(1, CY_NP_MANUAL, a, "scale_fill_manual"); }
static CyPlot *impl_scale_size_manual_(CyScaleManualArgs a) { return set_np_scale(2, CY_NP_MANUAL, a, "scale_size_manual"); }
static CyPlot *impl_scale_shape_manual_(CyScaleManualArgs a) { return set_np_scale(4, CY_NP_MANUAL, a, "scale_shape_manual"); }
static CyPlot *impl_scale_linetype_manual_(CyScaleManualArgs a) { return set_np_scale(5, CY_NP_MANUAL, a, "scale_linetype_manual"); }
static CyPlot *impl_scale_alpha_manual_(CyScaleManualArgs a) { return set_np_scale(3, CY_NP_MANUAL, a, "scale_alpha_manual"); }
static CyPlot *impl_scale_linewidth_manual_(CyScaleManualArgs a) { return set_np_scale(6, CY_NP_MANUAL, a, "scale_linewidth_manual"); }
static CyPlot *impl_scale_colour_identity_(CyScaleManualArgs a) { return set_np_scale(0, CY_NP_IDENTITY, a, "scale_colour_identity"); }
static CyPlot *impl_scale_fill_identity_(CyScaleManualArgs a) { return set_np_scale(1, CY_NP_IDENTITY, a, "scale_fill_identity"); }
static CyPlot *impl_scale_size_identity_(CyScaleManualArgs a) { return set_np_scale(2, CY_NP_IDENTITY, a, "scale_size_identity"); }
static CyPlot *impl_scale_shape_identity_(CyScaleManualArgs a) { return set_np_scale(4, CY_NP_IDENTITY, a, "scale_shape_identity"); }
static CyPlot *impl_scale_linetype_identity_(CyScaleManualArgs a) { return set_np_scale(5, CY_NP_IDENTITY, a, "scale_linetype_identity"); }
static CyPlot *impl_scale_alpha_identity_(CyScaleManualArgs a) { return set_np_scale(3, CY_NP_IDENTITY, a, "scale_alpha_identity"); }
static CyPlot *impl_scale_linewidth_identity_(CyScaleManualArgs a) { return set_np_scale(6, CY_NP_IDENTITY, a, "scale_linewidth_identity"); }

/* scale_*_gradient() & co on colour (k = 0) or fill (k = 1): variant 1
 * (low/high), 2 (low/mid/high around midpoint) or n (colours at values). */
static CyPlot *set_gradient_scale(int k, int variant, CyScaleGradientArgs a, const char *fn)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    const char *def1[2] = { "#132B43", "#56B1F7" }, *def2[3] = { "#832424", "white", "#3A3A98" };
    const char *cols[64];
    int ncol = 0;
    CyStrings given = a.colours.n > 0 ? a.colours : a.colors;
    if (variant == 1) {
        cols[0] = a.low ? a.low : def1[0], cols[1] = a.high ? a.high : def1[1], ncol = 2;
    } else if (variant == 2) {
        cols[0] = a.low ? a.low : def2[0], cols[1] = a.mid ? a.mid : def2[1];
        cols[2] = a.high ? a.high : def2[2], ncol = 3;
    } else {
        if (given.n <= 0) {
            cy_obj_fail(&p->obj, "%s(.colours): colours are required", fn);
            return p;
        }
        ncol = given.n < 64 ? given.n : 64;
        for (int i = 0; i < ncol; i++) cols[i] = given.v[i];
        if (a.values.n > 0 && a.values.n != ncol) {
            cy_obj_fail(&p->obj, "%s(.values): values and colours have different lengths", fn);
            return p;
        }
    }
    for (int i = 0; i < ncol; i++) {
        cy_np_val v;
        if (cy_np_parse(CY_A_COLOUR, cols[i], &v)) {
            cy_obj_fail(&p->obj, "%s(.colours): unknown colour \"%s\"", fn, cols[i]);
            return p;
        }
    }
    int guide = 0;
    if (a.guide) {
        if (!strcmp(a.guide, "none")) guide = -1;
        else if (!strcmp(a.guide, "legend")) guide = 1;
        else if (strcmp(a.guide, "colourbar") && strcmp(a.guide, "colorbar")) {
            cy_obj_fail(&p->obj, "%s(.guide): guide must be \"colourbar\", \"legend\" or \"none\"", fn);
            return p;
        }
    }
    if (a.breaks.n > 0 && a.labels.n > 0 && a.breaks.n != a.labels.n) {
        cy_obj_fail(&p->obj, "%s(.labels): breaks and labels have different lengths (%d and %d)", fn, a.breaks.n,
                    a.labels.n);
        return p;
    }
    cy_scale_opts o;
    memset(&o, 0, sizeof o);
    o.np_kind = CY_NP_GRADIENT;
    o.limits[0] = a.limits[0], o.limits[1] = a.limits[1];
    o.guide = guide;
    o.has_mid = variant == 2;
    o.midpoint = a.midpoint;
    if (dup_strings((CyStrings){ cols, ncol }, &o.values, &o.nvalues)) goto oom;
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
    cy_scale_opts_free(&p->impl_->np[k]);
    p->impl_->np[k] = o;
    return p;
oom:
    cy_scale_opts_free(&o);
    cy_obj_fail(&p->obj, "out of memory in %s()", fn);
    return p;
}

static CyPlot *impl_scale_colour_gradient_(CyScaleGradientArgs a) { return set_gradient_scale(0, 1, a, "scale_colour_gradient"); }
static CyPlot *impl_scale_fill_gradient_(CyScaleGradientArgs a) { return set_gradient_scale(1, 1, a, "scale_fill_gradient"); }
static CyPlot *impl_scale_colour_gradient2_(CyScaleGradientArgs a) { return set_gradient_scale(0, 2, a, "scale_colour_gradient2"); }
static CyPlot *impl_scale_fill_gradient2_(CyScaleGradientArgs a) { return set_gradient_scale(1, 2, a, "scale_fill_gradient2"); }
static CyPlot *impl_scale_colour_gradientn_(CyScaleGradientArgs a) { return set_gradient_scale(0, 0, a, "scale_colour_gradientn"); }
static CyPlot *impl_scale_fill_gradientn_(CyScaleGradientArgs a) { return set_gradient_scale(1, 0, a, "scale_fill_gradientn"); }
static CyPlot *impl_scale_colour_continuous_(CyScaleGradientArgs a) { return set_gradient_scale(0, 1, a, "scale_colour_continuous"); }
static CyPlot *impl_scale_fill_continuous_(CyScaleGradientArgs a) { return set_gradient_scale(1, 1, a, "scale_fill_continuous"); }

/* Resolves a ColorBrewer palette for fn(); NULL with the plot failed. */
static const char *brewer_palette(CyPlot *p, const char *type, const char *palette, const char *fn)
{
    if (type && strcmp(type, "seq") && strcmp(type, "div") && strcmp(type, "qual")) {
        cy_obj_fail(&p->obj, "%s(.type): type must be \"seq\", \"div\" or \"qual\", not \"%s\"", fn, type);
        return NULL;
    }
    const char *name = cy_brewer_name(palette, type);
    if (!name) cy_obj_fail(&p->obj, "%s(.palette): unknown palette \"%s\"", fn, palette ? palette : "1");
    return name;
}

static CyPlot *set_brewer_scale(int k, CyScaleBrewerArgs a, const char *fn)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    const char *name = brewer_palette(p, a.type, a.palette, fn);
    if (!name) return p;
    CyScaleManualArgs m;
    memset(&m, 0, sizeof m);
    m.name = a.name, m.limits = a.limits, m.breaks = a.breaks, m.labels = a.labels;
    m.na_value = a.na_value, m.guide = a.guide;
    m.values = (CyStrings){ (const char *const[]){ "black" }, 1 }; /* placeholder, replaced below */
    set_np_scale(k, CY_NP_MANUAL, m, fn);
    if (cy_obj_failed(&p->obj)) return p;
    cy_scale_opts *o = &p->impl_->np[k];
    for (int i = 0; i < o->nvalues; i++) free(o->values[i]);
    free(o->values);
    o->values = NULL, o->nvalues = 0;
    o->np_kind = CY_NP_BREWER;
    o->direction = a.direction ? a.direction : 1;
    if (!(o->palette = dupstr(name))) cy_obj_fail(&p->obj, "out of memory in %s()", fn);
    return p;
}

/* distiller (binned = 0) and fermenter (binned = 1) */
static CyPlot *set_distiller_scale(int k, int binned, CyScaleDistillerArgs a, const char *fn)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    const char *name = brewer_palette(p, a.type, a.palette, fn);
    if (!name) return p;
    int dir = a.direction ? a.direction : -1;
    char hex[7][8];
    const char *cols[7];
    if (!binned) { /* pal_gradient_n(pal_brewer(type, palette, direction)(7), values) */
        cy_rgba c[7];
        cy_brewer_colours(name, 7, dir, (cy_rgba){ 0, 0, 0, 0 }, c);
        for (int i = 0; i < 7; i++) {
            snprintf(hex[i], sizeof hex[i], "#%02X%02X%02X", (int)(c[i].r * 255 + 0.5), (int)(c[i].g * 255 + 0.5),
                     (int)(c[i].b * 255 + 0.5));
            cols[i] = hex[i];
        }
    }
    CyScaleGradientArgs g;
    memset(&g, 0, sizeof g);
    g.name = a.name, g.colours = (CyStrings){ cols, 7 }, g.values = binned ? (CyDoubles){ NULL, 0 } : a.values;
    g.limits[0] = a.limits[0], g.limits[1] = a.limits[1];
    g.breaks = a.breaks, g.labels = a.labels, g.na_value = a.na_value, g.label_fn = a.label_fn;
    g.guide = a.guide && !strcmp(a.guide, "coloursteps") ? NULL : a.guide;
    if (binned) { /* colours come from the bins at build time */
        for (int i = 0; i < 7; i++) cols[i] = "black";
    }
    set_gradient_scale(k, 0, g, fn);
    if (cy_obj_failed(&p->obj) || !binned) return p;
    cy_scale_opts *o = &p->impl_->np[k];
    o->np_kind = CY_NP_BINNED;
    o->direction = dir;
    if (!(o->palette = dupstr(name))) cy_obj_fail(&p->obj, "out of memory in %s()", fn);
    return p;
}

static CyPlot *impl_scale_colour_brewer_(CyScaleBrewerArgs a) { return set_brewer_scale(0, a, "scale_colour_brewer"); }
static CyPlot *impl_scale_fill_brewer_(CyScaleBrewerArgs a) { return set_brewer_scale(1, a, "scale_fill_brewer"); }
static CyPlot *impl_scale_colour_distiller_(CyScaleDistillerArgs a) { return set_distiller_scale(0, 0, a, "scale_colour_distiller"); }
static CyPlot *impl_scale_fill_distiller_(CyScaleDistillerArgs a) { return set_distiller_scale(1, 0, a, "scale_fill_distiller"); }
static CyPlot *impl_scale_colour_fermenter_(CyScaleDistillerArgs a) { return set_distiller_scale(0, 1, a, "scale_colour_fermenter"); }
static CyPlot *impl_scale_fill_fermenter_(CyScaleDistillerArgs a) { return set_distiller_scale(1, 1, a, "scale_fill_fermenter"); }

/* viridis_d (binned = -1), viridis_c (0), viridis_b (1) */
static int viridis_check(CyPlot *p, const char *option, double begin, double end, double alpha, const char *fn)
{
    int opt = cy_viridis_option(option);
    if (opt < 0) {
        cy_obj_fail(&p->obj, "%s(.option): unknown option \"%s\"", fn, option);
        return -1;
    }
    if (!(begin >= 0 && begin <= 1 && end >= 0 && end <= 1) || !(alpha >= 0 && alpha <= 1)) {
        cy_obj_fail(&p->obj, "%s(): begin, end and alpha must be in [0, 1]", fn);
        return -1;
    }
    return opt;
}

static void set_viridis_opts(cy_scale_opts *o, int opt, double begin, double end, double alpha, int direction)
{
    free(o->palette);
    o->palette = NULL;
    o->viridis = opt;
    o->vbegin = begin, o->vend = end, o->valpha = alpha;
    o->direction = direction ? direction : 1;
}

static CyPlot *set_viridis_d(int k, CyScaleViridisDArgs a, const char *fn)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    int opt = viridis_check(p, a.option, a.begin, a.end, a.alpha, fn);
    if (opt < 0) return p;
    CyScaleBrewerArgs b;
    memset(&b, 0, sizeof b);
    b.name = a.name, b.palette = "Blues", b.limits = a.limits, b.breaks = a.breaks, b.labels = a.labels;
    b.na_value = a.na_value, b.guide = a.guide;
    set_brewer_scale(k, b, fn);
    if (!cy_obj_failed(&p->obj)) set_viridis_opts(&p->impl_->np[k], opt, a.begin, a.end, a.alpha, a.direction);
    return p;
}

static CyPlot *set_viridis_cb(int k, int binned, CyScaleViridisCArgs a, const char *fn)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    int opt = viridis_check(p, a.option, a.begin, a.end, a.alpha, fn);
    if (opt < 0) return p;
    /* _c: pal_gradient_n(pal_viridis(...)(6), values) */
    cy_rgba c[6];
    char hex[6][10];
    const char *cols[6];
    cy_viridis_colours(opt, 6, a.begin, a.end, a.direction ? a.direction : 1, c);
    for (int i = 0; i < 6; i++) {
        snprintf(hex[i], sizeof hex[i], "#%02X%02X%02X%02X", (int)(c[i].r * 255 + 0.5), (int)(c[i].g * 255 + 0.5),
                 (int)(c[i].b * 255 + 0.5), (int)(a.alpha * 255 + 0.5));
        cols[i] = hex[i];
    }
    CyScaleGradientArgs g;
    memset(&g, 0, sizeof g);
    g.name = a.name, g.colours = (CyStrings){ cols, 6 }, g.values = binned ? (CyDoubles){ NULL, 0 } : a.values;
    g.limits[0] = a.limits[0], g.limits[1] = a.limits[1];
    g.breaks = a.breaks, g.labels = a.labels, g.na_value = a.na_value, g.label_fn = a.label_fn;
    g.guide = a.guide && !strcmp(a.guide, "coloursteps") ? NULL : a.guide;
    set_gradient_scale(k, 0, g, fn);
    if (cy_obj_failed(&p->obj) || !binned) return p;
    cy_scale_opts *o = &p->impl_->np[k];
    o->np_kind = CY_NP_BINNED;
    set_viridis_opts(o, opt, a.begin, a.end, a.alpha, a.direction);
    return p;
}

static CyPlot *impl_scale_colour_viridis_d_(CyScaleViridisDArgs a) { return set_viridis_d(0, a, "scale_colour_viridis_d"); }
static CyPlot *impl_scale_fill_viridis_d_(CyScaleViridisDArgs a) { return set_viridis_d(1, a, "scale_fill_viridis_d"); }
static CyPlot *impl_scale_colour_viridis_c_(CyScaleViridisCArgs a) { return set_viridis_cb(0, 0, a, "scale_colour_viridis_c"); }
static CyPlot *impl_scale_fill_viridis_c_(CyScaleViridisCArgs a) { return set_viridis_cb(1, 0, a, "scale_fill_viridis_c"); }
static CyPlot *impl_scale_colour_viridis_b_(CyScaleViridisCArgs a) { return set_viridis_cb(0, 1, a, "scale_colour_viridis_b"); }
static CyPlot *impl_scale_fill_viridis_b_(CyScaleViridisCArgs a) { return set_viridis_cb(1, 1, a, "scale_fill_viridis_b"); }

/* A date (datetime = 0) or date-time string; NULL or "NA" is NA. 0 on a
 * parse failure. */
static int parse_time_value(const char *s, int datetime, double *v)
{
    if (!s || !strcmp(s, "NA")) {
        *v = NAN;
        return 1;
    }
    if (!datetime) return cy_parse_date(s, v);
    if (cy_parse_datetime(s, v)) return 1;
    if (cy_parse_date(s, v)) {
        *v *= 86400;
        return 1;
    }
    return 0;
}

static CyPlot *set_date_scale(int axis, int datetime, CyScaleDateArgs a, const char *fn)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    int k;
    char u;
    const char *specs[2] = { a.date_breaks, a.date_minor_breaks };
    for (int i = 0; i < 2; i++)
        if (specs[i] && (!cy_date_width_parse(specs[i], &k, &u) || (!datetime && (u == 's' || u == 'm' || u == 'h')))) {
            cy_obj_fail(&p->obj, "%s(.%s): invalid width \"%s\" (e.g. \"1 month\", \"5 years\"%s)", fn, i ? "date_minor_breaks" : "date_breaks", specs[i],
                        datetime ? ", \"6 hours\"" : "");
            return p;
        }
    if (a.limits.n > 0 && a.limits.n != 2) {
        cy_obj_fail(&p->obj, "%s(.limits): limits takes two values", fn);
        return p;
    }
    if (a.breaks.n > 0 && a.labels.n > 0 && a.breaks.n != a.labels.n) {
        cy_obj_fail(&p->obj, "%s(.labels): breaks and labels have different lengths (%d and %d)", fn, a.breaks.n,
                    a.labels.n);
        return p;
    }
    cy_scale_opts o;
    memset(&o, 0, sizeof o);
    o.limits[0] = o.limits[1] = NAN;
    for (int i = 0; i < a.limits.n && i < 2; i++)
        if (!parse_time_value(a.limits.v[i], datetime, &o.limits[i])) {
            cy_obj_fail(&p->obj, "%s(.limits): cannot parse the limit \"%s\"", fn, a.limits.v[i]);
            return p;
        }
    o.nbreaks = a.breaks.n < 0 ? -1 : 0;
    if (a.breaks.n > 0) {
        if (!(o.breaks = malloc((size_t)a.breaks.n * sizeof *o.breaks))) goto oom;
        for (int i = 0; i < a.breaks.n; i++)
            if (!parse_time_value(a.breaks.v[i], datetime, &o.breaks[i])) {
                cy_obj_fail(&p->obj, "%s(.breaks): cannot parse the break \"%s\"", fn, a.breaks.v[i]);
                cy_scale_opts_free(&o);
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
    cy_scale_opts_free(&p->impl_->pos[axis]);
    p->impl_->pos[axis] = o;
    return p;
oom:
    cy_scale_opts_free(&o);
    cy_obj_fail(&p->obj, "out of memory in %s()", fn);
    return p;
}

static CyPlot *impl_scale_x_date_(CyScaleDateArgs a) { return set_date_scale(0, 0, a, "scale_x_date"); }
static CyPlot *impl_scale_y_date_(CyScaleDateArgs a) { return set_date_scale(1, 0, a, "scale_y_date"); }
static CyPlot *impl_scale_x_datetime_(CyScaleDateArgs a) { return set_date_scale(0, 1, a, "scale_x_datetime"); }
static CyPlot *impl_scale_y_datetime_(CyScaleDateArgs a) { return set_date_scale(1, 1, a, "scale_y_datetime"); }

static CyPlot *impl_scale_x_discrete_(CyScaleDiscreteArgs a) { return set_discrete_scale(0, a, "scale_x_discrete"); }
static CyPlot *impl_scale_y_discrete_(CyScaleDiscreteArgs a) { return set_discrete_scale(1, a, "scale_y_discrete"); }

static CyPlot *impl_scale_x_continuous_(CyScaleContinuousArgs a) { return set_position_scale(0, a, "scale_x_continuous", NULL); }
static CyPlot *impl_scale_y_continuous_(CyScaleContinuousArgs a) { return set_position_scale(1, a, "scale_y_continuous", NULL); }
/* the z scale of coord_3d(): a third position scale (no secondary axis) */
static CyPlot *impl_scale_z_continuous_(CyScaleContinuousArgs a)
{
    if (a.sec_axis.set_) {
        CyPlot *p = cy_plot_self();
        if (p != &plot_sink && !cy_obj_failed(&p->obj))
            cy_obj_fail(&p->obj, "scale_z_continuous(.sec_axis): the z axis has no secondary axis");
        return p;
    }
    return set_position_scale(2, a, "scale_z_continuous", NULL);
}

/* zlim(lo, hi): the z scale's limits, as ggplot2's xlim() sets x's */
static CyPlot *impl_zlim(double lo, double hi)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    p->impl_->pos[2].limits[0] = lo < hi ? lo : hi;
    p->impl_->pos[2].limits[1] = lo < hi ? hi : lo;
    if (!p->impl_->pos[2].fn) p->impl_->pos[2].fn = "zlim";
    return p;
}
static CyPlot *impl_scale_x_log10_(CyScaleContinuousArgs a) { return set_position_scale(0, a, "scale_x_log10", "log10"); }
static CyPlot *impl_scale_y_log10_(CyScaleContinuousArgs a) { return set_position_scale(1, a, "scale_y_log10", "log10"); }
static CyPlot *impl_scale_x_sqrt_(CyScaleContinuousArgs a) { return set_position_scale(0, a, "scale_x_sqrt", "sqrt"); }
static CyPlot *impl_scale_y_sqrt_(CyScaleContinuousArgs a) { return set_position_scale(1, a, "scale_y_sqrt", "sqrt"); }
static CyPlot *impl_scale_x_reverse_(CyScaleContinuousArgs a) { return set_position_scale(0, a, "scale_x_reverse", "reverse"); }
static CyPlot *impl_scale_y_reverse_(CyScaleContinuousArgs a) { return set_position_scale(1, a, "scale_y_reverse", "reverse"); }

static CyPlot *impl_coord_cartesian_(CyCoordArgs a)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    cy_plot_impl *d = p->impl_;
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
    d->ctrans[0] = d->ctrans[1] = CY_TRANS_IDENTITY;
    d->polar = 0;
    d->radial = 0;
    d->c3d = 0;
    return p;
}

/* coord_3d(): persp()'s view; the box spans the data, unexpanded */
static CyPlot *impl_coord_3d_(CyCoord3dArgs a)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    double nums[7] = { a.theta, a.phi, a.r, a.d, a.expand, a.ltheta, a.lphi };
    static const char *const names[7] = { "theta", "phi", "r", "d", "expand", "ltheta", "lphi" };
    for (int k = 0; k < 7; k++)
        if (!isfinite(nums[k])) {
            cy_obj_fail(&p->obj, "coord_3d(.%s): %s must be a finite number", names[k], names[k]);
            return p;
        }
    if (!(a.r > 0) || !(a.d > 0)) {
        cy_obj_fail(&p->obj, "coord_3d(.%s): %s must be positive", a.r > 0 ? "d" : "r", a.r > 0 ? "d" : "r");
        return p;
    }
    if (a.shade == a.shade && !(a.shade >= 0)) {
        cy_obj_fail(&p->obj, "coord_3d(.shade): shade must be zero or more (NA: no shading)");
        return p;
    }
    CyCoordArgs none = CY_COORD_ARGS();
    none.expand = 0;
    impl_coord_cartesian_(none);
    cy_plot_impl *d = p->impl_;
    d->c3d = 1;
    d->view3d = (cy_view3d_params){ .theta = a.theta, .phi = a.phi, .r = a.r, .d = a.d, .scale = a.scale != 0,
                                    .expand = a.expand, .ltheta = a.ltheta, .lphi = a.lphi, .shade = a.shade,
                                    .box = a.box != 0, .axes = a.axes != 0 };
    return p;
}

/* coord_fixed(ratio, xlim, ylim, expand): Cartesian with a fixed aspect. */
static CyPlot *impl_coord_fixed_(CyCoordArgs a)
{
    CyPlot *p = impl_coord_cartesian_(a);
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    if (!(a.ratio > 0) || !isfinite(a.ratio)) {
        cy_obj_fail(&p->obj, "coord_fixed(.ratio): ratio must be a positive number");
        return p;
    }
    p->impl_->ratio = a.ratio;
    return p;
}

/* coord_trans(x, y, xlim, ylim, expand): positions transformed by the
 * coordinate system, after the statistics. */
static CyPlot *impl_coord_transform_(CyCoordArgs a)
{
    CyPlot *p = impl_coord_cartesian_(a);
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    const char *names[2] = { a.x, a.y };
    for (int k = 0; k < 2; k++) {
        int t = cy_trans_parse(names[k]);
        if (t < 0) {
            cy_obj_fail(&p->obj, "%s(): unknown transformation \"%s\"",
                        a.deprecated_ ? "coord_trans" : "coord_transform", names[k]);
            return p;
        }
        p->impl_->ctrans[k] = t;
    }
    return p;
}

/* coord_polar(theta, start, direction) */
static CyPlot *impl_coord_polar_(CyCoordArgs a)
{
    CyPlot *p = impl_coord_cartesian_(a);
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    int theta = !a.theta || !strcmp(a.theta, "x") ? 1 : !strcmp(a.theta, "y") ? 2 : 0;
    if (!theta) {
        cy_obj_fail(&p->obj, "coord_polar(.theta): theta must be \"x\" or \"y\", not \"%s\"", a.theta);
        return p;
    }
    if (!isfinite(a.start) || !isfinite(a.direction)) {
        cy_obj_fail(&p->obj, "coord_polar(.start, .direction): start and direction must be finite numbers");
        return p;
    }
    p->impl_->polar = theta;
    p->impl_->polar_start = a.start;
    p->impl_->polar_dir = a.direction < 0 ? -1 : a.direction > 0 ? 1 : 0; /* sign() */
    p->impl_->rarc[0] = a.start, p->impl_->rarc[1] = a.start + 2 * CY_PI_;
    p->impl_->rinner[0] = 0, p->impl_->rinner[1] = 0.4;
    return p;
}

/* coord_radial(theta, start, end, thetalim, rlim, expand, r.axis.inside,
 * inner.radius, reverse), as ggplot2's coord_radial() sets it up */
static CyPlot *impl_coord_radial_(CyCoordArgs a)
{
    int theta = !a.theta || !strcmp(a.theta, "x") ? 1 : !strcmp(a.theta, "y") ? 2 : 0;
    CyCoordArgs c = a; /* thetalim and rlim are the x / y limits */
    for (int k = 0; k < 2; k++) {
        c.xlim[k] = theta == 2 ? a.rlim[k] : a.thetalim[k];
        c.ylim[k] = theta == 2 ? a.thetalim[k] : a.rlim[k];
    }
    CyPlot *p = impl_coord_cartesian_(c);
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    if (!theta) {
        cy_obj_fail(&p->obj, "coord_radial(.theta): theta must be \"x\" or \"y\", not \"%s\"", a.theta);
        return p;
    }
    /* .direction = -1 is the deprecated form of reverse = "theta" (ggplot2 4.0) */
    const char *rv = a.reverse ? a.reverse : a.direction == -1 ? "theta" : "none";
    int rev_theta = !strcmp(rv, "theta") || !strcmp(rv, "thetar");
    int rev_r = !strcmp(rv, "r") || !strcmp(rv, "thetar");
    if (!rev_theta && !rev_r && strcmp(rv, "none") != 0) {
        cy_obj_fail(&p->obj, "coord_radial(.reverse): reverse must be \"none\", \"theta\", \"r\" or \"thetar\", not \"%s\"",
                    rv);
        return p;
    }
    if (!isfinite(a.start) || isinf(a.end)) {
        cy_obj_fail(&p->obj, "coord_radial(.start, .end): start and end must be finite numbers");
        return p;
    }
    if (!(a.inner_radius >= 0 && a.inner_radius <= 1)) {
        cy_obj_fail(&p->obj, "coord_radial(.inner_radius): inner_radius must be between 0 and 1");
        return p;
    }
    double arc[2] = { a.start, a.end == a.end ? a.end : a.start + 2 * CY_PI_ };
    if (arc[0] > arc[1]) arc[0] -= (floor((arc[0] - arc[1]) / (2 * CY_PI_)) + 1) * 2 * CY_PI_;
    if (rev_theta) {
        double t = arc[0];
        arc[0] = arc[1], arc[1] = t;
    }
    int inside = a.r_axis_inside == a.r_axis_inside ? a.r_axis_inside != 0
                                                    : !(fabs(arc[1] - arc[0]) >= 1.999 * CY_PI_);
    /* outside, the r axis goes on the left when the arc passes 12 or 6
     * o'clock; ggplot2's bottom placement otherwise is not supported */
    if (!inside && !cy_in_arc(0, arc) && !cy_in_arc(CY_PI_, arc)) inside = 1;
    cy_plot_impl *d = p->impl_;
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
static CyPlot *impl_coord_flip_(CyCoordArgs a)
{
    CyPlot *p = impl_coord_cartesian_(a);
    if (p != &plot_sink && !cy_obj_failed(&p->obj)) p->impl_->flip = 1;
    return p;
}

static CyPlot *impl_guides_(CyGuidesArgs a)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    if (a.x.set_) p->impl_->guide_x = a.x;
    if (a.y.set_) p->impl_->guide_y = a.y;
    /* legend guides, in CY_NP_AES order (colour, fill, size, alpha, shape,
     * linetype, linewidth) */
    const CyGuide *g[7] = { a.colour.type_ ? &a.colour : &a.color, &a.fill, &a.size, &a.alpha,
                            &a.shape,  &a.linetype, &a.linewidth };
    static const char *const names[7] = { "colour", "fill", "size", "alpha", "shape", "linetype", "linewidth" };
    for (int k = 0; k < 7; k++) {
        if (!g[k]->type_) continue;
        const CyGuide *q = g[k];
        double n = (q->nrow == q->nrow ? q->nrow : 1) * (q->ncol == q->ncol ? q->ncol : 1);
        if ((q->nrow == q->nrow && !(q->nrow >= 1)) || (q->ncol == q->ncol && !(q->ncol >= 1)) || !(n > 0)) {
            cy_obj_fail(&p->obj, "guides(): %s: nrow and ncol must be at least 1", names[k]);
            return p;
        }
        if ((!strcmp(q->type_, "colourbar") || !strcmp(q->type_, "coloursteps")) &&
            (k == 2 || k == 4 || k == 5 || k == 6 || k == 3)) {
            cy_obj_fail(&p->obj, "guides(): %s: guide_%s() is for colour and fill", names[k], q->type_);
            return p;
        }
        cy_plot_impl *d = p->impl_;
        char *t = NULL;
        if (q->title) {
            size_t len = strlen(q->title) + 1;
            if (!(t = malloc(len))) {
                cy_obj_fail(&p->obj, "guides(): out of memory");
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

typedef void (*theme_fn)(cy_theme *, double, double, double, const cy_ink *);

/* A complete theme replaces the whole theme, as `+ theme_bw()` does. */
static CyPlot *set_theme(theme_fn fn, CyThemeBaseArgs a, const char *call)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    if (a.base_size == a.base_size && !(a.base_size > 0)) {
        cy_obj_fail(&p->obj, "%s(.base_size): base_size must be positive", call);
        return p;
    }
    cy_ink ink = { cy_rgba8(0, 0, 0, 255), cy_rgba8(255, 255, 255, 255), cy_rgba8(0x33, 0x66, 0xFF, 255) };
    const char *names[3] = { a.ink, a.paper, a.accent };
    cy_rgba *slots[3] = { &ink.ink, &ink.paper, &ink.accent };
    static const char *const what[3] = { "ink", "paper", "accent" };
    for (int k = 0; k < 3; k++)
        if (names[k] && cy_color_parse(names[k], slots[k]) != 0) {
            cy_obj_fail(&p->obj, "%s(.%s): unknown colour \"%s\"", call, what[k], names[k]);
            return p;
        }
    fn(&p->impl_->theme, a.base_size, a.base_line_size, a.base_rect_size, &ink);
    return p;
}

static CyPlot *impl_theme_grey_(CyThemeBaseArgs a) { return set_theme(cy_theme_grey, a, "theme_grey"); }

static CyPlot *impl_theme_(CyThemeArgs a)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    char err[256];
    if (cy_theme_apply(&p->impl_->theme, &a, err, sizeof err)) cy_obj_fail(&p->obj, "%s", err);
    return p;
}

static CyPlot *impl_theme_bw_(CyThemeBaseArgs a) { return set_theme(cy_theme_bw, a, "theme_bw"); }
static CyPlot *impl_theme_minimal_(CyThemeBaseArgs a) { return set_theme(cy_theme_minimal, a, "theme_minimal"); }
static CyPlot *impl_theme_classic_(CyThemeBaseArgs a) { return set_theme(cy_theme_classic, a, "theme_classic"); }
static CyPlot *impl_theme_light_(CyThemeBaseArgs a) { return set_theme(cy_theme_light, a, "theme_light"); }
static CyPlot *impl_theme_dark_(CyThemeBaseArgs a) { return set_theme(cy_theme_dark, a, "theme_dark"); }
static CyPlot *impl_theme_void_(CyThemeBaseArgs a) { return set_theme(cy_theme_void, a, "theme_void"); }

/* ------------------------------------------------------------------------ */
/* Facets                                                                    */
/* ------------------------------------------------------------------------ */

/* Replaces the plot's facet spec, compiling its labeller. */
static void set_facet(CyPlot *p, cy_facet_spec f, const CyLabeller *lab, const char *call)
{
    char err[200];
    cy_labeller *l = malloc(sizeof *l);
    if (!l) {
        cy_obj_fail(&p->obj, "%s(): out of memory", call);
        return;
    }
    if (cy_labeller_compile(l, lab, err, sizeof err)) {
        free(l);
        cy_obj_fail(&p->obj, "%s(.labeller): %s", call, err);
        return;
    }
    f.labeller = l;
    cy_labeller_free(p->impl_->facet.labeller);
    free(p->impl_->facet.labeller);
    p->impl_->facet = f;
}

static CyPlot *impl_facet_wrap_(CyFacetWrapArgs a)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    cy_facet_spec f;
    memset(&f, 0, sizeof f);
    char err[200];
    if (cy_facet_parse_scales(&f, a.scales, err, sizeof err)) {
        cy_obj_fail(&p->obj, "facet_wrap(.scales): %s", err);
        return p;
    }
    if (cy_facet_parse(&f, CY_FACET_WRAP, a.facets, err, sizeof err)) {
        cy_obj_fail(&p->obj, "facet_wrap(.facets): %s", err);
        return p;
    }
    if (a.nrow < 0 || a.ncol < 0) {
        cy_obj_fail(&p->obj, "facet_wrap(.nrow, .ncol): nrow and ncol must be positive");
        return p;
    }
    f.nrow = a.nrow;
    f.ncol = a.ncol;
    set_facet(p, f, &a.labeller, "facet_wrap");
    return p;
}

static CyPlot *impl_facet_grid_(CyFacetGridArgs a)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink || cy_obj_failed(&p->obj)) return p;
    cy_facet_spec f;
    memset(&f, 0, sizeof f);
    char err[200];
    if (cy_facet_parse_scales(&f, a.scales, err, sizeof err)) {
        cy_obj_fail(&p->obj, "facet_grid(.scales): %s", err);
        return p;
    }
    if (cy_facet_parse(&f, CY_FACET_GRID, a.rows, err, sizeof err)) {
        cy_obj_fail(&p->obj, "facet_grid(.rows): %s", err);
        return p;
    }
    set_facet(p, f, &a.labeller, "facet_grid");
    return p;
}

void cy_string_free(char *s) { free(s); }

/* The SVG of the current plot (consumes a one-shot plot). */
static char *svg_of(const char *fn, int width, int height, double dpi, int text_as_paths)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink) return NULL;
    char *svg = NULL;
    if (!cy_obj_failed(&p->obj)) {
        char err[512];
        cy_fontset *fs = cy_fontset_new();
        cy_dlist dl;
        cy_dlist_init(&dl, width, height);
        if (!fs) {
            snprintf(err, sizeof err, "out of memory");
        } else if (cy_plot_record(p->impl_, dpi, fs, &dl, err, sizeof err) == 0) {
            cy_svg_opts o = { text_as_paths, 0, 0 };
            if (!(svg = cy_svg_write(&dl, fs, &o, NULL))) snprintf(err, sizeof err, "out of memory");
        }
        if (!svg) cy_obj_fail(&p->obj, "%s(): %s", fn, err);
        cy_dlist_free(&dl);
        cy_fontset_free(fs);
    }
    cy_obj_consume(&p->obj);
    return svg;
}

static char *impl_render_svg_(CySvgArgs a) { return svg_of("render_svg", a.width, a.height, a.dpi, a.text_as_paths); }

static int impl_save_svg_(CySvgSaveArgs a)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink) return -1;
    if (!a.path) {
        cy_obj_fail(&p->obj, "save_svg(): path is NULL");
        cy_obj_consume(&p->obj);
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
    if (rc) cy_error("Plot: save_svg(): cannot write \"%s\"", a.path);
    return rc;
}

static int impl_save_pdf_(CyPdfSaveArgs a)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink) return -1;
    if (!a.path) {
        cy_obj_fail(&p->obj, "save_pdf(): path is NULL");
        cy_obj_consume(&p->obj);
        return -1;
    }
    unsigned char *pdf = NULL;
    size_t n = 0;
    if (!cy_obj_failed(&p->obj)) {
        char err[512];
        double dpi = a.dpi > 0 ? a.dpi : 96;
        cy_fontset *fs = cy_fontset_new();
        cy_dlist dl;
        cy_dlist_init(&dl, a.width, a.height);
        if (!fs) {
            snprintf(err, sizeof err, "out of memory");
        } else if (cy_plot_record(p->impl_, dpi, fs, &dl, err, sizeof err) == 0) {
            cy_pdf_opts o = { a.width * 72.0 / dpi, a.height * 72.0 / dpi };
            if (!(pdf = cy_pdf_write(&dl, fs, &o, &n))) snprintf(err, sizeof err, "out of memory");
        }
        if (!pdf) cy_obj_fail(&p->obj, "save_pdf(): %s", err);
        cy_dlist_free(&dl);
        cy_fontset_free(fs);
    }
    cy_obj_consume(&p->obj);
    if (!pdf) return -1;
    FILE *f = fopen(a.path, "wb");
    int rc = -1;
    if (f) {
        rc = fwrite(pdf, 1, n, f) == n ? 0 : -1;
        if (fclose(f)) rc = -1;
    }
    free(pdf);
    if (rc) cy_error("Plot: save_pdf(): cannot write \"%s\"", a.path);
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
static int impl_ggsave_(CyGgsaveArgs a)
{
    CyPlot *p = cy_plot_self();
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
    if (cy_obj_failed(&p->obj)) goto done;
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
            CyImage *img = cy_plot_render(p->impl_, (int)pw, (int)ph, a.dpi, err, sizeof err);
            if (img) {
                rc = cy_image_save_png_threads(img, a.filename, a.dpi, a.compression, p->impl_->threads);
                if (rc) snprintf(err, sizeof err, "cannot write \"%s\"", a.filename);
                cy_image_free(img);
            }
        } else {
            cy_fontset *fs = cy_fontset_new();
            cy_dlist dl;
            cy_dlist_init(&dl, (int)pw, (int)ph);
            if (!fs) {
                snprintf(err, sizeof err, "out of memory");
            } else if (cy_plot_record(p->impl_, a.dpi, fs, &dl, err, sizeof err) == 0) {
                void *bytes = NULL;
                size_t n = 0;
                if (!strcmp(dev, "svg")) {
                    cy_svg_opts o = { a.text_as_paths, win * 72, hin * 72 };
                    bytes = cy_svg_write(&dl, fs, &o, &n);
                } else {
                    cy_pdf_opts o = { win * 72, hin * 72 };
                    bytes = cy_pdf_write(&dl, fs, &o, &n);
                }
                if (!bytes) snprintf(err, sizeof err, "out of memory");
                else if ((rc = write_bytes(a.filename, bytes, n)) != 0)
                    snprintf(err, sizeof err, "cannot write \"%s\"", a.filename);
                free(bytes);
            }
            cy_dlist_free(&dl);
            cy_fontset_free(fs);
        }
    }
    if (rc && err[0]) cy_obj_fail(&p->obj, "ggsave(): %s", err);
done:
    cy_obj_consume(&p->obj);
    return rc;
}

static int impl_save_png(const char *path, int width, int height)
{
    CyPlot *p = cy_plot_self();
    if (p == &plot_sink) return -1;
    if (!path) {
        cy_obj_fail(&p->obj, "save_png(): path is NULL");
        cy_obj_consume(&p->obj);
        return -1;
    }
    int threads = p->impl_->threads;                   /* (the plot may be gone below) */
    CyImage *img = impl_render_dpi(width, height, 96); /* consumes a one-shot plot */
    if (!img) return -1;
    int rc = cy_image_save_png_threads(img, path, 0, -1, threads);
    cy_image_free(img);
    /* a write failure is reported but leaves a kept plot usable */
    if (rc) cy_error("Plot: save_png(): cannot write \"%s\"", path);
    return rc;
}
