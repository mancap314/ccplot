/*
 * Dates and date-times (UTC).
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_DATA_DATETIME_H
#define CY_DATA_DATETIME_H

#include <stddef.h>

/* Days since 1970-01-01 of y-m-d (proleptic Gregorian), and back. */
long cy_days_from_civil(long y, int m, int d);
void cy_civil_from_days(long days, long *y, int *m, int *d);
int cy_days_in_month(long y, int m);

/* ISO 8601: "YYYY-MM-DD" (or with '/') to days; "YYYY-MM-DD HH:MM[:SS[.f]]"
 * (or 'T' between, optional trailing 'Z') to seconds, as UTC. 1 if the
 * whole string parses, else 0. */
int cy_parse_date(const char *s, double *days);
int cy_parse_datetime(const char *s, double *secs);

/* strftime-style formatting of a date (datetime = 0: days) or a
 * date-time (seconds): %Y %y %m %d %e %b %h %B %a %A %j %H %I %p %M %S %F
 * %T %Z %%, English names, UTC. */
void cy_format_time(double v, int datetime, const char *fmt, char *out, size_t cap);

#endif /* CY_DATA_DATETIME_H */
