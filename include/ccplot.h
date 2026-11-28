/*
 * ccplot — a ggplot2-style grammar-of-graphics plotting library in pure C11.
 * SPDX-License-Identifier: MIT
 */
#ifndef CCPLOT_H
#define CCPLOT_H

#define CCPLOT_VERSION_MAJOR 0
#define CCPLOT_VERSION_MINOR 0
#define CCPLOT_VERSION_PATCH 1
#define CCPLOT_VERSION_STRING "0.0.1"

#ifdef __cplusplus
extern "C" {
#endif

/* Library version as "MAJOR.MINOR.PATCH". */
const char *ccplot_version(void);

#ifdef __cplusplus
}
#endif

#endif /* CCPLOT_H */
