# cyplot — Task List

Progress tracker for [PLAN.md](PLAN.md). Each box is ticked when its task is
finished, meaning it builds on gcc and MSVC and its tests pass.

**Status:** 183 / 183 tasks done. Current phase: none; Phases 0–13 complete (3D plots unreleased; v0.1.0 tagged after Phase 5, v0.2.0 after Phase 11, v1.0.0 after Phase 12).

---

## Phase 0 — Scaffolding
- [x] Create directory layout (`include/`, `src/`, `third_party/`, `assets/`, `examples/`, `tests/`, `tools/`)
- [x] `LICENSE` (MIT)
- [x] Private GitHub repo `mancap314/cyplot`, push to `main`
- [x] CI workflow: Linux gcc/clang, macOS clang, Windows MSVC/MinGW, ASan
- [x] Release builds warning-free with -Werror (gcc -O3, MSVC /O2) and tested in CI
- [x] Dev scripts in the repo: `tools/check.sh` (gcc + MSVC build and test) and `tools/commit.sh` (tick task, commit, push)
- [x] `CMakeLists.txt`: C11, static library target, strict warnings (gcc and MSVC)
- [x] Ninja builds verified with MinGW gcc 13 and MSVC 19.44
- [x] gcc build option for ASan and UBSan
- [x] Vendor `stb_truetype.h` and `stb_image_write.h`, with third-party notices
- [x] Minimal test runner, wired into `ctest`
- [x] `tools/imgdiff`: per-pixel tolerance compare that writes a diff PNG
- [x] Golden-image test helper (render, compare, report)
- [x] `.gitignore`, `git init`, initial commit

## Phase 1 — Raster core
- [x] `Image` type (RGBA8), `image_new`, `image_free`, `image_save_png`
- [x] `Canvas` with premultiplied internal buffer, clip-rect stack and affine transform
- [x] Path builder: move, line, cubic, arc, close
- [x] Curve flattening with a tolerance
- [x] Coverage-accumulation scanline rasterizer (non-zero and even-odd)
- [x] Polygon fill with alpha compositing
- [x] Stroker: butt, round and square caps
- [x] Stroker: miter (with limit), round and bevel joins
- [x] Dash patterns, matching R `linetype` 0–6
- [x] Colour parsing: `#RRGGBB[AA]` and all R `colors()` names
- [x] HCL → sRGB conversion
- [x] Embed Liberation Sans as a C array
- [x] Text: glyph rasterization and cache via `stb_truetype`
- [x] Text: measurement (width, ascent, descent, line height)
- [x] Text: hjust and vjust alignment, plus rotation
- [x] Point shapes: R `pch` 0–25 (stroke, fill and stroke+fill variants)
- [x] Golden tests: lines, joins, dashes, polygons, shapes, rotated text

## Phase 2 — Fluent runtime and data frame
- [x] `chain.c`: generic header struct, `self()` stack (`_Thread_local`)
- [x] Reference counting and freeing of ephemeral objects (`refs == 0`)
- [x] `$()` bind and `$$` save macros
- [x] Sticky-error mechanism and `cyplot_last_error()`
- [x] Debug assertion for a wrong current self
- [x] Designated-initializer argument macro pattern (`geom_x(...)` → `geom_x_((Args){...})`)
- [x] `DataFrame`: double, string and factor columns, with NA
- [x] Data frame builder API (`df_new()->col_d()->col_s()`)
- [x] `df_from_csv()` with type inference
- [x] Group-by on discrete columns
- [x] Built-in datasets: `mtcars`, `iris`, `mpg`
- [x] Unit tests: CSV, factors, grouping, refcount lifetime (clean under ASan)

## Phase 3 — Grammar pipeline MVP
- [x] `Plot` and `Layer` structs, `cyplot(df, aes)` entry point
- [x] `aes()`: x, y, colour, fill, size, shape, alpha, linetype, group, label
- [x] Aesthetic evaluation: column lookup plus the `factor(col)` special case
- [x] Automatic `group` from discrete aesthetics
- [x] `stat_identity`, `stat_count`, `stat_bin` (bins and binwidth)
- [x] `position_identity`, `position_stack`
- [x] `geom_point`
- [x] `geom_line`, `geom_path`
- [x] `geom_col`, `geom_bar`
- [x] `geom_histogram`
- [x] `geom_area`
- [x] `geom_text`
- [x] `geom_hline`, `geom_vline`, `geom_abline`
- [x] Continuous position scale with ggplot expansion (5%)
- [x] Discrete position scale (expansion 0.6 units)
- [x] Extended Wilkinson breaks (`scales::extended_breaks`)
- [x] Default colour and fill scales (hue for discrete, gradient for continuous)
- [x] Default size, shape and alpha scales
- [x] `labs()`, `xlab()`, `ylab()`, `ggtitle()`
- [x] `coord_cartesian`
- [x] Golden tests: scatter, line, bar and histogram (`mtcars`, `mpg`)

## Phase 4 — Layout, guides, themes
- [x] gtable-like layout engine with text-driven margins
- [x] Title, subtitle and caption placement
- [x] Axis titles, ticks and tick labels
- [x] `guide_axis(angle=)` and label overlap avoidance
- [x] Discrete legend with per-geom `draw_key_*`
- [x] Continuous colour bar legend
- [x] Legend merging (same title and breaks)
- [x] `legend.position` (right, left, top, bottom, none, inside)
- [x] Theme elements: `element_text`, `element_line`, `element_rect`, `element_blank`
- [x] Theme inheritance tree and `base_size` scaling
- [x] `theme()` overrides
- [x] `theme_grey` (default)
- [x] `theme_bw`, `theme_minimal`, `theme_classic`
- [x] `theme_light`, `theme_dark`, `theme_void`
- [x] Golden tests: all themes, legend positions

## Phase 5 — Facets and output (MVP)
- [x] `facet_wrap` (nrow, ncol)
- [x] `facet_grid("rows ~ cols")`
- [x] Facet strips
- [x] Facet `scales = "free" / "free_x" / "free_y"`
- [x] `->render(w, h)` with a `dpi` option
- [x] `->save_png(path, w, h)`
- [x] `image_convert()` (BGRA, premultiplied)
- [x] `examples/basic.c`
- [x] `examples/sdl3_viewer.c` (resize re-render, pixel density → DPI)
- [x] README with quick start
- [x] Example gallery (code next to image)
- [x] Tag v0.1 (MVP milestone)

## Phase 6 — Stats and geoms expansion
- [x] `geom_boxplot` / `stat_boxplot`
- [x] `geom_violin` / `stat_ydensity`
- [x] `geom_density` / `stat_density` (KDE, `bw.nrd0`)
- [x] `geom_smooth` / `stat_smooth` (`lm`, with SE ribbon)
- [x] `stat_smooth` `loess` method
- [x] Match R's loess exactly: kd-tree `surface = "interpolate"`, approximate statistics, tie handling (verify against R output)
- [x] `geom_ribbon`
- [x] `geom_errorbar`, `geom_pointrange`, `geom_linerange`, `geom_crossbar`
- [x] `geom_segment`, `geom_rect`
- [x] `geom_tile`, `geom_raster`, `geom_rug`
- [x] `geom_step`, `geom_freqpoly`
- [x] `geom_label`
- [x] `geom_contour` (marching squares)
- [x] `geom_density_2d`
- [x] `geom_hex`, `geom_bin_2d`
- [x] `position_dodge`, `position_dodge2`
- [x] `position_fill`, `position_jitter`, `position_nudge`, `geom_jitter`
- [x] Horizontal orientation (`orientation`, flipped aesthetics) for bar, col, histogram, boxplot, density, violin
- [x] `after_stat()` and `after_scale()` mappings
- [x] Unit tests vs R values (KDE, loess, quantiles, binning)

## Phase 7 — Scales expansion
- [x] Transforms: `log10`, `sqrt`, `reverse`
- [x] `limits`, `breaks`, `labels`, `expand` arguments
- [x] `scale_*_manual`, `scale_*_identity` (with `limits`, `breaks`, `labels` for non-position scales)
- [x] `scale_*_gradient`, `gradient2`, `gradientn` (with `limits`, `breaks`, `labels`)
- [x] `scale_*_brewer`, `distiller`, `fermenter` (palette tables)
- [x] `scale_*_viridis_d`, `_c`, `_b`
- [x] Date and datetime column types
- [x] `scale_x_date`, `scale_x_datetime` with break labelling
- [x] Label formatters: percent, comma, dollar, scientific

## Phase 8 — Coordinates
- [x] `coord_flip`
- [x] `coord_fixed`
- [x] `coord_cartesian(xlim, ylim)` zoom without dropping data
- [x] `coord_trans`
- [x] `coord_polar` with geometry subdivision
- [x] `coord_radial` (ggplot2 3.5+: axis guides, inner radius, partial arcs)

## Phase 9 — Aesthetic expressions
- [x] Expression tokenizer and parser
- [x] Evaluator: arithmetic and comparisons
- [x] Functions: `log`, `sqrt`, `exp`, `abs`, `factor`, `cut_width`
- [x] String literals, plus migrating the `factor()` special case to the parser
- [x] Unit tests for the expression engine

## Phase 10 — Polish
- [x] `annotate()`
- [x] `guides()`, `guide_legend(nrow, reverse)`
- [x] Title and caption alignment options
- [x] Verify axis titles when x or y is not mapped (now "x"/"y"; ggplot2 may show none or the first mapped `ymin`-family variable)
- [x] Drawing backend interface: the render pipeline records a display list (paths, strokes with caps/joins/dashes, fills, text, clips, transforms, alpha, images) that the raster canvas, SVG and PDF replay; identical layout in all three (same font metrics); the list can later be replayed per raster band on several threads
- [x] SVG backend (required): `ggsave()`-style `save_svg(path, width, height, units)` / `render_svg()`; native paths and strokes, opacity, clip paths, text as `<text>` (Liberation Sans) with an option for glyph outlines, `geom_raster` as an embedded PNG; tests: well-formed XML, stable reference files
- [x] PDF backend (required, for publishers): PDF 1.4 writer, `save_pdf(path, width, height, units)`; Flate-compressed content streams, transparency via ExtGState, clipping, Liberation Sans embedded (subset TrueType, selectable text), images; tests: structure check and, in CI, rasterised pages compared with the PNG goldens
- [x] Physical output sizes for all backends: width/height in in, cm, mm or px plus dpi (as `ggsave(units, dpi)`), with text and line sizes in points
- [x] API reference documentation
- [x] Full gallery
- [x] Legend keys: a layer draws a key only for the values present in its own data (ggplot2 3.5+; see the `aes_expr_literal` golden)
- [x] Align drawing defaults with ggplot2 4.0 (boxplot part styles and staples, violin quantiles, `geom_label` border/text colours), checked against R
- [x] Theme `ink` and `paper` (ggplot2 4.0): theme element colours and geom default colours derived from two colours, checked against R

## Phase 11 — Performance optimisation
Baseline: [tools/bench_baseline.txt](tools/bench_baseline.txt). Every optimisation keeps output identical (goldens and R reference tests unchanged).
- [x] No hidden mutable global state: rule in CLAUDE.md; fix the statics in `viridis.c` and `loess.c`
- [x] Benchmark program `tools/cyplot_bench` and a recorded baseline
- [x] Point sprites: shapes pre-rasterised at sub-pixel offsets and blended (target: 100k-point scatter at least 10x faster)
- [x] Text speed for plots with many labels (glyph sprites measured and dropped: within the golden tolerance they need ~4,000 offsets per glyph, about one per glyph drawn): exact rasterizer savings and band culling of text instead
- [x] Fast PNG encoder: faster deflate, compression level option (target: 5x)
- [x] SIMD span compositing and coverage accumulation: plain C reference, SSE2/NEON paths, AVX2 chosen at run time; bit-identical results
- [x] Heavy stat kernels: cache-blocked, vectorised `kde2d` (target: 100k-point `geom_density_2d` 10x faster); loess measured (linear: 34 ms with standard errors at n = 50,000), sparse operator rows tried and dropped (slower at the default span)
- [x] Thread pool and a thread-count setting; deterministic output whatever the count
- [x] Banded multithreaded rasterisation (the display list replayed per band)
- [x] Threaded stats per group and per panel; parallel PNG compression
- [x] Thread-safety audit (error state, font cache, chain sinks) and a stress test rendering plots from several threads (ThreadSanitizer in CI)
- [x] Per-render scratch arena for the build/draw pipeline: save/restore marks to bound peak memory, chunked buffers instead of realloc, plain malloc under sanitizers; plots, data frames and images keep malloc

## Phase 12 — Toward 1.0
1.0 promises a stable API: what compiles against 1.x keeps compiling, and
plots keep their look. This phase settles the API, makes cyplot installable
and closes the gaps users meet first.
- [x] API review: names, argument structs and defaults against ggplot2 4.0, and every public short name and `cy_` long name; fix inconsistencies now, listing each breaking change
- [x] Compatibility policy (`docs/compatibility.md`): semantic versioning, what is API (source compatibility) and what is not (the layout of method structs, internal headers, exact pixels within the golden tolerance), deprecation before removal
- [x] Install and packaging: `install()` rules (library, header, licences), a CMake package config (`find_package(cyplot)` giving `cyplot::cyplot`), a pkg-config file; a CI job builds an example against the installed package
- [x] Shared-library build (`BUILD_SHARED_LIBS`): only the public API exported (visibility, `__declspec(dllexport)`), a versioned soname; built and tested in CI on Linux, macOS and Windows
- [x] `CHANGELOG.md` (0.1.0 and 0.2.0 written up, then every release) and a release checklist (version in `CMakeLists.txt` and `cyplot.h`, changelog, tag, release notes)
- [x] `geom_polygon` (with `subgroup` holes), checked against R
- [x] Facet labellers: `label_value`, `label_both`, `labeller()` per variable, lookup tables (`as_labeller`)
- [x] Plot tags: `labs(.tag)`, `theme(.plot_tag, .plot_tag_position)`
- [x] Arrows: `arrow(.angle, .length, .ends, .type)` for `geom_segment`, `geom_path`, `geom_line` and `annotate("segment")`, checked against R
- [x] Secondary axes: `sec_axis(.transform, .name, .breaks, .labels)` and `dup_axis()` for continuous x and y
- [x] Error messages and examples: every error names the call and the argument; the reference's code examples compiled and run by a test
- [x] Early users: `CONTRIBUTING.md`, issue templates, and the reports from the first users triaged into fixes or later tasks
- [x] Release 1.0.0: final API check against the compatibility policy, version bump, changelog, tag and release notes

## Phase 13 — 3D plots (beyond ggplot2; planned for a future version)
ggplot2 has no 3D. cyplot adds static 3D views projected onto the 2D canvas,
in the manner of R's `persp()` (viewing parameters `theta`, `phi`, `r`, `d`,
`expand`; shading `ltheta`, `lphi`, `shade`), checked against R numerically.
As everywhere, implemented from R's documentation and observed behaviour,
never by translating R's (GPL) source. Every 2D plot stays unchanged.
- [x] Design in PLAN.md: API (`aes(x, y, z)`, `coord_3d()`, `geom_surface()`), the viewing transform, the box, axes and depth-ordering rules, what is out of scope (interactive rotation, transparency sorting across intersecting surfaces)
- [x] z as a position aesthetic: a trained z scale (continuous, with transforms, breaks, labels, limits), `scale_z_continuous()`, `zlim()`, `labs(.z = ...)`
- [x] `coord_3d(.theta, .phi, .r, .d, .expand, .scale)`: data → unit box → perspective projection into the panel, as `persp()`/`trans3d()`; projected points checked against R for several views
- [x] The 3D panel: the box with its back faces filled and gridded (`panel.background`, `panel.grid`), front edges optional; drawn under the data
- [x] 3D axes: x, y and z along the visible box edges chosen from the view, with ticks, tick labels and titles placed and justified in projected space; theme elements reused (`axis.text`, `axis.ticks`, `axis.title`)
- [x] Depth-sorted drawing: the layers' primitives (points, segments, polygons) collected with their depth and drawn far to near (painter's algorithm), deterministic for ties, the same in PNG, SVG and PDF
- [x] 3D scatter: `geom_point` under `coord_3d` (colour, size, shape, alpha legends as in 2D)
- [x] 3D lines: `geom_path` / `geom_line` under `coord_3d`, segments split for depth ordering
- [x] `geom_surface()`: a surface from gridded x, y, z (as `geom_raster` takes data), drawn as quads; fill by z through the fill scale or a constant; edges as a wireframe (`.colour`, `.linewidth`; `.fill = NA` for a wireframe alone)
- [x] Surface shading: Lambert shading from a light direction (`.ltheta`, `.lphi`, `.shade`), as `persp()`; checked against R's shaded colours
- [x] Facets, legends, titles and themes with `coord_3d` (one view per panel; legends from the z / fill scales)
- [x] Goldens and R references: projections and shading against R, golden images of scatter, lines, wireframe and shaded surfaces from several views
- [x] Gallery examples (3D scatter, surface, wireframe, faceted views) and an API reference section
- [x] Performance: a 200 x 200 surface (80k triangles) and a 100k-point 3D scatter in the benchmark, measured against their 2D equivalents; the depth sort a radix sort of a few ms (measured: 3D at about 1.3x the 2D scatter and the flat surface, the extra being the projection and the emission of every row before the shared drawing)
