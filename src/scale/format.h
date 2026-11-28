/*
 * Number formatting compatible with R's format() / as.character().
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_SCALE_FORMAT_H
#define CC_SCALE_FORMAT_H

#define CC_NUMBUF 40

/*
 * Formats x[0..n-1] together, as R's format(x, digits = digits, trim = TRUE)
 * does. Each value gets the fewest significant digits (at most `digits`)
 * that represent it, the vector shares a common number of decimals, and
 * fixed notation is used unless scientific is narrower ("1e+06"). NA is
 * "NA", infinities are "Inf" and "-Inf".
 * Axis labels use digits = 7. as.character() uses digits = 15, one value
 * at a time.
 */
void cc_format_numbers(const double *x, int n, int digits, char (*out)[CC_NUMBUF]);

/* as.character() of one double (15 significant digits). */
void cc_format_number(double x, char out[CC_NUMBUF]);

#endif /* CC_SCALE_FORMAT_H */
