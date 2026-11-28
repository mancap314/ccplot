/*
 * Axis breaks: extended Wilkinson algorithm and regular minor breaks.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_SCALE_BREAKS_H
#define CC_SCALE_BREAKS_H

/*
 * Extended Wilkinson labelling (Talbot, Lin & Hanrahan, "An Extension of
 * Wilkinson's Algorithm for Positioning Tick Labels on Axes", InfoVis 2010),
 * with the defaults of scales::extended_breaks(): about m = 5 labels,
 * Q = {1, 5, 2, 2.5, 4, 3}, weights {0.25, 0.2, 0.5, 0.05}, loose labelling
 * not required. Writes up to `max` breaks covering roughly [dmin, dmax] and
 * returns the count (0 for non-finite input; 1 for a zero range).
 */
int cc_extended_breaks(double dmin, double dmax, int m, double *out, int max);

/*
 * ggplot2's default minor breaks (scales::regular_minor_breaks with n = 2):
 * midpoints between major breaks, extended one major step beyond them
 * towards the limits, kept inside [lo, hi]. Major positions are excluded.
 * Returns the count.
 */
int cc_minor_breaks(const double *major, int nmajor, double lo, double hi, double *out, int max);

#endif /* CC_SCALE_BREAKS_H */
