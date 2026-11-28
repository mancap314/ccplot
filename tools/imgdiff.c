/*
 * imgdiff: compare two PNG images with a per-channel tolerance.
 * SPDX-License-Identifier: MIT
 *
 *   imgdiff a.png b.png [--tol N] [--max-pct P] [--diff out.png]
 *
 * --tol N      max per-channel difference still treated as equal (default 2)
 * --max-pct P  percentage of differing pixels allowed (default 0)
 * --diff F     write a diff visualisation (differing pixels in red)
 *
 * Exit status: 0 = match, 1 = images differ, 2 = usage or I/O error.
 */
#include "imgcmp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int usage(void)
{
    fprintf(stderr,
            "usage: imgdiff a.png b.png [--tol N] [--max-pct P] [--diff out.png]\n");
    return 2;
}

int main(int argc, char **argv)
{
    const char *pa = NULL, *pb = NULL, *pdiff = NULL;
    int tol = 2;
    double max_pct = 0.0;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--tol") && i + 1 < argc) tol = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--max-pct") && i + 1 < argc) max_pct = atof(argv[++i]);
        else if (!strcmp(argv[i], "--diff") && i + 1 < argc) pdiff = argv[++i];
        else if (argv[i][0] == '-') return usage();
        else if (!pa) pa = argv[i];
        else if (!pb) pb = argv[i];
        else return usage();
    }
    if (!pa || !pb) return usage();

    imgcmp_image a, b;
    if (imgcmp_load_png(pa, &a)) { fprintf(stderr, "imgdiff: cannot read %s\n", pa); return 2; }
    if (imgcmp_load_png(pb, &b)) { fprintf(stderr, "imgdiff: cannot read %s\n", pb); imgcmp_free(&a); return 2; }

    int status;
    if (a.width != b.width || a.height != b.height) {
        printf("size mismatch: %dx%d vs %dx%d\n", a.width, a.height, b.width, b.height);
        status = 1;
    } else {
        uint8_t *diff = pdiff ? malloc((size_t)a.width * a.height * 4) : NULL;
        imgcmp_result r;
        imgcmp_compare(&a, &b, tol, &r, diff);
        double pct = 100.0 * (double)r.differing / (double)r.total;
        status = pct > max_pct ? 1 : 0;
        printf("%s: %lld / %lld pixels differ (%.4f%%), max channel delta %d, tol %d\n",
               status ? "DIFFER" : "MATCH", r.differing, r.total, pct, r.max_delta, tol);
        if (diff) {
            imgcmp_image d = { a.width, a.height, a.width * 4, diff };
            if (imgcmp_save_png(pdiff, &d)) {
                fprintf(stderr, "imgdiff: cannot write %s\n", pdiff);
                status = 2;
            }
            free(diff);
        }
    }
    imgcmp_free(&a);
    imgcmp_free(&b);
    return status;
}
