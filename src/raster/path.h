/*
 * Vector paths (user space) and flattened polylines (device space).
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_RASTER_PATH_H
#define CC_RASTER_PATH_H

#include "raster/geom.h"

typedef enum { CC_VERB_MOVE, CC_VERB_LINE, CC_VERB_CUBIC, CC_VERB_CLOSE } cc_verb;

/*
 * A path is a list of verbs with their points: MOVE 1, LINE 1, CUBIC 3
 * (two control points and the end point), CLOSE 0. Quadratic curves and arcs
 * are converted to cubics when added.
 */
typedef struct CcPath {
    unsigned char *verbs;
    int nverbs, verbs_cap;
    cc_pt *pts;
    int npts, pts_cap;
    cc_pt cur;     /* current point */
    cc_pt start;   /* start of the current sub-path */
    int has_cur;   /* a current point exists */
    int oom;       /* an allocation failed; the path is incomplete */
} CcPath;

void cc_path_init(CcPath *p);
void cc_path_reset(CcPath *p);  /* empties the path, keeps memory */
void cc_path_free(CcPath *p);   /* releases memory; the path can be reused */

void cc_path_move_to(CcPath *p, double x, double y);
/* line_to/quad_to/cubic_to without a current point start at the first point. */
void cc_path_line_to(CcPath *p, double x, double y);
void cc_path_quad_to(CcPath *p, double cx, double cy, double x, double y);
void cc_path_cubic_to(CcPath *p, double c1x, double c1y, double c2x, double c2y,
                      double x, double y);
void cc_path_close(CcPath *p);

/* Arc of a circle centred at (cx,cy), from angle a0 to a1 in radians (angles
 * measured in user space, from +x towards +y). If there is a current point,
 * a line joins it to the arc start; otherwise the arc starts a sub-path. */
void cc_path_arc(CcPath *p, double cx, double cy, double r, double a0, double a1);

/* Closed shapes, each a complete sub-path. */
void cc_path_rect(CcPath *p, double x, double y, double w, double h);
void cc_path_circle(CcPath *p, double cx, double cy, double r);
void cc_path_polygon(CcPath *p, const cc_pt *pts, int n);

/* ------------------------------------------------------------------------ */
/* Flattened polylines                                                       */
/* ------------------------------------------------------------------------ */

/* A set of contours (polylines), each optionally closed. */
typedef struct {
    cc_pt *pts;
    int npts, pts_cap;
    int *starts;           /* index of each contour's first point */
    unsigned char *closed; /* 1 if the contour is closed */
    int ncont, cont_cap;
    int oom;
} cc_polyset;

void cc_polyset_init(cc_polyset *s);
void cc_polyset_reset(cc_polyset *s);
void cc_polyset_free(cc_polyset *s);
void cc_polyset_begin(cc_polyset *s);            /* starts a new open contour */
void cc_polyset_add(cc_polyset *s, cc_pt p);     /* skips exact duplicates   */
void cc_polyset_set_closed(cc_polyset *s, int closed); /* for the last contour */

static inline int cc_polyset_contour_len(const cc_polyset *s, int i)
{
    int end = i + 1 < s->ncont ? s->starts[i + 1] : s->npts;
    return end - s->starts[i];
}

/* Default flattening tolerance in device pixels. */
#define CC_FLATTEN_TOL 0.05

/* Transforms `p` by `m` and flattens its curves into `out` (appended), with
 * a maximum deviation of `tol` device pixels. Empty contours are dropped. */
void cc_path_flatten(const CcPath *p, cc_affine m, double tol, cc_polyset *out);

#endif /* CC_RASTER_PATH_H */
