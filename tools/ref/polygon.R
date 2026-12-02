# Draws with ggplot2 the plots of test_geom_polygon (tests/unit/test_geoms.c),
# to compare with the goldens geom_polygon_*.png. Run from the repository
# root; writes the PNGs to the directory given (default: the current one):
#
#   Rscript tools/ref/polygon.R out/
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

# the example of ?geom_polygon
ids <- c("1.1", "2.1", "1.2", "2.2", "1.3", "2.3")
values <- data.frame(id = ids, value = c(3, 3.1, 3.1, 3.2, 3.15, 3.5))
positions <- data.frame(
  id = rep(ids, each = 4),
  x = c(2, 1, 1.1, 2.2, 1, 0, 0.3, 1.1, 2.2, 1.1, 1.2, 2.5, 1.1, 0.3,
        0.5, 1.2, 2.5, 1.2, 1.3, 2.7, 1.2, 0.5, 0.6, 1.3),
  y = c(-0.5, 0, 1, 0.5, 0, 0.5, 1.5, 1, 0.5, 1, 2.1, 1.7, 1, 1.5,
        2.2, 2.1, 1.7, 2.1, 3.2, 2.8, 2.1, 2.2, 3.3, 3.2)
)
poly <- merge(values, positions, by = "id", sort = FALSE)
poly <- poly[order(match(poly$id, ids)), ]
holes <- do.call(rbind, lapply(split(poly, factor(poly$id, ids)), function(df) {
  df$x <- df$x + 0.5 * (mean(df$x) - df$x)
  df$y <- df$y + 0.5 * (mean(df$y) - df$y)
  df
}))
poly$subid <- 1
holes$subid <- 2
both <- rbind(poly, holes)

save(ggplot(poly, aes(x, y)) + geom_polygon(aes(fill = value, group = id)),
     "geom_polygon_ids", 480, 360)
save(ggplot(both, aes(x, y)) +
       geom_polygon(aes(fill = value, group = id, subgroup = subid),
                    colour = "black", linewidth = 0.4),
     "geom_polygon_holes", 480, 360)
save(ggplot(both, aes(x, y, fill = id, group = id, subgroup = subid)) +
       geom_polygon(colour = "grey20", alpha = 0.6) + coord_polar(),
     "geom_polygon_polar", 480, 360)

a <- pi * (0.5 + 0.8 * 0:4)
star <- function(s) data.frame(x = 2.5 * s + cos(a), y = sin(a), s = 1)
save(ggplot(rbind(star(0), star(1), star(2)), aes(x, y)) +
       geom_polygon(data = star(0), colour = "black") +
       geom_polygon(data = star(1), aes(subgroup = s), colour = "black") +
       geom_polygon(data = star(2), aes(subgroup = s), rule = "winding", colour = "black") +
       annotate("polygon", x = c(-1, 6, 6, NA, 2, 3, 2.5), y = c(-1.4, -1.4, -1.2, NA, 1.2, 1.2, 1.5),
                fill = "red", alpha = 0.4) +
       coord_fixed(),
     "geom_polygon_rules", 480, 240)
