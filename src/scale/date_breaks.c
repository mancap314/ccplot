/*
 * Default breaks of date and date-time scales: about five "round" steps of
 * calendar time with labels in a format that suits the step. The rules
 * below were designed to agree with ggplot2's date scales (which use R's
 * pretty() for dates) on observed outputs:
 *
 *  - candidate steps: for date-times 1, 2, 5, 10, 15, 30 seconds and
 *    minutes and 1, 3, 6, 12 hours; for both, 1 and 2 days, weeks (from
 *    Monday), half months (the 1st and 15th), 1, 3, 6 months and 1, 2, 5,
 *    10, 20, 50, 100, 200, 500, 1000 years;
 *  - each step's run of break points starts at the step boundary at or
 *    below the low end and ends at the first one at or above the high end
 *    (multi-century steps count from the century of the low end); the step
 *    whose run has the number of intervals nearest to five wins, the finer
 *    step on ties;
 *  - with daily steps on dates a run shorter than five intervals is widened
 *    to five, the extra split around it (the larger half after); date-times
 *    get at least two intervals, added at the end;
 *  - labels: %b %d up to half months (date-times: %S below 30 seconds,
 *    %H:%M:%S at 30 seconds, %H:%M up to 3 hours, %b %d %H:%M for 6 and 12
 *    hours), %b for months and quarters (%b %Y when the range exceeds a
 *    year), %Y-%m for half years and %Y for years.
 * SPDX-License-Identifier: MIT
 */
#include "scale/date_breaks.h"
#include "data/datetime.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef enum { U_SEC, U_DAY, U_WEEK, U_HALF, U_MONTH, U_YEAR } unit;

typedef struct {
    unit u;
    int k;
} step;

static const step STEPS[] = {
    { U_SEC, 1 },        { U_SEC, 2 },         { U_SEC, 5 },         { U_SEC, 10 },        { U_SEC, 15 },
    { U_SEC, 30 },       { U_SEC, 60 },        { U_SEC, 120 },       { U_SEC, 300 },       { U_SEC, 600 },
    { U_SEC, 900 },      { U_SEC, 1800 },      { U_SEC, 3600 },      { U_SEC, 10800 },     { U_SEC, 21600 },
    { U_SEC, 43200 },    { U_DAY, 1 },         { U_DAY, 2 },         { U_WEEK, 1 },        { U_HALF, 1 },
    { U_MONTH, 1 },      { U_MONTH, 3 },       { U_MONTH, 6 },       { U_YEAR, 1 },        { U_YEAR, 2 },
    { U_YEAR, 5 },       { U_YEAR, 10 },       { U_YEAR, 20 },       { U_YEAR, 50 },       { U_YEAR, 100 },
    { U_YEAR, 200 },     { U_YEAR, 500 },      { U_YEAR, 1000 },
};
#define NSTEPS ((int)(sizeof STEPS / sizeof *STEPS))

static long floor_div(long a, long b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

/* The first break of a calendar step at or below day `lo`. */
static long first_day(step s, long lo)
{
    long y;
    int m, d;
    cc_civil_from_days(lo, &y, &m, &d);
    switch (s.u) {
    case U_DAY: return lo;
    case U_WEEK: return lo - ((lo % 7 + 7 + 3) % 7); /* back to Monday (1970-01-01 was a Thursday) */
    case U_HALF: return cc_days_from_civil(y, m, d >= 15 ? 15 : 1);
    case U_MONTH: return cc_days_from_civil(y, (m - 1) / s.k * s.k + 1, 1);
    case U_YEAR: {
        long y0 = s.k > 100 ? floor_div(y, 100) * 100 : floor_div(y, s.k) * s.k;
        return cc_days_from_civil(y0, 1, 1);
    }
    default: return lo;
    }
}

static long next_day(step s, long day)
{
    long y;
    int m, d;
    cc_civil_from_days(day, &y, &m, &d);
    switch (s.u) {
    case U_DAY: return day + s.k;
    case U_WEEK: return day + 7;
    case U_HALF: return d == 1 ? cc_days_from_civil(y, m, 15) : (m == 12 ? cc_days_from_civil(y + 1, 1, 1) : cc_days_from_civil(y, m + 1, 1));
    case U_MONTH: {
        long mm = m - 1 + s.k;
        return cc_days_from_civil(y + mm / 12, (int)(mm % 12) + 1, 1);
    }
    case U_YEAR: return cc_days_from_civil(y + s.k, 1, 1);
    default: return day + 1;
    }
}

/* The run of break points of step s covering [lo, hi] (days or seconds);
 * returns its length, or -1 when it would exceed max. */
static int run(step s, double lo, double hi, int datetime, double *out, int max)
{
    int n = 0;
    if (s.u == U_SEC) {
        if ((hi - lo) / s.k > max) return -1;
        for (double v = floor(lo / s.k) * s.k;; v += s.k) {
            if (n >= max) return -1;
            out[n++] = v;
            if (v >= hi) break;
        }
        return n;
    }
    double scale = datetime ? 86400 : 1;
    long dlo = (long)floor(lo / scale), dhi = (long)ceil(hi / scale);
    if (s.u == U_DAY && (dhi - dlo) / s.k > max) return -1;
    for (long d = first_day(s, dlo);; d = next_day(s, d)) {
        if (n >= max) return -1;
        out[n++] = (double)d * scale;
        if (d >= dhi) break;
    }
    return n;
}

static const char *format_for(step s, int datetime, double span_days)
{
    switch (s.u) {
    case U_SEC:
        if (s.k < 30) return "%S";
        if (s.k == 30) return "%H:%M:%S";
        if (s.k <= 10800) return "%H:%M";
        return "%b %d %H:%M";
    case U_DAY:
    case U_WEEK:
    case U_HALF: return "%b %d";
    case U_MONTH:
        if (s.k == 1) return "%b";
        if (s.k == 3) return span_days > 365 ? "%b %Y" : "%b";
        return "%Y-%m";
    case U_YEAR: return "%Y";
    }
    return "%Y-%m-%d";
}

int cc_date_breaks(double lo, double hi, int datetime, double *out, char (*labels)[CC_LABEL_MAX], int max)
{
    if (!isfinite(lo) || !isfinite(hi) || max < 2) return 0;
    if (hi < lo) {
        double t = lo;
        lo = hi, hi = t;
    }
    if (!datetime) lo = floor(lo), hi = floor(hi) + (hi > floor(hi) ? 1 : 0);
    double buf[1024];
    int best_s = -1, best_score = 1 << 30;
    for (int i = 0; i < NSTEPS; i++) {
        if (!datetime && STEPS[i].u == U_SEC) continue;
        int n = run(STEPS[i], lo, hi, datetime, buf, 1024);
        if (n < 0) continue;
        int score = abs(n - 1 - 5);
        if (score < best_score) best_score = score, best_s = i;
    }
    if (best_s < 0) return 0;
    step s = STEPS[best_s];
    int n = run(s, lo, hi, datetime, buf, 1024);
    if (!datetime && s.u == U_DAY && s.k == 1 && n - 1 < 5) { /* widen to five days */
        int pad = 5 - (n - 1);
        double first = buf[0] - pad / 2; /* the larger half goes after */
        n += pad;
        for (int i = 0; i < n && i < 1024; i++) buf[i] = first + i;
    }
    while (datetime && n - 1 < 2 && n < 1024) { /* min.n intervals */
        double v = buf[n - 1];
        buf[n] = s.u == U_SEC ? v + s.k : v + 86400;
        n++;
    }
    if (n > max) n = max;
    double span_days = (hi - lo) / (datetime ? 86400 : 1);
    const char *fmt = format_for(s, datetime, span_days);
    for (int i = 0; i < n; i++) {
        out[i] = buf[i];
        if (labels) cc_format_time(buf[i], datetime, fmt, labels[i], CC_LABEL_MAX);
    }
    return n;
}

/* ------------------------------------------------------------------------ */
/* Width breaks: date_breaks = "5 years" (scales::breaks_width / fullseq)   */
/* ------------------------------------------------------------------------ */

int cc_date_width_parse(const char *spec, int *mult, char *unit_out)
{
    if (!spec) return 0;
    while (*spec == ' ') spec++;
    char *end;
    long k = strtol(spec, &end, 10);
    if (end == spec) k = 1;
    if (k <= 0) return 0;
    while (*end == ' ') end++;
    static const struct {
        const char *name;
        char u;
    } units[] = { { "sec", 's' }, { "min", 'm' }, { "hour", 'h' }, { "day", 'd' },
                  { "week", 'w' }, { "month", 'M' }, { "year", 'y' } };
    for (size_t i = 0; i < sizeof units / sizeof *units; i++) {
        size_t n = strlen(units[i].name);
        if (strncmp(end, units[i].name, n) != 0) continue;
        const char *rest = end + n;
        if (*rest == 's') rest++;
        while (*rest == ' ') rest++;
        if (*rest) return 0;
        *mult = (int)k;
        *unit_out = units[i].u;
        return 1;
    }
    return 0;
}

/* The calendar boundary at or below t for a width unit (cut(t, "k unit")
 * starts at the boundary of the unit itself; seconds, minutes and days
 * round to the nearest multiple, as scales' floor_date / floor_time). */
static double width_floor(double t, int datetime, int k, char u)
{
    double day_s = datetime ? 86400 : 1;
    if (u == 's') return nearbyint(t / k) * k;
    if (u == 'm') return nearbyint(t / (60.0 * k)) * 60.0 * k;
    if (u == 'h') return floor(t / 3600) * 3600;
    if (u == 'd') return datetime ? floor(t / 86400) * 86400 : nearbyint(t / k) * k;
    long d = (long)floor(t / day_s), y;
    int m, dd;
    cc_civil_from_days(d, &y, &m, &dd);
    long out = d;
    if (u == 'w') out = d - ((d % 7 + 7 + 3) % 7);
    else if (u == 'M') out = cc_days_from_civil(y, m, 1);
    else if (u == 'y') out = cc_days_from_civil(y, 1, 1);
    return (double)out * day_s;
}

static double width_add(double t, int datetime, int k, char u)
{
    double day_s = datetime ? 86400 : 1;
    switch (u) {
    case 's': return t + k;
    case 'm': return t + 60.0 * k;
    case 'h': return t + 3600.0 * k;
    case 'd': return t + k * day_s;
    case 'w': return t + 7.0 * k * day_s;
    default: break;
    }
    long d = (long)floor(t / day_s), y;
    int m, dd;
    cc_civil_from_days(d, &y, &m, &dd);
    if (u == 'M') {
        long mm = m - 1 + k;
        return (double)cc_days_from_civil(y + floor_div(mm, 12), (int)(mm - floor_div(mm, 12) * 12) + 1, dd) * day_s;
    }
    return (double)cc_days_from_civil(y + k, m, dd) * day_s;
}

int cc_date_width_breaks(double lo, double hi, int datetime, const char *spec, double *out, int max)
{
    int k;
    char u;
    if (!cc_date_width_parse(spec, &k, &u) || !isfinite(lo) || !isfinite(hi)) return 0;
    if (hi < lo) {
        double t = lo;
        lo = hi, hi = t;
    }
    if (!datetime && (u == 's' || u == 'm' || u == 'h')) return 0;
    /* ceiling: one unit up, then floored (scales' ceiling_date / _time) */
    static const double up_days[] = { ['d'] = 1, ['w'] = 7, ['M'] = 31, ['y'] = 365 };
    double up;
    if (datetime) {
        static const double secs[] = { ['s'] = 1, ['m'] = 60, ['h'] = 3600, ['d'] = 86400,
                                       ['w'] = 604800, ['M'] = 2592000, ['y'] = 31536000 };
        up = k * secs[(unsigned char)u];
    } else {
        up = k * up_days[(unsigned char)u];
    }
    double first = width_floor(lo, datetime, k, u), last = width_floor(hi + up, datetime, k, u);
    int n = 0;
    for (double t = first; t <= last + 1e-9 && n < max; t = width_add(t, datetime, k, u)) out[n++] = t;
    return n;
}

void cc_date_default_format(const double *v, int n, int datetime, char (*labels)[CC_LABEL_MAX])
{
    /* format(): dates as %Y-%m-%d; date-times drop zero seconds, and the
     * time when every value is at midnight */
    const char *fmt = "%Y-%m-%d";
    if (datetime) {
        int secs = 0, times = 0;
        for (int i = 0; i < n; i++) {
            if (!isfinite(v[i])) continue;
            double sod = v[i] - floor(v[i] / 86400) * 86400;
            if (fmod(sod, 60) != 0) secs = 1;
            if (sod != 0) times = 1;
        }
        fmt = secs ? "%Y-%m-%d %H:%M:%S" : times ? "%Y-%m-%d %H:%M" : "%Y-%m-%d";
    }
    for (int i = 0; i < n; i++) cc_format_time(v[i], datetime, fmt, labels[i], CC_LABEL_MAX);
}
