#!/usr/bin/env python3
"""Rasterises the PDFs written by test_pdf and compares them with the PNGs
of the same plots (ccplot's own rasteriser).

    python tools/pdf_compare.py build/<preset>/tests/output

Needs PyMuPDF and Pillow. The images are compared after a 4x box
reduction, which absorbs anti-aliasing and font hinting differences between
the two rasterisers but not misplaced or missing drawing: the mean absolute
difference must stay under MEAN and the largest reduced pixel difference
under PEAK (0-255 scale). Exits 1 on any failure.
SPDX-License-Identifier: MIT
"""
import glob
import os
import sys

import pymupdf
from PIL import Image, ImageChops, ImageStat

MEAN = 1.5
PEAK = 80


def compare(pdf_path, png_path):
    want = Image.open(png_path).convert("RGB")
    page = pymupdf.open(pdf_path)[0]
    pix = page.get_pixmap(dpi=96, alpha=False)
    got = Image.frombytes("RGB", (pix.width, pix.height), pix.samples)
    if got.size != want.size:
        return False, "size %s, PNG %s" % (got.size, want.size)
    small = (max(1, want.width // 4), max(1, want.height // 4))
    a = got.resize(small, Image.BOX)
    b = want.resize(small, Image.BOX)
    diff = ImageChops.difference(a, b)
    mean = sum(ImageStat.Stat(diff).mean) / 3
    peak = max(hi for lo, hi in diff.getextrema())
    ok = mean <= MEAN and peak <= PEAK
    return ok, "mean %.2f, peak %d" % (mean, peak)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    pdfs = sorted(glob.glob(os.path.join(out, "pdf_*.pdf")))
    if not pdfs:
        print("no pdf_*.pdf in", out)
        return 1
    failed = 0
    for pdf in pdfs:
        png = pdf[:-4] + ".png"
        ok, msg = compare(pdf, png)
        print("%-4s %s: %s" % ("ok" if ok else "FAIL", os.path.basename(pdf), msg))
        failed += not ok
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
