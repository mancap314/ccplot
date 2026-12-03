<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/logo/logo-dark.svg">
    <img alt="cyplot" src="docs/logo/logo.svg" width="440">
  </picture>
</p>

<p align="center">
  <a href="https://github.com/mancap314/cyplot/actions/workflows/ci.yml"><img alt="CI" src="https://github.com/mancap314/cyplot/actions/workflows/ci.yml/badge.svg?branch=main"></a>
  <a href="https://github.com/mancap314/cyplot/releases/latest"><img alt="Release" src="https://img.shields.io/github/v/release/mancap314/cyplot"></a>
  <a href="LICENSE"><img alt="License: MIT" src="https://img.shields.io/github/license/mancap314/cyplot"></a>
  <a href="https://en.cppreference.com/w/c/11"><img alt="C11" src="https://img.shields.io/badge/C-C11-blue?logo=c"></a>
  <a href=".github/workflows/ci.yml"><img alt="Platforms" src="https://img.shields.io/badge/platforms-Linux%20%7C%20macOS%20%7C%20Windows-lightgrey"></a>
  <a href="THIRD_PARTY_NOTICES.md"><img alt="Dependencies" src="https://img.shields.io/badge/dependencies-none-brightgreen"></a>
</p>

*cyplot was called ccplot up to version 0.2.0; it was renamed because another
plotting library already uses that name.*

**ggplot2-style plotting in pure C11.** You build a plot with a fluent
grammar-of-graphics interface and get back an RGBA pixel array. Show it with
SDL3 (or any other renderer), or save it as PNG, SVG or PDF.

<!-- example: compile -->
```c
Image *img = cyplot(mpg, aes("displ", "hwy", .colour = "class"))
                 ->geom_point()
                 ->render(640, 440);
```

![scatter plot of the mpg dataset](docs/gallery/scatter.png)

- **The ggplot2 grammar, with ggplot2's names.** Includes aesthetics, geoms,
  stats, positions, scales, legends, facets, coordinates, themes and
  `theme()` elements. Defaults follow ggplot2 4.0: palettes, scale expansion,
  breaks, number formatting, theme sizes and colours, and layout.
- **Self-contained.** Pure C11 with no dependencies. It has its own
  anti-aliased rasterizer and stroker, its own PNG encoder, and Liberation
  Sans is embedded. Font loading uses stb_truetype, which is vendored.
- **A "no `this`" fluent interface.** Methods are function pointers, so you
  chain with `->` and never pass `self`. Optional arguments are designated
  initializers: `geom_point(.size = 3, .alpha = 0.5)`.
- **Portable and reproducible.** It builds with gcc, clang and MSVC on Linux,
  macOS and Windows. CI checks the rendered output against golden images.
- **Fast.** Making and saving a plot takes 3 to 22 times less time than
  with ggplot2 in R (with ragg): 12 ms instead of 170 ms for a coloured
  scatter, 0.2 s instead of 4.2 s for a 2D density of 100,000 points.
  Rendering uses several threads, with the same output for any count. See
  the **[benchmarks](docs/benchmarks.md)**.

See the **[gallery](docs/gallery/README.md)** for 41 examples, each shown next to
its code and the equivalent ggplot2 call.
The **[API reference](docs/reference.md)** lists every function and argument,
and the **[compatibility policy](docs/compatibility.md)** says what stays
stable from one version to the next. Changes are listed in the
**[changelog](CHANGELOG.md)**.

## Quick start

Requirements: a C11 compiler (gcc, clang or MSVC 2019 16.8+) and CMake 3.21+.

```sh
git clone https://github.com/mancap314/cyplot.git
cd cyplot
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build          # optional: run the test suite
./build/examples/basic out/     # writes a few example PNGs into out/
```

To use cyplot from your own CMake project, add it as a subdirectory or fetch
it with FetchContent, then link `cyplot::cyplot`:

```cmake
include(FetchContent)
FetchContent_Declare(cyplot GIT_REPOSITORY https://github.com/mancap314/cyplot.git GIT_TAG v1.1.0)
FetchContent_MakeAvailable(cyplot)
target_link_libraries(myapp PRIVATE cyplot::cyplot)
```

Or install it, then use it from CMake or any build system with pkg-config:

```sh
cmake --install build --prefix /opt/cyplot    # header, library, CMake package, cyplot.pc
```

```cmake
find_package(cyplot 1.1 REQUIRED)              # with -DCMAKE_PREFIX_PATH=/opt/cyplot
target_link_libraries(myapp PRIVATE cyplot::cyplot)
```

```sh
export PKG_CONFIG_PATH=/opt/cyplot/lib/pkgconfig
cc myapp.c $(pkg-config --cflags --libs cyplot) -o myapp
```

The library is static by default; the package brings its dependencies
(libm and threads). Configure with `-DBUILD_SHARED_LIBS=ON` for a shared
library (`libcyplot.so`, `.dylib` or `cyplot.dll`). It exports only the
functions of `cyplot.h`, and its soname carries MAJOR.MINOR (see the
[compatibility policy](docs/compatibility.md)). [tests/install](tests/install)
is a complete example, which CI builds against installed copies, static and
shared, on Linux, macOS and Windows.

A first program:

```c
#include "cyplot.h"

int main(void)
{
    /* build, render and save in one chain; the plot is freed afterwards */
    cyplot(mpg, aes("class", .fill = "drv"))
        ->geom_bar()
        ->labs(.title = "Cars per class", .fill = "drive")
        ->theme_minimal()
        ->save_png("bars.png", 800, 600);

    /* keep a plot with ->$$ to render it several times */
    Plot *p = cyplot(mtcars, aes("wt", "mpg", .colour = "factor(cyl)"))
                  ->geom_point(.size = 3)
                  ->facet_wrap("~ am")
                  ->$$;
    Image *img = $(p)->render_dpi(1600, 1200, 192);   /* 2x for high-DPI */
    image_save_png(img, "cars@2x.png");
    image_free(img);
    cyplot_free(p);

    if (cyplot_last_error()[0]) return 1;   /* errors are sticky; see below */
    return 0;
}
```

### Showing a plot with SDL3

`Image` holds tightly packed RGBA bytes (`width`, `height`, `stride`,
`pixels`). This is `SDL_PIXELFORMAT_RGBA32`:

<!-- example: skip -->
```c
Image *img = $(p)->render_dpi(w, h, 96.0 * SDL_GetWindowPixelDensity(win));
SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32,
                                     SDL_TEXTUREACCESS_STATIC, img->width, img->height);
SDL_UpdateTexture(tex, NULL, img->pixels, img->stride);
image_free(img);
```

[examples/sdl3_viewer.c](examples/sdl3_viewer.c) is a complete resizable
viewer that re-renders the plot whenever the window size or pixel density
changes. CMake builds it when it finds SDL3 (`-DSDL3_DIR=<SDL3>/cmake`). For
other toolkits, `image_convert(img, CY_FMT_BGRA | CY_PREMULTIPLIED)` produces
the layout of Cairo `ARGB32` and Windows DIBs. The formats `CY_FMT_ARGB` and
`CY_FMT_ABGR` are also available.

## How the interface works

| ggplot2 (R) | cyplot (C) |
|---|---|
| `ggplot(df, aes(x, y, colour = g))` | `cyplot(df, aes("x", "y", .colour = "g"))` |
| `+ geom_point(size = 3)` | `->geom_point(.size = 3)` |
| `+ facet_wrap(~ class, nrow = 2)` | `->facet_wrap("~ class", .nrow = 2)` |
| `+ theme(legend.position = "bottom")` | `->theme(.legend_position = "bottom")` |
| `element_text(face = "bold", size = rel(1.2))` | `element_text(.face = "bold", .size = rel(1.2))` |
| `ggsave("p.png", width = 6, height = 4)` | `->ggsave("p.png", 6, 4)` (PNG, SVG or PDF from the extension) |
| `print(p)` | `->render(w, h)` (pixels in memory), `->save_png("p.png", w, h)` |

- **Arguments.** Aesthetics are column names given as strings. The first
  arguments of a call can be positional, as in `aes("x", "y")`. All other
  arguments are named with a leading dot, `.name = value`. Dots in ggplot2
  argument names become underscores: `legend.position` is `.legend_position`.
- **Lifetime.**
  - A chain owns the objects it creates. `->render()` and `->save_png()` end
    the chain and free a plot that was not kept.
  - `->$$` (or `->keep()`) keeps the object; free it later with
    `cyplot_free()` or `df_free()`.
  - To continue a chain on a stored object, re-bind it with `$(p)` (or
    `cy_bind(p)`).
  - Without `$`: define `CYPLOT_NO_DOLLAR` and use `keep()` and `cy_bind()`.
- **Errors never crash a chain.** A bad argument, an unknown column or an
  unbound object marks the chain as failed, and the rest of the chain does
  nothing. Then `render()` returns `NULL` and `save_png()` returns -1.
  `cyplot_last_error()` returns the first message, `cyplot_clear_error()`
  resets it, and `cyplot_failed(obj)` tells whether an object has failed.
- **Data.**
  - The built-in datasets `mtcars`, `iris`, `mpg` and `economics` match R's.
  - `read_csv("file.csv")` loads a CSV file.
  - You can also build a data frame in code:
    `df_new()->col_d("x", xs, n)->col_s("g", names, n)->$$`.
- **Expressions.** Aesthetics can be R expressions over the columns:
  `aes(.y = "hwy / cty")`, `aes(.colour = "factor(cyl)")`,
  `aes(.y = "after_stat(density)")`. A subset of R is supported; see the
  [reference](docs/reference.md).
- **Threads.** A render uses one thread per processor by default, and
  `->threads(n)` sets the count. The output is identical for every count.
  Separate plots can be built and rendered on separate threads, and plots on
  several threads can share a kept data frame.
- **Names.** The short ggplot2 names are macros over `cy_`-prefixed
  functions and types, such as `cy_cyplot`, `cy_read_csv`, `CyPlot` and
  `cy_dataset("mtcars")`. If the short names clash with your code, define
  `CYPLOT_NO_SHORT_NAMES` (or `CYPLOT_NO_DATASET_NAMES` for the datasets
  only).

## What is supported

| | |
|---|---|
| Geoms | `geom_point`, `geom_line`, `geom_path`, `geom_step`, `geom_col`, `geom_bar`, `geom_histogram`, `geom_freqpoly`, `geom_area`, `geom_ribbon`, `geom_density`, `geom_violin`, `geom_boxplot`, `geom_smooth`, `geom_text`, `geom_label`, `geom_hline`, `geom_vline`, `geom_abline`, `geom_segment`, `geom_rect`, `geom_tile`, `geom_raster`, `geom_errorbar`, `geom_linerange`, `geom_pointrange`, `geom_crossbar`, `geom_jitter`, `geom_rug`, `geom_contour`, `geom_density_2d`, `geom_bin_2d`, `geom_hex`, `geom_polygon`; `annotate()`; arrows (`arrow()`) on segments, paths, lines and steps |
| Stats | identity, count, bin, align, density, ydensity (violins), boxplot, smooth (`lm`, `loess`, polynomial formulas, confidence bands), contour, density_2d, bin_2d, binhex; `after_stat()` |
| Positions | `position_identity`, `position_stack`, `position_fill`, `position_dodge`, `position_jitter`, `position_nudge` |
| Scales | continuous, discrete, log10, sqrt, reverse, date and date-time positions; secondary axes (`sec_axis`, `dup_axis`); hue, gradient, gradient2, gradientn, viridis (discrete, continuous, binned), brewer, distiller, fermenter, manual and identity scales for colour, fill, size, shape, linetype, alpha and linewidth; limits, breaks, labels, expansion |
| Guides | legends (merged when possible), colour bars and colour steps, legend positions including inside the panel; `guide_axis(.angle, .n_dodge, .check_overlap)`, `guide_none()` |
| Facets | `facet_wrap`, `facet_grid`, with `scales = "free" / "free_x" / "free_y"`; labellers (`label_value`, `label_both`, `label_context`, `label_wrap_gen`, `as_labeller`, `labeller`) |
| Coordinates | `coord_cartesian`, `coord_flip`, `coord_fixed`, `coord_trans`, `coord_polar`, `coord_radial` |
| Themes | `theme_grey`, `theme_bw`, `theme_minimal`, `theme_classic`, `theme_light`, `theme_dark`, `theme_void`, with ggplot2 4.0's `ink`, `paper` and `accent`; `theme()` with ggplot2's element tree; `element_text/line/rect/blank`, `rel()` |
| Labels | `labs`, `xlab`, `ylab`, `ggtitle` (title, subtitle, caption, tag, axis and legend titles) |
| 3D (beyond ggplot2) | `coord_3d()` with `persp()`'s view, `aes(.z)`, `geom_surface()` (filled, shaded, wireframe), 3D scatter and lines, facets and legends |
| Output | `render(w, h)` and `render_dpi(w, h, dpi)` to pixels; PNG (`save_png`, `ggsave` with units, dpi and compression level); SVG (`render_svg`, `save_svg`, text as text or as outlines); PDF (`save_pdf`, fonts embedded as subsets); `image_convert` for other pixel layouts |

Statistics are checked against R: smooths, densities, bins, contours, breaks
and labels match R's numbers within tight tolerances.

Not implemented yet (see the [reference](docs/reference.md#16-differences-from-ggplot2)):
`stage()`, and secondary axes on discrete and date scales. Fonts are
Liberation Sans only, and date-times are UTC.

The design is described in [PLAN.md](PLAN.md).

## Contributing

Bug reports, plots that differ from ggplot2, and feature requests are
welcome as [issues](https://github.com/mancap314/cyplot/issues/new/choose).
[CONTRIBUTING.md](CONTRIBUTING.md) explains how to build, test and send a
change; [SECURITY.md](SECURITY.md) how to report a vulnerability.

## License

MIT. See [LICENSE](LICENSE). Third-party components are listed in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md): stb (public domain / MIT),
Liberation Sans (SIL OFL 1.1), and the R colour names and datasets.
