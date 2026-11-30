# Benchmarks: ccplot and ggplot2

How long it takes to make a plot and save it as a PNG, in ccplot and in
R with ggplot2, for the same plots at the same sizes.

## Results

The times are in milliseconds: the median of 7 runs after one warm-up run.
Each run builds the plot, renders it and writes the PNG file.

| Plot | ggplot2 | ccplot, 1 thread | ccplot, all threads | Faster (1 thread / all) |
|---|---:|---:|---:|---:|
| mpg scatter, coloured by class, 800 x 600 | 170 | 19.7 | 13.9 | 9x / 12x |
| mpg scatter, 2400 x 1800 | 250 | 104.7 | 71.6 | 2.4x / 3.5x |
| economics line, 800 x 600 | 130 | 18.8 | 15.4 | 7x / 8x |
| mpg, `facet_wrap(~class)` + loess smooth, 1200 x 900 | 550 | 42.7 | 28.4 | 13x / 19x |
| 100,000 points, alpha 0.1, 800 x 600 | 3,390 | 120.4 | 107.6 | 28x / 32x |
| 100,000 values, histogram (30 bins) | 140 | 20.3 | 17.7 | 7x / 8x |
| 100,000 values, densities of 4 groups | 210 | 43.8 | 32.5 | 5x / 6x |
| 100,000 points, `bin_2d` (30 bins) | 200 | 24.2 | 20.4 | 8x / 10x |
| 100,000 points, `density_2d` contours | 4,110 | 223.8 | 201.1 | 18x / 20x |
| 10,000 text labels, 800 x 600 | 250 | 110.4 | 96.0 | 2.3x / 2.6x |

ccplot is 2 to 30 times faster. The gap is widest for heavy statistics
(`density_2d`), many points, and facets with a smoother. It is narrowest for
large images and for text-heavy plots.

- **Large images:** most of the time goes into pixels. ccplot composites in
  floating point and compresses the PNG itself, while R's Windows device
  draws with GDI.
- **Text-heavy plots:** ccplot draws every glyph as an anti-aliased outline.

"All threads" is ccplot's default, `->threads(0)`: one thread per processor,
here four threads on two cores. ggplot2 runs on one thread. The output of
ccplot is the same for any number of threads.

## What was measured

- **Machine:** Windows 11, Intel Core i3-1115G4 (2 cores, 4 threads), 30
  November 2026.
- **ggplot2:** 4.0.4 on R 4.6.2. `ggsave()` at 96 dpi used
  `grDevices::png()` with its Windows default `type = "windows"`, because
  ragg is not installed. ragg is usually faster and would narrow the gap.
- **ccplot:** 0.1.0, built with MinGW gcc 13 at `-O3` (the `gcc-release`
  preset). `ggsave()` at 96 dpi, so text and line sizes match R's.
- **Data:** ggplot2's `mpg` and `economics` datasets, which ccplot embeds,
  and 100,000 random points (x uniform on [0, 1], y = x plus uniform noise
  of 0.3, four groups). The two sides draw their random numbers
  differently, but the sizes and distributions are the same.
- **Timing:**
  - R's `system.time()` reads in steps of 10 ms on Windows, so its smallest
    times are rounded.
  - Both sides discard a warm-up run, which excludes package loading, font
    setup and first-use caches.
  - The loess smoother warns about its small facet groups in R (one car
    class has 5 cars); both sides fit the same data.

The two libraries draw the same plots, not the same pixels. Fonts, text
rendering and anti-aliasing differ, and each writes its own PNG.

## Running it

```sh
# ggplot2 (R with ggplot2 installed): 7 runs per plot
Rscript tools/bench_ggplot2.R 7

# ccplot (a Release build): 7 runs, on 1 thread, then on all threads
cmake --preset gcc-release && cmake --build --preset gcc-release
build/gcc-release/tools/ccplot_bench --compare 7 1
build/gcc-release/tools/ccplot_bench --compare 7 0
```

Both print one line per plot with the same names.
[tools/bench_ggplot2.R](../tools/bench_ggplot2.R) holds the R code and
`compare()` in [tools/bench.c](../tools/bench.c) holds the ccplot code. Run
them one after the other, on an otherwise idle machine. Timings on a laptop
vary by 10-20% from run to run.

`ccplot_bench` without `--compare` runs ccplot's own benchmark, which
renders to memory without writing files. Its history is in
[tools/bench_baseline.txt](../tools/bench_baseline.txt).
