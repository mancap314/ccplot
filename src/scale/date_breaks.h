/*
 * Default breaks and labels of date / date-time scales.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_SCALE_DATE_BREAKS_H
#define CC_SCALE_DATE_BREAKS_H

#include "scale/scale.h"

/* Breaks covering [lo, hi] (days for dates, seconds for date-times) with
 * their labels (labels may be NULL). Returns the count (at most max). */
int cc_date_breaks(double lo, double hi, int datetime, double *out, char (*labels)[CC_LABEL_MAX], int max);

/* date_breaks / date_minor_breaks specs: "5 years", "1 month", "2 weeks",
 * "3 days", "6 hours", "30 mins", "10 secs" (units singular or plural).
 * 1 if valid (mult and unit 's','m','h','d','w','M','y'). */
int cc_date_width_parse(const char *spec, int *mult, char *unit);

/* Breaks every `spec` from the calendar boundary at or below lo to one at
 * or above hi (scales::breaks_width()). Returns the count. */
int cc_date_width_breaks(double lo, double hi, int datetime, const char *spec, double *out, int max);

/* R's format() of dates / date-times. */
void cc_date_default_format(const double *v, int n, int datetime, char (*labels)[CC_LABEL_MAX]);

#endif /* CC_SCALE_DATE_BREAKS_H */
