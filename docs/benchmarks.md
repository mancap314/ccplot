# Benchmarks: cyplot and ggplot2

How long it takes to make a plot and save it as a PNG, in cyplot and in
R with ggplot2, for the same plots at the same sizes.

## Results

The times are in milliseconds: the median of 7 runs after one warm-up run.
Each run builds the plot, renders it and writes the PNG file.

| Plot | ggplot2 | cyplot, 1 thread | cyplot, all threads | Faster (1 thread / all) |
|---|---:|---:|---:|---:|
| mpg scatter, coloured by class, 800 x 600 | 170 | 15.4 | 12.1 | 11x / 14x |
| mpg scatter, 2400 x 1800 | 270 | 94.2 | 56.9 | 2.9x / 4.7x |
| economics line, 800 x 600 | 120 | 16.1 | 19.0 | 7x / 6x |
| mpg, `facet_wrap(~class)` + loess smooth, 1200 x 900 | 560 | 34.4 | 26.6 | 16x / 21x |
| 100,000 points, alpha 0.1, 800 x 600 | 1,140 | 105.7 | 102.2 | 11x / 11x |
| 100,000 values, histogram (30 bins) | 150 | 17.1 | 15.9 | 9x / 9x |
| 100,000 values, densities of 4 groups | 210 | 40.4 | 31.1 | 5x / 7x |
| 100,000 points, `bin_2d` (30 bins) | 200 | 22.5 | 19.5 | 9x / 10x |
| 100,000 points, `density_2d` contours | 4,170 | 213.0 | 187.6 | 20x / 22x |
| 10,000 text labels, 800 x 600 | 290 | 104.4 | 87.7 | 2.8x / 3.3x |

cyplot is 3 to 22 times faster. The gap is widest for heavy statistics
(`density_2d`) and for facets with a smoother. It is narrowest for large
images and for text-heavy plots.

- **Large images:** most of the time goes into pixels. cyplot composites in
  floating point and compresses the PNG itself; ragg is a fast anti-aliased
  renderer too.
- **Text-heavy plots:** cyplot draws every glyph as an anti-aliased outline.

"All threads" is cyplot's default, `->threads(0)`: one thread per processor,
here four threads on two cores. ggplot2 runs on one thread. The output of
cyplot is the same for any number of threads. Threads help large images and
heavy statistics most. A small plot such as the economics line gains
nothing: starting threads costs about as much as they save.

## 3D plots

ggplot2 has no 3D, so the 3D cases of `tools/cyplot_bench` are measured
against the 2D plots that draw the same marks (a Release build, 800 x 600,
best of 7 runs, all threads, on the machine below):

| Plot | 2D | 3D (`coord_3d`) | 3D / 2D |
|---|---|---|---|
| 100,000 points | 61 ms (`geom_point`) | 81 ms | 1.3 |
| 200 x 200 grid surface (39,601 cells, filled by z) | 100 ms (`geom_surface` drawn flat) | 130 ms | 1.3 |

The drawing itself is shared: the same raster engine, banded over all
threads. The extra time is the 3D's own work, done once per row before
drawing: projecting each point, emitting it with its depth, and sorting
far to near. The sort is a radix sort, 1 to 4 ms for 100,000 marks.
`geom_raster` draws the same grid in 60 ms, as one image instead of
polygons.

## What was measured

- **Machine:** Windows 11, Intel Core i3-1115G4 (2 cores, 4 threads), 30
  November 2026.
- **ggplot2:** 4.0.4 on R 4.6.2, with ragg 1.5.2. `ggsave()` at 96 dpi
  uses ragg's `agg_png()` when ragg is installed, as here.
  - Without ragg it falls back to `grDevices::png()`, Windows GDI.
  - That run gave about the same times except for 100,000 points: 3,390 ms
    instead of 1,140 ms.
- **cyplot:** 0.2.0, built with MinGW gcc 13 at `-O3` (the `gcc-release`
  preset). `ggsave()` at 96 dpi, so text and line sizes match R's.
- **Data:** ggplot2's `mpg` and `economics` datasets, which cyplot embeds,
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

# cyplot (a Release build): 7 runs, on 1 thread, then on all threads
cmake --preset gcc-release && cmake --build --preset gcc-release
build/gcc-release/tools/cyplot_bench --compare 7 1
build/gcc-release/tools/cyplot_bench --compare 7 0
```

Both print one line per plot with the same names.
[tools/bench_ggplot2.R](../tools/bench_ggplot2.R) holds the R code and
`compare()` in [tools/bench.c](../tools/bench.c) holds the cyplot code. Run
them one after the other, on an otherwise idle machine. Timings on a laptop
vary by 10-20% from run to run.

`cyplot_bench` without `--compare` runs cyplot's own benchmark, which
renders to memory without writing files. Its history is in
[tools/bench_baseline.txt](../tools/bench_baseline.txt).
