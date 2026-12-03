# Draws with ggplot2 the plots of test_facet_labellers (tests/unit/test_geoms.c),
# to compare with the goldens facet_label_*.png. Run from the repository
# root; writes the PNGs to the directory given (default: the current one):
#
#   Rscript tools/ref/labeller.R out/
#
# Needs ggplot2 and ragg.
# SPDX-License-Identifier: MIT
suppressPackageStartupMessages(library(ggplot2))
args <- commandArgs(trailingOnly = TRUE)
out <- if (length(args)) args[1] else "."
save <- function(p, name, w, h) {
  ragg::agg_png(file.path(out, paste0(name, ".png")), w, h, res = 96)
  print(p)
  invisible(dev.off())
}

b <- ggplot(mpg, aes(displ, hwy)) + geom_point()
save(b + facet_wrap(~ year + drv, labeller = label_both), "facet_label_both", 600, 420)
save(b + facet_wrap(~ year + drv,
                    labeller = labeller(drv = as_labeller(c(`4` = "4wd", f = "front", r = "rear")),
                                        .multi_line = FALSE)),
     "facet_label_one_line", 600, 420)
save(b + facet_grid(drv ~ cyl, labeller = labeller(.rows = label_both,
                                                   cyl = as_labeller(c(`4` = "four", `8` = "eight")))),
     "facet_label_grid", 600, 420)

d <- data.frame(x = 1:3, y = 1:3,
                g = c("a fairly long facet label text", "short", "supercalifragilistic word here"))
p <- ggplot(d, aes(x, y)) + geom_point()
save(p + facet_wrap(~ g, labeller = label_wrap_gen(10)), "facet_label_wrap", 480, 300)
save(p + facet_grid(g ~ ., labeller = label_wrap_gen(12)), "facet_label_wrap_grid", 400, 400)
