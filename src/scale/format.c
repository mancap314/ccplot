/* SPDX-License-Identifier: MIT */
#include "scale/format.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Significant digits (1..digits) and decimal exponent of x, as R's
 * scientific() computes them: the fewest digits that print x the same way as
 * `digits` digits do. */
static void sig_and_exp(double x, int digits, int *nsig, int *kpower)
{
    if (x == 0) {
        *nsig = 1;
        *kpower = 0;
        return;
    }
    char buf[64];
    snprintf(buf, sizeof buf, "%.*e", digits - 1, fabs(x));
    /* buf: d.ddddde[+-]XX */
    char *e = strchr(buf, 'e');
    *kpower = atoi(e + 1);
    int last = (int)(e - buf) - 1; /* last mantissa digit */
    int ns = digits;
    while (ns > 1 && buf[last] == '0') {
        ns--;
        last--;
        if (buf[last] == '.') last--;
    }
    *nsig = ns;
}

void cc_format_numbers(const double *x, int n, int digits, char (*out)[CC_NUMBUF])
{
    if (digits < 1) digits = 1;
    if (digits > 15) digits = 15;
    int neg = 0, mxsl = 1, rgt = 0, mxns = 1, mxe = 1, any = 0;
    for (int i = 0; i < n; i++) {
        double v = x[i];
        if (v != v || isinf(v)) continue;
        any = 1;
        int ns, kp;
        sig_and_exp(v, digits, &ns, &kp);
        if (v < 0) neg = 1;
        int left = kp >= 0 ? kp + 1 : 1;
        int r = ns - kp - 1;
        if (r < 0) r = 0;
        if (left > mxsl) mxsl = left;
        if (r > rgt) rgt = r;
        if (ns > mxns) mxns = ns;
        int ed = abs(kp) >= 100 ? 3 : 2;
        if (ed > mxe) mxe = ed;
    }
    if (rgt > digits) rgt = digits; /* R caps decimals */
    int fixed_w = neg + mxsl + (rgt ? rgt + 1 : 0);
    int sci_w = neg + (mxns > 1 ? mxns + 1 : mxns) + 2 + mxe;
    int fixed = fixed_w <= sci_w; /* R_print.scipen = 0 */

    for (int i = 0; i < n; i++) {
        double v = x[i];
        if (v != v) {
            snprintf(out[i], CC_NUMBUF, "NA");
        } else if (isinf(v)) {
            snprintf(out[i], CC_NUMBUF, v > 0 ? "Inf" : "-Inf");
        } else if (!any || fixed) {
            snprintf(out[i], CC_NUMBUF, "%.*f", rgt, v);
            if (strcmp(out[i], "-0") == 0) snprintf(out[i], CC_NUMBUF, "0");
        } else {
            /* R style: mantissa with mxns-1 decimals, e+05 style exponent */
            char buf[28]; /* "-d.ddddddddddddddde+308" fits */
            snprintf(buf, sizeof buf, "%.*e", mxns - 1, v);
            char *e = strchr(buf, 'e');
            int ex = atoi(e + 1);
            *e = '\0';
            snprintf(out[i], CC_NUMBUF, "%se%c%0*d", buf, ex < 0 ? '-' : '+', mxe, abs(ex));
        }
    }
}

void cc_format_number(double x, char out[CC_NUMBUF])
{
    char tmp[1][CC_NUMBUF];
    cc_format_numbers(&x, 1, 15, tmp);
    memcpy(out, tmp[0], CC_NUMBUF);
}
