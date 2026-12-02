# Formals (name and default) of ggplot2 functions, one line each:
#   function <TAB> argument <TAB> default (deparsed, "" if none)
# For each name in the file given, if ggplot2 (or scales, for label_*) has it.
suppressPackageStartupMessages(library(ggplot2))
args <- commandArgs(trailingOnly = TRUE)
names <- readLines(args[1])
out <- file(args[2], "w")
for (n in names) {
  f <- NULL
  if (exists(n, envir = asNamespace("ggplot2"), inherits = FALSE)) f <- get(n, envir = asNamespace("ggplot2"))
  else if (exists(n, envir = asNamespace("scales"), inherits = FALSE)) f <- get(n, envir = asNamespace("scales"))
  if (is.null(f) || !is.function(f)) { writeLines(paste(n, "", "<absent>", sep = "\t"), out); next }
  fm <- formals(f)
  if (length(fm) == 0) { writeLines(paste(n, "", "<no args>", sep = "\t"), out); next }
  for (a in names(fm)) {
    ds <- if (identical(fm[[a]], quote(expr = ))) "" else paste(deparse(fm[[a]], width.cutoff = 500L), collapse = " ")
    writeLines(paste(n, a, gsub("\t", " ", ds), sep = "\t"), out)
  }
}
close(out)
# every aesthetic ggplot2 knows, for the shared layer struct
writeLines(sort(unique(c(ggplot2:::.all_aesthetics, names(ggplot2:::ggplot_global$base_to_ggplot)))), args[3])
