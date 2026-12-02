# ggplot2 side of the cyplot / ggplot2 comparison (docs/benchmarks.md).
# Each workload builds a plot and saves it as a PNG with ggsave() (the
# device ggsave picks: ragg when installed, else grDevices::png). The time
# is the median of `reps` runs after one warm-up run.
#   Rscript tools/bench_ggplot2.R [reps]
# Prints one line per workload, in the order and with the names of
# `cyplot_bench --compare`.
suppressPackageStartupMessages(library(ggplot2))

args <- commandArgs(trailingOnly = TRUE)
reps <- if (length(args) > 0) as.integer(args[1]) else 5

set.seed(1)
n <- 100000
x <- runif(n)
big <- data.frame(x = x, y = x + 0.3 * runif(n), g = factor(seq_len(n) %% 4))
labels <- big[1:10000, ]
out <- tempfile(fileext = ".png")

save <- function(p, w, h) ggsave(out, p, width = w / 96, height = h / 96, dpi = 96, units = "in")

workloads <- list(
  list("mpg scatter 800x600", function() save(ggplot(mpg, aes(displ, hwy, colour = class)) + geom_point(), 800, 600)),
  list("mpg scatter 2400x1800", function() save(ggplot(mpg, aes(displ, hwy, colour = class)) + geom_point(), 2400, 1800)),
  list("economics line 800x600", function() save(ggplot(economics, aes(date, unemploy)) + geom_line(), 800, 600)),
  list("mpg facet_wrap(~class) + loess 1200x900", function()
    save(ggplot(mpg, aes(displ, hwy)) + geom_point() + geom_smooth(method = "loess", formula = y ~ x) +
         facet_wrap(~class), 1200, 900)),
  list("100k points scatter 800x600", function() save(ggplot(big, aes(x, y)) + geom_point(alpha = 0.1), 800, 600)),
  list("100k points histogram", function() save(ggplot(big, aes(x)) + geom_histogram(bins = 30), 800, 600)),
  list("100k points density, 4 groups", function() save(ggplot(big, aes(x, colour = g)) + geom_density(), 800, 600)),
  list("100k points bin_2d", function() save(ggplot(big, aes(x, y)) + geom_bin_2d(bins = 30), 800, 600)),
  list("100k points density_2d", function() save(ggplot(big, aes(x, y)) + geom_density_2d(), 800, 600)),
  list("10k text labels 800x600", function()
    save(ggplot(labels, aes(x, y, label = round(x * 1000))) + geom_text(size = 3), 800, 600))
)

cat(sprintf("ggplot2 %s, %s, median of %d runs (ms)\n", packageVersion("ggplot2"), R.version.string, reps))
for (w in workloads) {
  w[[2]]() # warm-up
  t <- numeric(reps)
  for (r in seq_len(reps)) t[r] <- system.time(w[[2]]())[["elapsed"]] * 1000
  cat(sprintf("%-46s %10.1f ms\n", w[[1]], median(t)))
}
unlink(out)
