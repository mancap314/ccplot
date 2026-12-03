# Draws with R's persp() the surfaces of test_views_3d (tests/unit/test_3d.c),
# to compare by eye with the goldens views3d_*.png: the same function, grid
# and viewing parameters (persp() has no axes walls or theme; the shapes,
# the perspective and the shading are what to compare). Run from the
# repository root; writes the PNGs to the directory given:
#
#   Rscript tools/ref/surface3d.R out/
#
# SPDX-License-Identifier: MIT
args <- commandArgs(trailingOnly = TRUE)
out <- if (length(args)) args[1] else "."
x <- seq(-3, 3, length.out = 25); y <- x
z <- outer(x, y, function(a, b) { r <- sqrt(a^2 + b^2); ifelse(r > 0, sin(2 * r) / r, 2) })
draw <- function(name, ...) {
  png(file.path(out, paste0(name, ".png")), 380, 340)
  par(mar = c(1, 1, 1, 1))
  persp(x, y, z, ticktype = "detailed", ...)
  invisible(dev.off())
}
draw("views3d_weak_d", theta = 30, phi = 30, d = 3, col = "white")
draw("views3d_strong_d", theta = 30, phi = 30, d = 0.5, col = "white")
draw("views3d_far_eye", theta = -45, phi = 35, r = 10, shade = 0.6, col = "grey80", border = NA)
draw("views3d_below", theta = 200, phi = -25, shade = 0.6, lphi = -30, col = "lightgreen", border = NA)
draw("views3d_proportions", theta = 30, phi = 20, scale = FALSE, expand = 0.5, shade = 0.75, col = "wheat",
     border = NA)
