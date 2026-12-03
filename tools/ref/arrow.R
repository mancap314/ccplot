# Draws with ggplot2 the plots of test_arrows (tests/unit/test_geoms.c), to
# compare with the goldens arrow_*.png. Run from the repository root; writes
# the PNGs to the directory given (default: the current one):
#
#   Rscript tools/ref/arrow.R out/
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
one <- function(i) data.frame(x = 1, y = i, xend = 3, yend = i + 0.5)
seg <- do.call(rbind, lapply(1:5, one))
save(ggplot(seg, aes(x, y, xend = xend, yend = yend)) +
       geom_segment(data = one(1), arrow = arrow()) +
       geom_segment(data = one(2), arrow = arrow(type = "closed"), arrow.fill = "orange", linewidth = 1) +
       geom_segment(data = one(3), arrow = arrow(ends = "both", angle = 15, length = unit(0.5, "cm")),
                    colour = "steelblue") +
       geom_segment(data = one(4), arrow = arrow(ends = "first", type = "closed"), colour = "firebrick",
                    alpha = 0.5) +
       geom_segment(data = one(5), arrow = arrow(), linetype = "dashed", linewidth = 1.5),
     "arrow_segment")
t <- (0:39) / 39
spiral <- data.frame(x = t * cos(6 * t), y = t * sin(6 * t), t = t, g = ifelse(seq_along(t) <= 20, "a", "b"))
save(ggplot(spiral, aes(x, y, colour = g)) +
       geom_path(arrow = arrow(length = unit(0.15, "inches"), type = "closed")),
     "arrow_path_legend")
save(ggplot(spiral, aes(x, y, colour = t)) + geom_path(arrow = arrow(ends = "both"), linewidth = 1),
     "arrow_path_varying")
save(ggplot(seg, aes(x, y, xend = xend, yend = yend)) +
       geom_segment(arrow = arrow(length = unit(0.1, "inches"))) + coord_polar(),
     "arrow_polar", 300, 300)
save(ggplot(mtcars, aes(wt, mpg)) + geom_point() +
       geom_step(data = data.frame(wt = 2:5, mpg = c(30, 25, 20, 15)),
                 arrow = arrow(ends = "both", type = "closed"), colour = "grey40") +
       annotate("segment", x = 4, y = 30, xend = 3.5, yend = 22, colour = "red",
                arrow = arrow(length = unit(0.2, "inches"))),
     "arrow_annotate_step")
