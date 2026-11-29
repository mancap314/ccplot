/*
 * geom_text (ggplot2's GeomText).
 * SPDX-License-Identifier: MIT
 */
#include "geom/geom.h"
#include "scale/format.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* position_nudge as ggplot2 applies it for geom_text(nudge_x, nudge_y):
 * before scale training, so nudged positions extend the axes. */
static int setup_text(cc_ldata *d, const cc_layer *l, char *err, size_t errsz)
{
    double nx = l->params.nudge_x, ny = l->params.nudge_y;
    double *x = cc_ldata_num(d, CC_A_X), *y = cc_ldata_num(d, CC_A_Y);
    for (int i = 0; i < d->n; i++) {
        if (x && nx == nx) x[i] += nx;
        if (y && ny == ny) y[i] += ny;
    }
    return 0;
}

static cc_font_face parse_face(const char *s)
{
    if (!s) return CC_FACE_PLAIN;
    if (strcmp(s, "bold") == 0 || strcmp(s, "2") == 0) return CC_FACE_BOLD;
    if (strcmp(s, "italic") == 0 || strcmp(s, "3") == 0) return CC_FACE_ITALIC;
    if (strcmp(s, "bold.italic") == 0 || strcmp(s, "4") == 0) return CC_FACE_BOLD_ITALIC;
    return CC_FACE_PLAIN;
}

static void draw_text(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l)
{
    const double *x = cc_ldata_num(d, CC_A_X), *y = cc_ldata_num(d, CC_A_Y);
    if (!x || !y) return;
    const cc_vec *lab = &d->aes[CC_A_LABEL];
    const CcLayerArgs *p = &l->params;
    double hjust = p->hjust == p->hjust ? p->hjust : 0.5;
    double vjust = p->vjust == p->vjust ? p->vjust : 0.5;
    double angle = p->angle == p->angle ? p->angle : 0;
    double lineheight = p->lineheight == p->lineheight ? p->lineheight : 1.2;
    cc_font_face face = parse_face(p->fontface);
    for (int i = 0; i < d->n; i++) {
        if (!isfinite(x[i]) || !isfinite(y[i])) continue;
        char buf[CC_NUMBUF];
        const char *s = NULL;
        if (lab->kind == CC_VEC_DISC) {
            s = cc_vec_label(lab, i);
        } else if (lab->kind == CC_VEC_NUM) {
            if (lab->num[i] == lab->num[i]) {
                cc_format_number(lab->num[i], buf);
                s = buf;
            }
        } else {
            s = p->label;
        }
        if (!s || !*s) continue;
        double size = cc_geom_size(d, l, i);
        if (!(size > 0)) continue;
        cc_rgba col = cc_with_alpha(cc_geom_colour(d, l, i), cc_geom_alpha(d, l, i));
        cc_canvas_text(c->cv, c->fs, face, cc_pt_px(c, size * CC_PT), lineheight, s,
                       cc_map_x(c, x[i]), cc_map_y(c, y[i]), hjust, vjust, angle, col);
    }
}

const cc_geom CC_GEOM_TEXT = {
    .name = "text",
    .stat = &CC_STAT_IDENTITY,
    .position = &CC_POS_IDENTITY,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .setup_data = setup_text,
    .draw = draw_text,
    .draw_key = cc_draw_key_text,
    .def = { .colour = "black", .fill = "NA", .linetype = "solid", .size = 3.88,
             .linewidth = NAN, .alpha = NAN, .shape = NAN, .stroke = NAN }, .aes_used = CC_AES_USED_TEXT,
};
