/*
 * Vector paths (user space) and flattened polylines (device space).
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_RASTER_PATH_H
#define CY_RASTER_PATH_H

#include "raster/geom.h"

typedef enum { CY_VERB_MOVE, CY_VERB_LINE, CY_VERB_CUBIC, CY_VERB_CLOSE } cy_verb;

/*
 * A path is a list of verbs with their points: MOVE 1, LINE 1, CUBIC 3
 * (two control points and the end point), CLOSE 0. Quadratic curves and arcs
 * are converted to cubics when added.
 */
typedef struct CyPath {
    unsigned char *verbs;
    int nverbs, verbs_cap;
    cy_pt *pts;
    int npts, pts_cap;
    cy_pt cur;     /* current point */
    cy_pt start;   /* start of the current sub-path */
    int has_cur;   /* a current point exists */
    int oom;       /* an allocation failed; the path is incomplete */
} CyPath;

void cy_path_init(CyPath *p);
void cy_path_reset(CyPath *p);  /* empties the path, keeps memory */
void cy_path_free(CyPath *p);   /* releases memory; the path can be reused */

void cy_path_move_to(CyPath *p, double x, double y);
/* line_to/quad_to/cubic_to without a current point start at the first point. */
void cy_path_line_to(CyPath *p, double x, double y);
void cy_path_quad_to(CyPath *p, double cx, double cy, double x, double y);
void cy_path_cubic_to(CyPath *p, double c1x, double c1y, double c2x, double c2y,
                      double x, double y);
void cy_path_close(CyPath *p);

/* Arc of a circle centred at (cx,cy), from angle a0 to a1 in radians (angles
 * measured in user space, from +x towards +y). If there is a current point,
 * a line joins it to the arc start; otherwise the arc starts a sub-path. */
void cy_path_arc(CyPath *p, double cx, double cy, double r, double a0, double a1);

/* Closed shapes, each a complete sub-path. */
void cy_path_rect(CyPath *p, double x, double y, double w, double h);
void cy_path_circle(CyPath *p, double cx, double cy, double r);
void cy_path_polygon(CyPath *p, const cy_pt *pts, int n);

/* ------------------------------------------------------------------------ */
/* Flattened polylines                                                       */
/* ------------------------------------------------------------------------ */

/* A set of contours (polylines), each optionally closed. */
typedef struct {
    cy_pt *pts;
    int npts, pts_cap;
    int *starts;           /* index of each contour's first point */
    unsigned char *closed; /* 1 if the contour is closed */
    int ncont, cont_cap;
    int oom;
} cy_polyset;

void cy_polyset_init(cy_polyset *s);
void cy_polyset_reset(cy_polyset *s);
void cy_polyset_free(cy_polyset *s);
void cy_polyset_begin(cy_polyset *s);            /* starts a new open contour */
void cy_polyset_add(cy_polyset *s, cy_pt p);     /* skips exact duplicates   */
void cy_polyset_set_closed(cy_polyset *s, int closed); /* for the last contour */

static inline int cy_polyset_contour_len(const cy_polyset *s, int i)
{
    int end = i + 1 < s->ncont ? s->starts[i + 1] : s->npts;
    return end - s->starts[i];
}

/* Default flattening tolerance in device pixels. */
#define CY_FLATTEN_TOL 0.05

/* Transforms `p` by `m` and flattens its curves into `out` (appended), with
 * a maximum deviation of `tol` device pixels. Empty contours are dropped. */
void cy_path_flatten(const CyPath *p, cy_affine m, double tol, cy_polyset *out);

#endif /* CY_RASTER_PATH_H */
