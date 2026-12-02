/* SPDX-License-Identifier: MIT */
#include "golden.h"
#include "imgcmp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef CYPLOT_SOURCE_DIR
#error "CYPLOT_SOURCE_DIR must be defined by the build"
#endif
#ifndef CYPLOT_TEST_OUTPUT_DIR
#error "CYPLOT_TEST_OUTPUT_DIR must be defined by the build"
#endif

int golden_update_mode(void)
{
    const char *v = getenv("CYPLOT_UPDATE_GOLDEN");
    return v && v[0] && strcmp(v, "0") != 0;
}

/* CYPLOT_UPDATE_GOLDEN=1 updates every golden; =name updates only that one. */
static int golden_update_this(const char *name)
{
    const char *v = getenv("CYPLOT_UPDATE_GOLDEN");
    if (!v || !v[0] || strcmp(v, "0") == 0) return 0;
    return strcmp(v, "1") == 0 || strcmp(v, name) == 0;
}

static int file_exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

golden_status golden_check(const char *name, const uint8_t *rgba, int width,
                           int height, int stride, int tol, double max_pct,
                           char *msg, size_t msg_size)
{
    char golden_path[1024], actual_path[1024], diff_path[1024];
    snprintf(golden_path, sizeof golden_path, "%s/tests/golden/%s.png", CYPLOT_SOURCE_DIR, name);
    snprintf(actual_path, sizeof actual_path, "%s/%s.png", CYPLOT_TEST_OUTPUT_DIR, name);
    snprintf(diff_path, sizeof diff_path, "%s/%s.diff.png", CYPLOT_TEST_OUTPUT_DIR, name);

    imgcmp_image actual = { width, height, stride, (uint8_t *)rgba };
    if (imgcmp_save_png(actual_path, &actual)) {
        snprintf(msg, msg_size, "cannot write %s", actual_path);
        return GOLDEN_IO_ERROR;
    }

    if (golden_update_this(name)) {
        if (imgcmp_save_png(golden_path, &actual)) {
            snprintf(msg, msg_size, "cannot write golden %s", golden_path);
            return GOLDEN_IO_ERROR;
        }
        snprintf(msg, msg_size, "updated golden %s", golden_path);
        return GOLDEN_UPDATED;
    }

    if (!file_exists(golden_path)) {
        snprintf(msg, msg_size,
                 "missing golden %s; inspect %s, then rerun with CYPLOT_UPDATE_GOLDEN=1",
                 golden_path, actual_path);
        return GOLDEN_MISSING;
    }

    imgcmp_image golden;
    if (imgcmp_load_png(golden_path, &golden)) {
        snprintf(msg, msg_size, "cannot read golden %s", golden_path);
        return GOLDEN_IO_ERROR;
    }

    golden_status st;
    if (golden.width != width || golden.height != height) {
        snprintf(msg, msg_size, "size %dx%d, golden is %dx%d (actual: %s)", width,
                 height, golden.width, golden.height, actual_path);
        st = GOLDEN_MISMATCH;
    } else {
        uint8_t *diff = malloc((size_t)width * height * 4);
        imgcmp_result r;
        imgcmp_compare(&actual, &golden, tol, &r, diff);
        double pct = 100.0 * (double)r.differing / (double)r.total;
        if (pct > max_pct) {
            if (diff) {
                imgcmp_image d = { width, height, width * 4, diff };
                imgcmp_save_png(diff_path, &d);
            }
            snprintf(msg, msg_size,
                     "%lld/%lld pixels differ (%.4f%% > %.4f%%), max delta %d > tol %d; "
                     "actual: %s, diff: %s",
                     r.differing, r.total, pct, max_pct, r.max_delta, tol, actual_path,
                     diff_path);
            st = GOLDEN_MISMATCH;
        } else {
            snprintf(msg, msg_size, "match (max delta %d)", r.max_delta);
            st = GOLDEN_MATCH;
        }
        free(diff);
    }
    imgcmp_free(&golden);
    return st;
}
