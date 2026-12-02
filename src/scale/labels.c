/*
 * Label formatters (the scales package's label_number(), label_comma(),
 * label_percent(), label_dollar(), label_scientific(); MIT).
 * SPDX-License-Identifier: MIT
 */
#include "scale/labels.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* scales:::precision(): a power of ten one digit below the smallest gap
 * between distinct values, raised by ten when every value is a multiple of
 * ten of it, at most 1. */
static double precision(const double *x, int n)
{
    double *v = malloc((size_t)(n > 0 ? n : 1) * sizeof *v);
    if (!v) return 1;
    int m = 0;
    for (int i = 0; i < n; i++)
        if (isfinite(x[i])) v[m++] = x[i];
    for (int i = 1; i < m; i++) /* insertion sort: break lists are short */
        for (int j = i; j > 0 && v[j - 1] > v[j]; j--) {
            double t = v[j];
            v[j] = v[j - 1], v[j - 1] = t;
        }
    double gap = INFINITY;
    int distinct = m > 0;
    for (int i = 1; i < m; i++)
        if (v[i] != v[i - 1]) gap = fmin(gap, v[i] - v[i - 1]), distinct++;
    double p = 1;
    if (distinct > 1 && gap >= sqrt(DBL_EPSILON)) {
        p = pow(10, floor(log10(gap)) - 1);
        int all_tens = 1;
        for (int i = 0; i < m && all_tens; i++) all_tens = fmod(nearbyint(v[i] / p), 10) == 0;
        if (all_tens) p *= 10;
        p = fmin(p, 1);
    }
    free(v);
    return p;
}

/* Decimals needed to show v with at most `sig` significant digits, without
 * trailing zeros. */
static int decimals_needed(double v, int sig)
{
    if (v == 0 || !isfinite(v)) return 0;
    int d = sig - 1 - (int)floor(log10(fabs(v)));
    if (d <= 0) return 0;
    if (d > 15) d = 15;
    char buf[64];
    snprintf(buf, sizeof buf, "%.*f", d, fabs(v));
    int len = (int)strlen(buf);
    while (d > 0 && buf[len - 1] == '0') len--, d--;
    return d;
}

/* Inserts `mark` between groups of three digits of the integer part. */
static void group_digits(const char *num, const char *mark, const char *dec, char *out, size_t cap)
{
    const char *dot = strchr(num, '.');
    size_t ilen = dot ? (size_t)(dot - num) : strlen(num), o = 0;
    for (size_t i = 0; i < ilen && o + 8 < cap; i++) {
        if (i > 0 && (ilen - i) % 3 == 0 && mark)
            for (const char *m = mark; *m && o + 1 < cap; m++) out[o++] = *m;
        out[o++] = num[i];
    }
    if (dot) {
        for (const char *m = dec; *m && o + 1 < cap; m++) out[o++] = *m;
        for (const char *p = dot + 1; *p && o + 1 < cap; p++) out[o++] = *p;
    }
    out[o] = '\0';
}

static void number(const CyLabelFn *f, const double *x, int n, char (*out)[CY_LABEL_MAX], double accuracy)
{
    double scale = f->scale;
    double *sx = malloc((size_t)(n > 0 ? n : 1) * sizeof *sx);
    if (!sx) return;
    for (int i = 0; i < n; i++) sx[i] = x[i] * scale;
    if (!(accuracy == accuracy)) accuracy = precision(sx, n);
    int nsmall = (int)-floor(log10(accuracy));
    nsmall = nsmall < 0 ? 0 : nsmall > 20 ? 20 : nsmall;
    /* round to the accuracy, then one common number of decimals (format():
     * up to 7 significant digits, at least nsmall) */
    int dec = nsmall;
    for (int i = 0; i < n; i++) {
        sx[i] = isfinite(x[i]) ? nearbyint(x[i] / (accuracy / scale)) * (accuracy / scale) * scale : sx[i];
        int d = decimals_needed(sx[i], 7);
        if (d > dec) dec = d;
    }
    const char *dm = f->decimal_mark ? f->decimal_mark : ".";
    for (int i = 0; i < n; i++) {
        if (!(x[i] == x[i])) {
            out[i][0] = '\0';
            continue;
        }
        const char *neg = sx[i] < 0 && nearbyint(fabs(sx[i]) * pow(10, dec)) != 0 ? "-" : "";
        if (isinf(x[i])) {
            snprintf(out[i], CY_LABEL_MAX, "%s", x[i] > 0 ? "Inf" : "-Inf");
            continue;
        }
        char raw[64], grouped[96];
        snprintf(raw, sizeof raw, "%.*f", dec, fabs(sx[i]));
        group_digits(raw, f->big_mark, dm, grouped, sizeof grouped);
        char full[256];
        snprintf(full, sizeof full, "%s%s%s%s", neg, f->prefix ? f->prefix : "", grouped, f->suffix ? f->suffix : "");
        snprintf(out[i], CY_LABEL_MAX, "%.*s", CY_LABEL_MAX - 1, full);
    }
    free(sx);
}

/* format(signif(x * scale, digits), scientific = TRUE): a common number of
 * mantissa digits, the exponent with a sign and at least two digits. */
static void scientific(const CyLabelFn *f, const double *x, int n, char (*out)[CY_LABEL_MAX])
{
    int digits = f->digits > 0 ? f->digits : 3, md = 0;
    double *v = malloc((size_t)(n > 0 ? n : 1) * sizeof *v);
    if (!v) return;
    for (int i = 0; i < n; i++) {
        double s = x[i] * f->scale;
        if (s != 0 && isfinite(s)) {
            double e = floor(log10(fabs(s)));
            double p = pow(10, digits - 1 - e);
            s = nearbyint(s * p) / p; /* signif() */
            double mant = s / pow(10, floor(log10(fabs(s))));
            int d = decimals_needed(mant, digits);
            if (d > md) md = d;
        }
        v[i] = s;
    }
    const char *dm = f->decimal_mark ? f->decimal_mark : ".";
    for (int i = 0; i < n; i++) {
        if (!(v[i] == v[i])) {
            out[i][0] = '\0';
            continue;
        }
        int e = v[i] == 0 ? 0 : (int)floor(log10(fabs(v[i])));
        double mant = v[i] == 0 ? 0 : v[i] / pow(10, e);
        if (fabs(nearbyint(mant * pow(10, md))) >= 10 * pow(10, md)) mant /= 10, e++;
        char m[48], md_s[56];
        snprintf(m, sizeof m, "%.*f", md, mant);
        group_digits(m, NULL, dm, md_s, sizeof md_s);
        char full[256];
        snprintf(full, sizeof full, "%s%se%c%02d%s", f->prefix ? f->prefix : "", md_s, e < 0 ? '-' : '+', abs(e),
                 f->suffix ? f->suffix : "");
        snprintf(out[i], CY_LABEL_MAX, "%.*s", CY_LABEL_MAX - 1, full);
    }
    free(v);
}

void cy_format_labels(const CyLabelFn *f, const double *x, int n, char (*out)[CY_LABEL_MAX])
{
    if (n <= 0) return;
    if (f->kind_ == CY_LABEL_SCIENTIFIC) {
        scientific(f, x, n, out);
        return;
    }
    double accuracy = f->accuracy;
    if (f->kind_ == CY_LABEL_DOLLAR && !(accuracy == accuracy)) {
        /* needs_cents(): fractional values, all below largest_with_cents */
        double big = f->largest_with_cents == f->largest_with_cents ? f->largest_with_cents : 1e5;
        int frac = 0, small = 1;
        for (int i = 0; i < n; i++) {
            if (!isfinite(x[i])) continue;
            double s = x[i] * f->scale;
            if (fabs(s) > big) small = 0;
            if (s != floor(s)) frac = 1;
        }
        accuracy = small && frac ? 0.01 : 1;
    }
    number(f, x, n, out, accuracy);
}
