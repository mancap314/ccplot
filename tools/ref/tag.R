# Draws with ggplot2 the plots of test_plot_tags (tests/unit/test_geoms.c), to
# compare with the goldens tag_*.png. Run from the repository root; writes the
# PNGs to the directory given (default: the current one):
#
#   Rscript tools/ref/tag.R out/
#
# Needs ggplot2 and ragg.
# SPDX-License-Identifier: MIT
suppressPackageStartupMessages(library(ggplot2))
args <- commandArgs(trailingOnly = TRUE)
out <- if (length(args)) args[1] else "."
save <- function(p, name, w = 400, h = 300) {
  ragg::agg_png(file.path(out, paste0(name, ".png")), w, h, res = 96)
  print(p)
  invisible(dev.off())
}

b <- ggplot(mtcars, aes(wt, mpg)) + geom_point()
save(b + labs(tag = "A", title = "Fuel economy"), "tag_default")
save(b + labs(tag = "Fig. 1", caption = "mtcars") + theme(plot.tag.position = "bottomright"),
     "tag_bottomright")
save(ggplot(mtcars, aes(wt, mpg, colour = factor(cyl))) + geom_point() + labs(tag = "b)") +
       theme(plot.tag.position = "top",
             plot.tag = element_text(face = "bold", size = rel(2), colour = "firebrick")),
     "tag_top_styled")
save(b + labs(tag = "C") + theme(plot.tag.position = "left"), "tag_left")
save(b + labs(tag = "D", title = "Title") +
       theme(plot.tag.position = "topright", plot.tag.location = "plot"),
     "tag_plot_location")
save(b + labs(tag = "E") + facet_wrap(~ am) +
       theme(plot.tag.position = "bottomleft", plot.tag.location = "panel"),
     "tag_panel_location")
save(b + labs(tag = "F") + theme(plot.tag.position = c(0.9, 0.9)), "tag_xy")
