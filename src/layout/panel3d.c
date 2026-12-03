/*
 * The 3D panel (see panel3d.h).
 * SPDX-License-Identifier: MIT
 */
#include "layout/panel3d.h"
#include "raster/stroke.h"

#include <math.h>
#include <string.h>

/* The faces' corners, ordered so that the right-hand rule gives the
 * outward normal: x low, x high, y low, y high, z low, z high. */
static const int FACE[6][4] = {
    { 0, 4, 6, 2 }, { 1, 3, 7, 5 }, { 0, 1, 5, 4 }, { 2, 6, 7, 3 }, { 0, 2, 3, 1 }, { 4, 5, 7, 6 },
};

double cy_frame3d_shade(const cy_frame3d *f, const double *x, const double *y, const double *z, int n)
{
    if (!(f->shade == f->shade) || n < 3) return 1;
    /* the normal from the diagonals (a quad) or two edges (a triangle), in
     * the scaled box */
    double a[3], b[3];
    int i2 = n >= 4 ? 2 : 1, j0 = n >= 4 ? 1 : 0, j1 = n >= 4 ? 3 : 2;
    a[0] = (x[i2] - x[0]) * f->s[0], a[1] = (y[i2] - y[0]) * f->s[1], a[2] = (z[i2] - z[0]) * f->s[2];
    b[0] = (x[j1] - x[j0]) * f->s[0], b[1] = (y[j1] - y[j0]) * f->s[1], b[2] = (z[j1] - z[j0]) * f->s[2];
    double nx = a[1] * b[2] - a[2] * b[1], ny = a[2] * b[0] - a[0] * b[2], nz = a[0] * b[1] - a[1] * b[0];
    double len = sqrt(nx * nx + ny * ny + nz * nz);
    if (!(len > 0)) return 1;
    if (nz < 0) nx = -nx, ny = -ny, nz = -nz; /* upward */
    double d = (nx * f->light[0] + ny * f->light[1] + nz * f->light[2]) / len;
    return pow((1 + d) / 2, f->shade);
}

void cy_frame3d_corner(const cy_frame3d *f, int k, double *x, double *y, double *z)
{
    *x = f->xr[k & 1];
    *y = f->yr[(k >> 1) & 1];
    *z = f->zr[(k >> 2) & 1];
}

static void project(const cy_frame3d *f, double x, double y, double z, double *X, double *Y, double *W)
{
    cy_view3d_project(&f->v, x, y, z, X, Y, W);
}

void cy_frame3d_init(cy_frame3d *f, const cy_view3d_params *p, const double xr[2], const double yr[2],
                     const double zr[2], cy_box area, double inset)
{
    memset(f, 0, sizeof *f);
    for (int k = 0; k < 2; k++) f->xr[k] = xr[k], f->yr[k] = yr[k], f->zr[k] = zr[k];
    cy_view3d_init(&f->v, p, xr, yr, zr);
    /* the box scaling, as cy_view3d_init() applies it */
    const double *r[3] = { xr, yr, zr };
    double big = 0;
    for (int k = 0; k < 3; k++) {
        double w = fabs(r[k][1] - r[k][0]);
        if (!(w > 0)) w = 1;
        f->s[k] = 2 / w;
        if (w > big) big = w;
    }
    if (!p->scale)
        for (int k = 0; k < 3; k++) f->s[k] = 2 / big;
    f->s[2] *= p->expand;
    /* the light: from azimuth ltheta and colatitude lphi, as the eye's
     * direction from theta and phi */
    const double deg = 3.14159265358979323846 / 180;
    f->light[0] = sin(p->ltheta * deg) * cos(p->lphi * deg);
    f->light[1] = -cos(p->ltheta * deg) * cos(p->lphi * deg);
    f->light[2] = sin(p->lphi * deg);
    f->shade = p->shade;
    double x0 = INFINITY, x1 = -INFINITY, y0 = INFINITY, y1 = -INFINITY;
    for (int k = 0; k < 8; k++) {
        double x, y, z, X, Y, W;
        cy_frame3d_corner(f, k, &x, &y, &z);
        project(f, x, y, z, &X, &Y, &W);
        x0 = fmin(x0, X), x1 = fmax(x1, X), y0 = fmin(y0, Y), y1 = fmax(y1, Y);
    }
    double w = area.x1 - area.x0 - 2 * inset, h = area.y1 - area.y0 - 2 * inset;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    double sx = x1 > x0 ? w / (x1 - x0) : 1, sy = y1 > y0 ? h / (y1 - y0) : 1;
    f->scale = fmin(sx, sy);
    f->mx = (x0 + x1) / 2, f->my = (y0 + y1) / 2;
    f->cx = (area.x0 + area.x1) / 2, f->cy = (area.y0 + area.y1) / 2;
}

void cy_frame3d_map(const cy_frame3d *f, double x, double y, double z, double *dx, double *dy, double *depth)
{
    double X, Y, W;
    project(f, x, y, z, &X, &Y, &W);
    *dx = f->cx + (X - f->mx) * f->scale;
    *dy = f->cy - (Y - f->my) * f->scale; /* device y grows downwards */
    *depth = W;
}

void cy_frame3d_back_faces(const cy_frame3d *f, int back[6])
{
    /* For each axis, the face of the pair whose centre is farther from the
     * eye: three walls behind the data. (With persp()'s close eye, the eye
     * can sit between two opposite faces, and both then face away; the
     * nearer one would be a ceiling or a side wall in front of the view.) */
    double depth[6];
    for (int k = 0; k < 6; k++) {
        double x = 0, y = 0, z = 0;
        for (int j = 0; j < 4; j++) {
            double cx, cyy, cz;
            cy_frame3d_corner(f, FACE[k][j], &cx, &cyy, &cz);
            x += cx / 4, y += cyy / 4, z += cz / 4;
        }
        double X, Y;
        project(f, x, y, z, &X, &Y, &depth[k]);
    }
    for (int a = 0; a < 3; a++) {
        int far = depth[2 * a + 1] > depth[2 * a];
        back[2 * a] = !far;
        back[2 * a + 1] = far;
    }
}

static void line3d(CyCanvas *cv, const cy_frame3d *f, const cy_line_el *el, double lw, double x0, double y0,
                   double z0, double x1, double y1, double z1)
{
    double a, b, c, d, w;
    cy_frame3d_map(f, x0, y0, z0, &a, &b, &w);
    cy_frame3d_map(f, x1, y1, z1, &c, &d, &w);
    cy_draw_line_el(cv, el, lw, a, b, c, d);
}

/* Grid lines on face k at breaks `br` of axis `ax` (0 x, 1 y, 2 z). */
static void face_grid(CyCanvas *cv, const cy_frame3d *f, int k, int ax, const cy_breaks *br, const cy_line_el *el,
                      double lw)
{
    if (!br || el->blank) return;
    const double *r[3] = { f->xr, f->yr, f->zr };
    int fixed = k / 2;                     /* the axis the face is at an end of */
    int other = 3 - fixed - ax;            /* the axis the lines run along */
    double at = r[fixed][k & 1];
    for (int i = 0; i < br->n; i++) {
        double v = br->pos[i];
        if (v < fmin(r[ax][0], r[ax][1]) - 1e-9 || v > fmax(r[ax][0], r[ax][1]) + 1e-9) continue;
        double p0[3], p1[3];
        p0[fixed] = p1[fixed] = at;
        p0[ax] = p1[ax] = v;
        p0[other] = r[other][0], p1[other] = r[other][1];
        line3d(cv, f, el, lw, p0[0], p0[1], p0[2], p1[0], p1[1], p1[2]);
    }
}

void cy_draw_box3d_back(CyCanvas *cv, const cy_frame3d *f, const cy_theme3d *t, const cy_breaks *xb,
                        const cy_breaks *yb, const cy_breaks *zb, double lw)
{
    int back[6];
    cy_frame3d_back_faces(f, back);
    const cy_breaks *br[3] = { xb, yb, zb };
    const cy_line_el *gl[3] = { &t->grid_x, &t->grid_y, &t->grid_z };
    for (int k = 0; k < 6; k++) {
        if (!back[k]) continue;
        if (!t->panel_bg.blank) {
            CyPath p;
            cy_path_init(&p);
            for (int j = 0; j < 4; j++) {
                double x, y, z, dx, dy, w;
                cy_frame3d_corner(f, FACE[k][j], &x, &y, &z);
                cy_frame3d_map(f, x, y, z, &dx, &dy, &w);
                if (j == 0) cy_path_move_to(&p, dx, dy);
                else cy_path_line_to(&p, dx, dy);
            }
            cy_path_close(&p);
            if (t->panel_bg.fill.a > 0) cy_canvas_fill_path(cv, &p, CY_FILL_NONZERO, t->panel_bg.fill);
            if (t->panel_bg.colour.a > 0 && t->panel_bg.linewidth > 0) {
                cy_stroke_style st = cy_stroke_style_default(t->panel_bg.linewidth * lw);
                st.join = CY_JOIN_ROUND;
                if (cy_stroke_set_linetype(&st, t->panel_bg.linetype) != 1)
                    cy_canvas_stroke_path(cv, &p, &st, t->panel_bg.colour);
            }
            cy_path_free(&p);
        }
        for (int ax = 0; ax < 3; ax++)
            if (ax != k / 2) face_grid(cv, f, k, ax, br[ax], gl[ax], lw);
    }
    /* panel.border around each back face (theme_bw & co), over the grid */
    if (t->border.blank || t->border.colour.a <= 0 || !(t->border.linewidth > 0)) return;
    cy_line_el el = { 0, t->border.colour, t->border.linewidth, "", 0 };
    memcpy(el.linetype, t->border.linetype, sizeof el.linetype);
    for (int k = 0; k < 6; k++) {
        if (!back[k]) continue;
        for (int j = 0; j < 4; j++) {
            double x0, y0, z0, x1, y1, z1;
            cy_frame3d_corner(f, FACE[k][j], &x0, &y0, &z0);
            cy_frame3d_corner(f, FACE[k][(j + 1) % 4], &x1, &y1, &z1);
            line3d(cv, f, &el, lw, x0, y0, z0, x1, y1, z1);
        }
    }
}

void cy_draw_box3d_front(CyCanvas *cv, const cy_frame3d *f, const cy_theme3d *t, double lw)
{
    int back[6];
    cy_frame3d_back_faces(f, back);
    /* an edge joins corners a and b differing in one bit; it lies on the
     * two faces at the ends of the other two axes */
    for (int a = 0; a < 8; a++)
        for (int bit = 0; bit < 3; bit++) {
            int b = a | (1 << bit);
            if (b == a) continue;
            int front = 1;
            for (int ax = 0; ax < 3; ax++) {
                if (ax == bit) continue;
                int face = 2 * ax + ((a >> ax) & 1);
                front &= !back[face];
            }
            if (!front) continue;
            double x0, y0, z0, x1, y1, z1;
            cy_frame3d_corner(f, a, &x0, &y0, &z0);
            cy_frame3d_corner(f, b, &x1, &y1, &z1);
            line3d(cv, f, &t->edge, lw, x0, y0, z0, x1, y1, z1);
        }
}

/* ------------------------------------------------------------------------ */
/* Axes                                                                      */
/* ------------------------------------------------------------------------ */

static double el_size(const cy_text_el *el, double pt) { return el->size * pt; }

/* Width and height of a text in px (unrotated). */
static void text_wh(cy_fontset *fs, const cy_text_el *el, const char *s, double pt, double *w, double *h)
{
    double size = el_size(el, pt);
    cy_text_metrics m = cy_text_measure(fs, el->face, size, el->lineheight, s);
    *w = m.width;
    *h = (m.nlines - 1) * cy_text_line_step(el->lineheight, size) + cy_text_m_ascent(fs, el->face, size) +
         cy_text_g_descent(fs, el->face, size);
}

double cy_axes3d_inset(cy_fontset *fs, const cy_axes3d_theme *t, const cy_breaks *const br[3],
                       const char *const titles[3], double pt)
{
    double lab = 0, title = 0;
    for (int a = 0; a < 3; a++) {
        if (br[a] && !t->text[a].blank)
            for (int i = 0; i < br[a]->n; i++) {
                double w, h;
                text_wh(fs, &t->text[a], br[a]->label[i], pt, &w, &h);
                lab = fmax(lab, fmax(w, h));
            }
        if (titles[a] && *titles[a] && !t->title[a].blank) {
            double w, h;
            text_wh(fs, &t->title[a], titles[a], pt, &w, &h);
            title = fmax(title, h);
        }
    }
    double gap = 0.25 * el_size(&t->text[0], pt);
    return t->tick_len + gap + lab + gap + title + gap;
}

static void outward(const cy_frame3d *f, int a, const double p[3], double *ux, double *uy);

void cy_axes3d_edges(const cy_frame3d *f, int edge[3][2])
{
    int back[6];
    cy_frame3d_back_faces(f, back);
    int zw = back[4] ? 0 : 4; /* the floor (z low) or the ceiling (z high) */
    /* x: the floor edge along x on the y face that is not a wall; y alike */
    int yv = back[2] ? 2 : 0, xv = back[0] ? 1 : 0; /* corner bits of the visible y and x faces */
    edge[0][0] = zw | yv, edge[0][1] = zw | yv | 1;
    edge[1][0] = zw | xv, edge[1][1] = zw | xv | 2;
    /* z: one of the two vertical edges between a wall and a visible face.
     * Each stands on the far end of the x or the y axis; take the one where
     * z's labels point most differently from that axis's labels (they
     * would collide otherwise), and the leftmost when it makes no
     * difference. */
    int cand[2], nc = 0;
    for (int c = 0; c < 4; c++) {
        int xwall = back[c & 1], ywall = back[2 + ((c >> 1) & 1)];
        if (xwall != ywall && nc < 2) cand[nc++] = c; /* not the back corner, nor the front one */
    }
    int best = nc ? cand[0] : 0;
    double bscore = INFINITY;
    for (int k = 0; k < nc; k++) {
        int c = cand[k] | zw;
        double p[3], pz[3], ux, uy, vx, vy, dx, dy, w;
        cy_frame3d_corner(f, c, &p[0], &p[1], &p[2]);
        pz[0] = p[0], pz[1] = p[1], pz[2] = (f->zr[0] + f->zr[1]) / 2;
        outward(f, 2, pz, &ux, &uy);
        /* the floor axis ending at this corner: x if it is an x edge's end */
        int a = ((c ^ edge[0][0]) & ~1) == 0 || ((c ^ edge[0][1]) & ~1) == 0 ? 0 : 1;
        outward(f, a, p, &vx, &vy);
        cy_frame3d_map(f, pz[0], pz[1], pz[2], &dx, &dy, &w);
        double score = fabs(ux * vx + uy * vy) + 1e-6 * dx; /* similar directions collide */
        if (score < bscore - 1e-3 || (fabs(score - bscore) <= 1e-3 && dx < 0)) bscore = score, best = cand[k];
    }
    edge[2][0] = best & 3, edge[2][1] = (best & 3) | 4;
}

/* The outward direction (device, unit) at data point p of axis a's edge:
 * away from the box, perpendicular to the axis in data space. */
static void outward(const cy_frame3d *f, int a, const double p[3], double *ux, double *uy)
{
    const double *r[3] = { f->xr, f->yr, f->zr };
    double q[3] = { p[0], p[1], p[2] };
    for (int k = 0; k < 3; k++) {
        if (k == a || (a != 2 && k == 2)) continue; /* x and y ticks stay horizontal */
        double mid = (r[k][0] + r[k][1]) / 2, span = fabs(r[k][1] - r[k][0]);
        q[k] += (p[k] >= mid ? 1 : -1) * 0.05 * (span > 0 ? span : 1);
    }
    double x0, y0, x1, y1, w;
    cy_frame3d_map(f, p[0], p[1], p[2], &x0, &y0, &w);
    cy_frame3d_map(f, q[0], q[1], q[2], &x1, &y1, &w);
    double dx = x1 - x0, dy = y1 - y0, n = sqrt(dx * dx + dy * dy);
    if (n > 1e-9) *ux = dx / n, *uy = dy / n;
    else *ux = 0, *uy = 1;
}

/* The justification that puts a text on the side `u` points to. */
static void just_for(double ux, double uy, double *hj, double *vj)
{
    *hj = 0.5 - 0.5 * ux;
    *vj = 0.5 + 0.5 * uy;
}

void cy_draw_axes3d(CyCanvas *cv, cy_fontset *fs, const cy_frame3d *f, const cy_axes3d_theme *t,
                    const cy_breaks *const br[3], const char *const titles[3], double pt, double lw)
{
    int edge[3][2];
    cy_axes3d_edges(f, edge);
    double gap = 0.25 * el_size(&t->text[0], pt);
    const double *r[3] = { f->xr, f->yr, f->zr };
    for (int a = 0; a < 3; a++) {
        double p0[3], p1[3];
        cy_frame3d_corner(f, edge[a][0], &p0[0], &p0[1], &p0[2]);
        cy_frame3d_corner(f, edge[a][1], &p1[0], &p1[1], &p1[2]);
        double e0x, e0y, e1x, e1y, w;
        cy_frame3d_map(f, p0[0], p0[1], p0[2], &e0x, &e0y, &w);
        cy_frame3d_map(f, p1[0], p1[1], p1[2], &e1x, &e1y, &w);
        cy_draw_line_el(cv, &t->line, lw, e0x, e0y, e1x, e1y);
        double mid[3] = { (p0[0] + p1[0]) / 2, (p0[1] + p1[1]) / 2, (p0[2] + p1[2]) / 2 };
        double ux, uy;
        outward(f, a, mid, &ux, &uy);
        /* the edge's screen normal on the outward side */
        double ex = e1x - e0x, ey = e1y - e0y, el = sqrt(ex * ex + ey * ey);
        double nx = el > 1e-9 ? -ey / el : ux, ny = el > 1e-9 ? ex / el : uy;
        if (nx * ux + ny * uy < 0) nx = -nx, ny = -ny;
        double mx = (e0x + e1x) / 2, my = (e0y + e1y) / 2;
        double reach = t->tick_len; /* farthest extent along n from the edge */
        double hj, vj;
        just_for(ux, uy, &hj, &vj);
        double boxes[CY_MAX_BREAKS][4];
        int nbox = 0;
        if (br[a])
            for (int i = 0; i < br[a]->n; i++) {
                double v = br[a]->pos[i];
                if (v < fmin(r[a][0], r[a][1]) - 1e-9 || v > fmax(r[a][0], r[a][1]) + 1e-9) continue;
                double q[3] = { p0[0], p0[1], p0[2] };
                q[a] = v;
                double x, y;
                cy_frame3d_map(f, q[0], q[1], q[2], &x, &y, &w);
                cy_draw_line_el(cv, &t->ticks, lw, x, y, x + ux * t->tick_len, y + uy * t->tick_len);
                const cy_text_el *te = &t->text[a];
                if (te->blank) continue;
                double lx = x + ux * (t->tick_len + gap), ly = y + uy * (t->tick_len + gap), tw, th;
                text_wh(fs, te, br[a]->label[i], pt, &tw, &th);
                double bx0 = lx - hj * tw, by0 = ly - (1 - vj) * th, bx1 = bx0 + tw, by1 = by0 + th;
                int clash = 0; /* labels that would overlap a drawn one are left out */
                for (int k = 0; k < nbox && !clash; k++)
                    clash = bx0 < boxes[k][2] && boxes[k][0] < bx1 && by0 < boxes[k][3] && boxes[k][1] < by1;
                if (clash) continue;
                boxes[nbox][0] = bx0, boxes[nbox][1] = by0, boxes[nbox][2] = bx1, boxes[nbox][3] = by1, nbox++;
                cy_canvas_text(cv, fs, te->face, el_size(te, pt), te->lineheight, br[a]->label[i], lx, ly, hj, vj, 0,
                               te->colour);
                double cx[4] = { bx0, bx1, bx0, bx1 }, cyy[4] = { by0, by0, by1, by1 };
                for (int k = 0; k < 4; k++) reach = fmax(reach, (cx[k] - mx) * nx + (cyy[k] - my) * ny);
            }
        const cy_text_el *ti = &t->title[a];
        if (!titles[a] || !*titles[a] || ti->blank) continue;
        /* along the edge, upright, beyond the labels on the normal */
        double ang = atan2(-ey, ex) * 180 / 3.14159265358979323846;
        if (ang > 90) ang -= 180;
        if (ang <= -90) ang += 180;
        double rad = ang * 3.14159265358979323846 / 180;
        /* n in the title's frame (y up): below or above its baseline */
        double up = -nx * sin(rad) - ny * cos(rad);
        double d = reach + gap;
        cy_canvas_text(cv, fs, ti->face, el_size(ti, pt), ti->lineheight, titles[a], mx + nx * d, my + ny * d, 0.5,
                       up < 0 ? 1 : 0, ang, ti->colour);
    }
}
