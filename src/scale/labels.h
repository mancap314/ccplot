/*
 * Label formatters (scales::label_number() & co).
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_SCALE_LABELS_H
#define CY_SCALE_LABELS_H

#include "cyplot.h"
#include "scale/scale.h"

/* Formats x[0..n-1] (data units) with f into out (empty strings for NA). */
void cy_format_labels(const CyLabelFn *f, const double *x, int n, char (*out)[CY_LABEL_MAX]);

#endif /* CY_SCALE_LABELS_H */
