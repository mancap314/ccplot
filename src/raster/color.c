/* SPDX-License-Identifier: MIT */
#include "raster/color.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int hexdigit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int parse_hex(const char *s, cc_rgba *out)
{
    size_t n = strlen(s);
    int d[8];
    for (size_t i = 1; i < n; i++) {
        d[i - 1] = hexdigit(s[i]);
        if (d[i - 1] < 0) return -1;
    }
    int r, g, b, a = 255;
    switch (n) {
    case 9: a = 16 * d[6] + d[7]; /* fall through */
    case 7:
        r = 16 * d[0] + d[1];
        g = 16 * d[2] + d[3];
        b = 16 * d[4] + d[5];
        break;
    case 5: a = 17 * d[3]; /* fall through */
    case 4:
        r = 17 * d[0];
        g = 17 * d[1];
        b = 17 * d[2];
        break;
    default:
        return -1;
    }
    *out = cc_rgba8(r, g, b, a);
    return 0;
}

static int cmp_name(const void *key, const void *elem)
{
    return strcmp((const char *)key, ((const cc_named_color *)elem)->name);
}

int cc_color_parse(const char *spec, cc_rgba *out)
{
    cc_rgba black = { 0, 0, 0, 1 };
    *out = black;
    if (!spec || !spec[0]) return -1;
    if (spec[0] == '#') {
        if (parse_hex(spec, out) == 0) return 0;
        *out = black;
        return -1;
    }
    if (strcmp(spec, "NA") == 0) {
        cc_rgba t = { 1, 1, 1, 0 };
        *out = t;
        return 0;
    }
    /* normalise like R's StrMatch: drop spaces, lower-case */
    char key[64];
    size_t k = 0;
    for (const char *p = spec; *p; p++) {
        if (*p == ' ') continue;
        if (k + 1 >= sizeof key) return -1;
        char ch = *p;
        if (ch >= 'A' && ch <= 'Z') ch = (char)(ch - 'A' + 'a');
        key[k++] = ch;
    }
    key[k] = '\0';
    if (strcmp(key, "transparent") == 0) {
        cc_rgba t = { 1, 1, 1, 0 };
        *out = t;
        return 0;
    }
    const cc_named_color *c =
        bsearch(key, cc_color_names, CC_NUM_COLOR_NAMES, sizeof cc_color_names[0], cmp_name);
    if (!c) return -1;
    *out = cc_rgba8(c->r, c->g, c->b, 255);
    return 0;
}

/* --- HCL, ported from R's grDevices (colors.c: hcl2rgb, gtrans) ---------- */

#define WHITE_Y 100.000
#define WHITE_u 0.1978398
#define WHITE_v 0.4683363
#define GAMMA 2.4

static double gtrans(double u)
{
    if (u > 0.00304) return 1.055 * pow(u, 1.0 / GAMMA) - 0.055;
    return 12.92 * u;
}

static void hcl2rgb(double h, double c, double l, double *R, double *G, double *B)
{
    if (l <= 0.0) {
        *R = *G = *B = 0.0;
        return;
    }
    double L, U, V, u, v, X, Y, Z;
    h = h * 0.01745329251994329576; /* degrees to radians */
    L = l;
    U = c * cos(h);
    V = c * sin(h);
    if (L <= 0 && U == 0 && V == 0) {
        X = 0; Y = 0; Z = 0;
    } else {
        Y = WHITE_Y * ((L > 7.999592) ? pow((L + 16) / 116, 3) : L / 903.3);
        u = U / (13 * L) + WHITE_u;
        v = V / (13 * L) + WHITE_v;
        X = 9.0 * Y * u / (4 * v);
        Z = -X / 3 - 5 * Y + 3 * Y / v;
    }
    *R = gtrans((3.240479 * X - 1.537150 * Y - 0.498535 * Z) / WHITE_Y);
    *G = gtrans((-0.969256 * X + 1.875992 * Y + 0.041556 * Z) / WHITE_Y);
    *B = gtrans((0.055648 * X - 0.204043 * Y + 1.057311 * Z) / WHITE_Y);
}

static int clamp255(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

cc_rgba cc_hcl(double h, double c, double l, double alpha)
{
    double r, g, b;
    hcl2rgb(h, c, l, &r, &g, &b);
    /* R: (int)(255 * x + .5), then FixupColor clamps to [0, 255]. NaN -> 0. */
    int ir = (r == r) ? clamp255((int)(255 * r + .5)) : 0;
    int ig = (g == g) ? clamp255((int)(255 * g + .5)) : 0;
    int ib = (b == b) ? clamp255((int)(255 * b + .5)) : 0;
    if (alpha < 0) alpha = 0;
    if (alpha > 1) alpha = 1;
    int ia = (int)(255 * alpha + .5);
    return cc_rgba8(ir, ig, ib, ia);
}

static int to8(float v)
{
    if (!(v > 0)) return 0;
    if (v >= 1) return 255;
    return (int)(v * 255.0f + 0.5f);
}

void cc_color_to_hex(cc_rgba c, char buf[10])
{
    int a = to8(c.a);
    if (a == 255)
        snprintf(buf, 10, "#%02X%02X%02X", to8(c.r), to8(c.g), to8(c.b));
    else
        snprintf(buf, 10, "#%02X%02X%02X%02X", to8(c.r), to8(c.g), to8(c.b), a);
}
