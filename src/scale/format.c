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

double cc_tie_even(double x, int sig)
{
    if (!isfinite(x) || x == 0 || sig < 1 || sig > 15) return x;
    double ax = fabs(x);
    char buf[48];
    snprintf(buf, sizeof buf, "%.*e", sig - 1, ax);
    /* mantissa digits M and exponent: ax ~ M * 10^q */
    unsigned long long m = 0;
    const char *c = buf;
    for (; *c && *c != 'e'; c++)
        if (*c >= '0' && *c <= '9') m = m * 10 + (unsigned)(*c - '0');
    if (*c != 'e') return x;
    int q = atoi(c + 1) - (sig - 1);
    /* the midpoints (2M - 1) / 2 and (2M + 1) / 2, in units of 10^q */
    for (int side = -1; side <= 1; side += 2) {
        if (side < 0 && m == 0) continue;
        unsigned long long k = 2 * m + (unsigned long long)(long long)side; /* odd */
        double mid;
        if (q >= 0) {
            if (q > 15) continue;
            unsigned long long p10 = 1;
            for (int i = 0; i < q; i++) p10 *= 10;
            if (k > (1ULL << 53) / p10) continue;
            mid = (double)(k * p10) / 2; /* exact: below 2^53, halved */
        } else {
            /* k / (2 * 10^-q) is exact only if 5^-q divides k */
            unsigned long long p5 = 1;
            int ok = 1;
            for (int i = 0; i < -q && ok; i++) {
                if (p5 > ~0ULL / 5) ok = 0;
                else p5 *= 5;
            }
            if (!ok || k % p5) continue;
            unsigned long long r = k / p5;
            if (r > (1ULL << 53)) continue;
            mid = ldexp((double)r, q - 1);
        }
        if (mid != ax) continue;
        /* a tie between L = M - 1 or M and U = L + 1: towards the even one */
        unsigned long long lo = side < 0 ? m - 1 : m;
        int down = lo % 2 == 0;
        double t = nextafter(ax, down ? 0.0 : INFINITY);
        return x < 0 ? -t : t;
    }
    return x;
}
