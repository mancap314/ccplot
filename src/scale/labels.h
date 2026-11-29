/*
 * Label formatters (scales::label_number() & co).
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_SCALE_LABELS_H
#define CC_SCALE_LABELS_H

#include "ccplot.h"
#include "scale/scale.h"

/* Formats x[0..n-1] (data units) with f into out (empty strings for NA). */
void cc_format_labels(const CcLabelFn *f, const double *x, int n, char (*out)[CC_LABEL_MAX]);

#endif /* CC_SCALE_LABELS_H */
