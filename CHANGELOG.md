# Changelog

All notable changes to cyplot. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versions follow
semantic versioning, as the [compatibility policy](docs/compatibility.md)
describes. Releases are made with the [release checklist](docs/releasing.md).

## [Unreleased]

## [1.1.0] - 2026-12-03

3D plots, beyond ggplot2. Nothing changes for 2D plots: their output is
the same as 1.0.0's. As every minor release, it needs a rebuild against the
new header (the shared library's soname is now 1.1).

### Added

- **3D plots**, beyond ggplot2 (see the reference's "3D plots"):
  - `coord_3d()` with `persp()`'s viewing parameters; its projection
    matches R's `persp()` and `trans3d()`;
  - `z` as a position aesthetic: `scale_z_continuous()`, `zlim()`,
    `labs(.z)`;
  - the box with its walls, grid and axes;
  - depth-sorted points, lines and surfaces;
  - `geom_surface()`: gridded x, y and z, filled (e.g. by z), shaded as
    `persp()` shades (checked against R's colours), or as a wireframe;
  - facets, legends and themes; four gallery examples.

## [1.0.0] - 2026-12-03

The first stable release: from now on the
[compatibility policy](docs/compatibility.md) applies. Code written for 1.0
compiles and runs, and does the same, with every 1.x release.

### Changed (breaking)

- **The project is renamed from ccplot to cyplot**, because another
  plotting library is already called ccplot. Every name changed with it:
  - the header `cyplot.h`;
  - the entry point `cyplot()`, and `cyplot_free()`, `cyplot_last_error()`
    and so on;
  - the prefixes `cy_`, `Cy` and `CY_` (were `cc_`, `Cc`, `CC_`);
  - the `CYPLOT_*` macros and CMake options;
  - the CMake target `cyplot::cyplot`;
  - the repository, now `mancap314/cyplot` (GitHub redirects the old
    URLs).
- `ggtitle()` takes `.label`, as ggplot2's `ggtitle(label, subtitle)`
  does, instead of `.title`. Positional use is unchanged.
- `guide_legend(.byrow)` moves to `theme(.legend_byrow)`, where ggplot2 3.5
  put it.
- Error messages name the call and the argument:
  `coord_polar(.theta): theta must be "x" or "y"`. Code that compared
  messages must be updated.

### Added

- **`geom_polygon()`**, with the `subgroup` aesthetic for holes and
  `.rule` (`"evenodd"` or `"winding"`); also `annotate("polygon")`.
- **Facet labellers:** `facet_wrap()` and `facet_grid()` take
  `.labeller`: `label_value()`, `label_both()`, `label_context()`,
  `label_wrap_gen()`, `as_labeller()` lookups and `labeller()` per
  variable or margin, with `.multi_line`. Strips grow to fit labels of
  several lines.
- **Plot tags:** `labs(.tag)`, styled by the `plot_tag` theme element and
  placed with `theme(.plot_tag_position, .plot_tag_location,
  .plot_tag_position_xy)`, as ggplot2's `table_add_tag()` does.
- **Arrows:** `arrow(.angle, .length, .ends, .type, .units)` and
  `.arrow_fill` for `geom_segment()`, `geom_path()`, `geom_line()`,
  `geom_step()` and `annotate("segment")`, in the legend keys too.
- **Secondary axes:** `.sec_axis = sec_axis("~ . * 1.8 + 32")` and
  `dup_axis()` on continuous position scales, with ggplot2's breaks (checked
  against R), titles, and facet placement.
- **Tested documentation:** the code examples of the README and the
  reference are compiled and run by a test (`test_doc_examples`).
- **For contributors:** [CONTRIBUTING.md](CONTRIBUTING.md), issue forms
  (bug, difference from ggplot2, feature request), a pull request template
  and [SECURITY.md](SECURITY.md).
- **Installing:**
  - `cmake --install` installs the header, the library and the licences;
  - a CMake package: `find_package(cyplot)` gives `cyplot::cyplot`;
  - a relocatable pkg-config file, `cyplot.pc`.
- **A shared library** with `-DBUILD_SHARED_LIBS=ON`:
  - it exports only the public functions, which are marked `CYPLOT_API`;
  - its soname carries MAJOR.MINOR;
  - CI checks its exports on Linux, macOS and Windows.
- **The compatibility policy** ([docs/compatibility.md](docs/compatibility.md)):
  what the API is, and what minor and major releases may change.
- **Deprecation warnings:** deprecated functions now warn at compile time
  on gcc, clang and MSVC. `CYPLOT_NO_DEPRECATION_WARNINGS` silences them.
- **`coord_transform()`**, ggplot2 4.0's name for `coord_trans()`.
- **`geom_label(.linewidth)`** sets the border width, as in ggplot2 4.0.
- **[docs/api_review.md](docs/api_review.md)** compares the API with
  ggplot2 4.0.4, using `tools/api_check.py` and `tools/api_formals.R`.
- **[docs/benchmarks.md](docs/benchmarks.md)** compares cyplot with
  ggplot2 (with ragg) on ten plots. cyplot is 3 to 22 times faster.

### Deprecated

These names still work, and draw exactly what their replacements draw. They
will be removed in the next major version.

| Deprecated | Use instead |
|---|---|
| `coord_trans()` | `coord_transform()` |
| `.trans` in position scales | `.transform` |
| `.label_size` in `geom_label` and `annotate()` | `.linewidth` |
| `geom_violin(.draw_quantiles)` | `.quantiles` with `.quantile_linetype = "solid"` |
| `coord_radial(.direction = -1)` | `.reverse = "theta"` |

### Fixed

- Text of several lines had its lines too close: R puts them lineheight
  x 1.2 x the font size apart, not lineheight x the size. Titles, strips,
  `geom_text()` and `geom_label()` with `"\n"` now match ggplot2.
- `coord_radial()` ignored `.direction`. It now reverses the angle, as
  ggplot2 still does with a deprecation warning.

## [0.2.0] - 2026-11-30

Released as **ccplot** 0.2.0.

### Added

- **The grammar:**
  - geoms: 33 in all, including boxplot, violin, density, smooth, ribbon,
    error bars and ranges, segment, rect, tile, raster, step, freqpoly,
    jitter, rug, contour, `density_2d`, `bin_2d` and hex; `annotate()`;
  - stats: smooth (`lm`, `loess`, polynomial formulas, confidence bands),
    density, violins, boxplot, contour, 2D density, `bin_2d`, hexagonal
    bins;
  - positions: dodge, fill, jitter and nudge;
  - scales: brewer, distiller, fermenter, viridis, gradient2, gradientn,
    manual and identity scales, log10, sqrt, reverse, date and date-time,
    colour steps;
  - coordinates: `coord_flip`, `coord_fixed`, `coord_trans`, `coord_polar`,
    `coord_radial`;
  - aesthetics as R expressions, and `after_stat()`;
  - ggplot2 4.0's defaults, including the `ink`, `paper` and `accent` theme
    colours.
- **Output:**
  - SVG, with text as text or as glyph outlines;
  - PDF, with the embedded font as a subset;
  - `ggsave()`, with units, dpi and a PNG compression level.
- **Performance:**
  - point sprites, a dedicated PNG encoder, SIMD pixel loops (SSE2, AVX2,
    NEON), and a fast 2D kernel density;
  - a thread pool for banded rendering and per-group and per-panel
    statistics: `->threads(n)`, with identical output for any count;
  - a per-render scratch arena.
- **Threads:** plots on several threads can share a data frame. The test
  suite runs under ThreadSanitizer.
- **Docs:** an API reference and a gallery of 41 plots.

## [0.1.0] - 2026-11-28

Released as **ccplot** 0.1.0, the first milestone.

### Added

- **A raster engine:**
  - anti-aliased fills, and strokes with caps, joins and dashes;
  - R's colour names, HCL colours, and the point shapes `pch` 0–25;
  - text in the embedded Liberation Sans.
- **The fluent runtime:**
  - `->` chains, `$()` and `->$$`;
  - sticky errors and `ccplot_last_error()`;
  - data frames with NA, built in code or read from CSV;
  - the datasets `mtcars`, `iris` and `mpg`.
- **The grammar pipeline:**
  - point, line, path, col, bar, histogram, area and text geoms, and
    reference lines;
  - identity, count and bin stats; stack positions;
  - continuous and discrete position scales with ggplot2's expansion and
    breaks; default colour, fill, size, shape and alpha scales; labels;
  - `coord_cartesian`.
- **Layout:** titles, axes, legends and colour bars; legend positions; the
  seven themes and `theme()` with ggplot2's element tree.
- **Facets:** `facet_wrap` and `facet_grid`, with free scales.
- **Output:** `->render(w, h)` to pixels, `->save_png()`, and
  `image_convert()` for other pixel layouts; examples, including an SDL3
  viewer.

[Unreleased]: https://github.com/mancap314/cyplot/compare/v1.1.0...HEAD
[1.1.0]: https://github.com/mancap314/cyplot/compare/v1.0.0...v1.1.0
[1.0.0]: https://github.com/mancap314/cyplot/compare/v0.2.0...v1.0.0
[0.2.0]: https://github.com/mancap314/cyplot/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/mancap314/cyplot/releases/tag/v0.1.0
