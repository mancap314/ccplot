/* SPDX-License-Identifier: MIT */
#include "raster/color.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CC_HCL_PI 3.14159265358979323846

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

/* --- HCL -> sRGB ----------------------------------------------------------
 *
 * Standard colorimetry: polar CIE-LUV (hue, chroma, luminance) -> CIE-LUV ->
 * CIE-XYZ (D65 reference white) -> linear sRGB -> gamma-encoded sRGB. The
 * numeric constants (white point chromaticity u'v', the XYZ->sRGB matrix, the
 * L* threshold and the gamma curve) are the ones R uses, so channel values
 * round to exactly the same 8-bit results as R's hcl().
 */

static const double D65_UN = 0.1978398; /* u' of the D65 white point */
static const double D65_VN = 0.4683363; /* v' of the D65 white point */

/* Linear light -> sRGB-style gamma encoding (exponent 2.4). */
static double srgb_encode(double lin)
{
    return lin > 0.00304 ? 1.055 * pow(lin, 1.0 / 2.4) - 0.055 : 12.92 * lin;
}

/* Rounds an encoded channel to 8 bits like R: (int)(255 x + 0.5), clamped. */
static int channel8(double x)
{
    if (x != x) return 0; /* NaN */
    int v = (int)(255.0 * x + 0.5);
    return v < 0 ? 0 : v > 255 ? 255 : v;
}

cc_rgba cc_hcl(double h, double c, double l, double alpha)
{
    double lin[3] = { 0, 0, 0 };
    if (l > 0) {
        double hr = h * (CC_HCL_PI / 180.0);
        double U = c * cos(hr), V = c * sin(hr);
        /* L* -> relative luminance Y (Y_white = 1) */
        double Y = l > 7.999592 ? pow((l + 16.0) / 116.0, 3.0) : l / 903.3;
        double up = U / (13.0 * l) + D65_UN, vp = V / (13.0 * l) + D65_VN;
        double X = 9.0 * Y * up / (4.0 * vp);
        double Z = -X / 3.0 - 5.0 * Y + 3.0 * Y / vp;
        lin[0] = 3.240479 * X - 1.537150 * Y - 0.498535 * Z;
        lin[1] = -0.969256 * X + 1.875992 * Y + 0.041556 * Z;
        lin[2] = 0.055648 * X - 0.204043 * Y + 1.057311 * Z;
    }
    if (alpha < 0) alpha = 0;
    if (alpha > 1) alpha = 1;
    return cc_rgba8(channel8(srgb_encode(lin[0])), channel8(srgb_encode(lin[1])),
                    channel8(srgb_encode(lin[2])), (int)(255.0 * alpha + 0.5));
}

/* unsigned char, so that gcc knows each %02X below prints exactly 2 digits */
static unsigned char to8(float v)
{
    if (!(v > 0)) return 0;
    if (v >= 1) return 255;
    return (unsigned char)(v * 255.0f + 0.5f);
}

void cc_color_to_hex(cc_rgba c, char buf[10])
{
    unsigned char a = to8(c.a);
    if (a == 255)
        snprintf(buf, 10, "#%02X%02X%02X", to8(c.r), to8(c.g), to8(c.b));
    else
        snprintf(buf, 10, "#%02X%02X%02X%02X", to8(c.r), to8(c.g), to8(c.b), a);
}
