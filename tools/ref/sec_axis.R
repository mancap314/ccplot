# Draws with ggplot2 the plots of test_sec_axis (tests/unit/test_geoms.c), to
# compare with the goldens sec_axis_*.png, and prints the secondary breaks
# the test checks. Run from the repository root; writes the PNGs to the
# directory given (default: the current one):
#
#   Rscript tools/ref/sec_axis.R out/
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
sec <- function(p, axis) {
  v <- ggplot_build(p)$layout$panel_params[[1]][[paste0(axis, ".sec")]]
  cat(axis, ".sec: ", paste(v$get_labels(), collapse = " "), " at ",
      paste(format(v$break_positions(), nsmall = 3), collapse = " "), "\n", sep = "")
}
b <- ggplot(mtcars, aes(wt, mpg)) + geom_point()
sec(b + scale_y_continuous(sec.axis = sec_axis(~ . * 1.8 + 32)), "y")
sec(b + scale_y_continuous(sec.axis = sec_axis(~ 235.21 / ., name = "L/100km")), "y")
sec(b + scale_x_continuous(sec.axis = sec_axis(~ . * 453.6, name = "grams", breaks = c(1000, 2000))), "x")
sec(b + scale_y_log10(sec.axis = sec_axis(~ . * 2)), "y")
sec(b + scale_y_continuous(sec.axis = dup_axis()), "y")

save(b + scale_y_continuous(sec.axis = sec_axis(~ . * 1.8 + 32, name = "F")), "sec_axis_temperature")
save(b + labs(y = "Miles per gallon") + scale_x_continuous(sec.axis = dup_axis(name = "weight again")) +
       scale_y_continuous(sec.axis = dup_axis()), "sec_axis_dup")
save(b + scale_x_continuous(sec.axis = sec_axis(~ . * 453.6, name = "grams", breaks = c(1000, 2000))) +
       scale_y_continuous(sec.axis = sec_axis(~ 235.21 / ., name = "L/100km")), "sec_axis_inverse")
save(b + facet_wrap(~ cyl) + scale_y_continuous(sec.axis = dup_axis()), "sec_axis_facet_wrap", 480, 300)
save(b + facet_grid(am ~ cyl) + scale_x_continuous(sec.axis = sec_axis(~ . * 453.6, name = "grams")) +
       scale_y_continuous(sec.axis = dup_axis()), "sec_axis_facet_grid", 480, 360)
