/*
 * Dates (days since 1970-01-01) and date-times (seconds since 1970-01-01
 * 00:00:00 UTC) in the proleptic Gregorian calendar: conversions, ISO 8601
 * parsing and strftime-style formatting (C locale names, UTC).
 * SPDX-License-Identifier: MIT
 */
#include "data/datetime.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int is_leap(long y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

int cy_days_in_month(long y, int m)
{
    static const int d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return m == 2 && is_leap(y) ? 29 : d[m - 1];
}

/* Days from 1970-01-01 to y-m-d: whole 400-year eras of 146097 days, then
 * years counted from March so that the leap day ends the year. */
long cy_days_from_civil(long y, int m, int d)
{
    long yy = m <= 2 ? y - 1 : y;
    long era = (yy >= 0 ? yy : yy - 399) / 400;
    long yoe = yy - era * 400;                              /* [0, 399] */
    long mp = (m + 9) % 12;                                 /* March = 0 */
    long doy = (153 * mp + 2) / 5 + d - 1;                  /* [0, 365] */
    long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;       /* [0, 146096] */
    return era * 146097 + doe - 719468;                     /* 719468: 0000-03-01 to 1970-01-01 */
}

void cy_civil_from_days(long z, long *y, int *m, int *d)
{
    z += 719468;
    long era = (z >= 0 ? z : z - 146096) / 146097;
    long doe = z - era * 146097;
    long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *m = (int)(mp < 10 ? mp + 3 : mp - 9);
    *y = yoe + era * 400 + (*m <= 2);
}

/* Reads exactly `n` digits. */
static int digits(const char **s, int n, long *out)
{
    long v = 0;
    for (int i = 0; i < n; i++) {
        if ((*s)[i] < '0' || (*s)[i] > '9') return 0;
        v = v * 10 + ((*s)[i] - '0');
    }
    *s += n;
    *out = v;
    return 1;
}

/* YYYY-MM-DD or YYYY/MM/DD at *s, advancing past it. */
static int date_part(const char **s, long *days)
{
    long y, m, d;
    const char *p = *s;
    if (!digits(&p, 4, &y)) return 0;
    char sep = *p;
    if (sep != '-' && sep != '/') return 0;
    p++;
    if (!digits(&p, 2, &m) || *p != sep) return 0;
    p++;
    if (!digits(&p, 2, &d)) return 0;
    if (m < 1 || m > 12 || d < 1 || d > cy_days_in_month(y, (int)m)) return 0;
    *days = cy_days_from_civil(y, (int)m, (int)d);
    *s = p;
    return 1;
}

static const char *skip_blank(const char *s)
{
    while (*s == ' ' || *s == '\t') s++;
    return s;
}

int cy_parse_date(const char *s, double *days)
{
    long d;
    s = skip_blank(s);
    if (!date_part(&s, &d) || *skip_blank(s)) return 0;
    *days = (double)d;
    return 1;
}

int cy_parse_datetime(const char *s, double *secs)
{
    long d, hh, mm, ss = 0;
    s = skip_blank(s);
    if (!date_part(&s, &d)) return 0;
    if (*s != ' ' && *s != 'T') return 0;
    s++;
    if (!digits(&s, 2, &hh) || *s != ':') return 0;
    s++;
    if (!digits(&s, 2, &mm)) return 0;
    double frac = 0;
    if (*s == ':') {
        s++;
        if (!digits(&s, 2, &ss)) return 0;
        if (*s == '.') { /* fractional seconds */
            double scale = 0.1;
            s++;
            if (*s < '0' || *s > '9') return 0;
            while (*s >= '0' && *s <= '9') frac += (*s++ - '0') * scale, scale /= 10;
        }
    }
    if (*s == 'Z') s++;
    if (*skip_blank(s) || hh > 23 || mm > 59 || ss > 60) return 0;
    *secs = (double)d * 86400 + (double)(hh * 3600 + mm * 60 + ss) + frac;
    return 1;
}

static const char *const MONTHS[12] = { "January", "February", "March",     "April",   "May",      "June",
                                        "July",    "August",   "September", "October", "November", "December" };
static const char *const DAYS[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };

void cy_format_time(double v, int datetime, const char *fmt, char *out, size_t cap)
{
    if (!cap) return;
    out[0] = '\0';
    if (!isfinite(v)) {
        snprintf(out, cap, "NA");
        return;
    }
    double secs = datetime ? v : v * 86400;
    double day = floor(secs / 86400);
    double sod = secs - day * 86400; /* seconds of the day */
    long y;
    int m, d;
    cy_civil_from_days((long)day, &y, &m, &d);
    int hh = (int)(sod / 3600), mi = (int)(fmod(sod, 3600) / 60), ss = (int)fmod(sod, 60);
    int wday = (int)(((long)day % 7 + 7 + 4) % 7); /* 1970-01-01 was a Thursday */
    long yday = (long)day - cy_days_from_civil(y, 1, 1) + 1;
    size_t o = 0;
    for (const char *f = fmt; *f && o + 1 < cap; f++) {
        char buf[32];
        if (*f != '%' || !f[1]) {
            out[o++] = *f;
            continue;
        }
        switch (*++f) {
        case 'Y': snprintf(buf, sizeof buf, "%ld", y); break;
        case 'y': snprintf(buf, sizeof buf, "%02ld", ((y % 100) + 100) % 100); break;
        case 'm': snprintf(buf, sizeof buf, "%02d", m); break;
        case 'd': snprintf(buf, sizeof buf, "%02d", d); break;
        case 'e': snprintf(buf, sizeof buf, "%2d", d); break;
        case 'b':
        case 'h': snprintf(buf, sizeof buf, "%.3s", MONTHS[m - 1]); break;
        case 'B': snprintf(buf, sizeof buf, "%s", MONTHS[m - 1]); break;
        case 'a': snprintf(buf, sizeof buf, "%.3s", DAYS[wday]); break;
        case 'A': snprintf(buf, sizeof buf, "%s", DAYS[wday]); break;
        case 'j': snprintf(buf, sizeof buf, "%03ld", yday); break;
        case 'H': snprintf(buf, sizeof buf, "%02d", hh); break;
        case 'I': snprintf(buf, sizeof buf, "%02d", hh % 12 ? hh % 12 : 12); break;
        case 'p': snprintf(buf, sizeof buf, "%s", hh < 12 ? "AM" : "PM"); break;
        case 'M': snprintf(buf, sizeof buf, "%02d", mi); break;
        case 'S': snprintf(buf, sizeof buf, "%02d", ss); break;
        case 'F': snprintf(buf, sizeof buf, "%ld-%02d-%02d", y, m, d); break;
        case 'T': snprintf(buf, sizeof buf, "%02d:%02d:%02d", hh, mi, ss); break;
        case 'Z': snprintf(buf, sizeof buf, "UTC"); break;
        case '%': snprintf(buf, sizeof buf, "%%"); break;
        default: snprintf(buf, sizeof buf, "%%%c", *f); break;
        }
        for (const char *b = buf; *b && o + 1 < cap; b++) out[o++] = *b;
    }
    out[o] = '\0';
}
