# ccplot — Task List

Progress tracker for [PLAN.md](PLAN.md). Each box is ticked when its task is
finished, meaning it builds on gcc and MSVC and its tests pass.

**Status:** 3 / 136 tasks done. Current phase: Phase 0.

---

## Phase 0 — Scaffolding
- [ ] Create directory layout (`include/`, `src/`, `third_party/`, `assets/`, `examples/`, `tests/`, `tools/`)
- [x] `LICENSE` (MIT)
- [x] Private GitHub repo `mancap314/ccplot`, push to `main`
- [ ] CI workflow: Linux gcc/clang, macOS clang, Windows MSVC/MinGW, ASan (ticked when green on real code)
- [ ] `CMakeLists.txt`: C11, static library target, strict warnings (gcc and MSVC)
- [ ] Ninja builds verified with MinGW gcc 13 and MSVC 19.44
- [ ] gcc build option for ASan and UBSan
- [ ] Vendor `stb_truetype.h` and `stb_image_write.h`, with third-party notices
- [ ] Minimal test runner, wired into `ctest`
- [ ] `tools/imgdiff`: per-pixel tolerance compare that writes a diff PNG
- [ ] Golden-image test helper (render, compare, report)
- [x] `.gitignore`, `git init`, initial commit

## Phase 1 — Raster core
- [ ] `Image` type (RGBA8), `image_new`, `image_free`, `image_save_png`
- [ ] `Canvas` with premultiplied internal buffer, clip-rect stack and affine transform
- [ ] Path builder: move, line, cubic, arc, close
- [ ] Curve flattening with a tolerance
- [ ] Coverage-accumulation scanline rasterizer (non-zero and even-odd)
- [ ] Polygon fill with alpha compositing
- [ ] Stroker: butt, round and square caps
- [ ] Stroker: miter (with limit), round and bevel joins
- [ ] Dash patterns, matching R `linetype` 0–6
- [ ] Colour parsing: `#RRGGBB[AA]` and all R `colors()` names
- [ ] HCL → sRGB conversion
- [ ] Embed Liberation Sans as a C array
- [ ] Text: glyph rasterization and cache via `stb_truetype`
- [ ] Text: measurement (width, ascent, descent, line height)
- [ ] Text: hjust and vjust alignment, plus rotation
- [ ] Point shapes: R `pch` 0–25 (stroke, fill and stroke+fill variants)
- [ ] Golden tests: lines, joins, dashes, polygons, shapes, rotated text

## Phase 2 — Fluent runtime and data frame
- [ ] `chain.c`: generic header struct, `self()` stack (`_Thread_local`)
- [ ] Reference counting and freeing of ephemeral objects (`refs == 0`)
- [ ] `$()` bind and `$$` save macros
- [ ] Sticky-error mechanism and `ccplot_last_error()`
- [ ] Debug assertion for a wrong current self
- [ ] Designated-initializer argument macro pattern (`geom_x(...)` → `geom_x_((Args){...})`)
- [ ] `DataFrame`: double, string and factor columns, with NA
- [ ] Data frame builder API (`df_new()->col_d()->col_s()`)
- [ ] `df_from_csv()` with type inference
- [ ] Group-by on discrete columns
- [ ] Built-in datasets: `mtcars`, `iris`, `mpg`
- [ ] Unit tests: CSV, factors, grouping, refcount lifetime (clean under ASan)

## Phase 3 — Grammar pipeline MVP
- [ ] `Plot` and `Layer` structs, `ccplot(df, aes)` entry point
- [ ] `aes()`: x, y, colour, fill, size, shape, alpha, linetype, group, label
- [ ] Aesthetic evaluation: column lookup plus the `factor(col)` special case
- [ ] Automatic `group` from discrete aesthetics
- [ ] `stat_identity`, `stat_count`, `stat_bin` (bins and binwidth)
- [ ] `position_identity`, `position_stack`
- [ ] `geom_point`
- [ ] `geom_line`, `geom_path`
- [ ] `geom_col`, `geom_bar`
- [ ] `geom_histogram`
- [ ] `geom_area`
- [ ] `geom_text`
- [ ] `geom_hline`, `geom_vline`, `geom_abline`
- [ ] Continuous position scale with ggplot expansion (5%)
- [ ] Discrete position scale (expansion 0.6 units)
- [ ] Extended Wilkinson breaks (`scales::extended_breaks`)
- [ ] Default colour and fill scales (hue for discrete, gradient for continuous)
- [ ] Default size, shape and alpha scales
- [ ] `labs()`, `xlab()`, `ylab()`, `ggtitle()`
- [ ] `coord_cartesian`
- [ ] Golden tests: scatter, line, bar and histogram (`mtcars`, `mpg`)

## Phase 4 — Layout, guides, themes
- [ ] gtable-like layout engine with text-driven margins
- [ ] Title, subtitle and caption placement
- [ ] Axis titles, ticks and tick labels
- [ ] `guide_axis(angle=)` and label overlap avoidance
- [ ] Discrete legend with per-geom `draw_key_*`
- [ ] Continuous colour bar legend
- [ ] Legend merging (same title and breaks)
- [ ] `legend.position` (right, left, top, bottom, none, inside)
- [ ] Theme elements: `element_text`, `element_line`, `element_rect`, `element_blank`
- [ ] Theme inheritance tree and `base_size` scaling
- [ ] `theme()` overrides
- [ ] `theme_grey` (default)
- [ ] `theme_bw`, `theme_minimal`, `theme_classic`
- [ ] `theme_light`, `theme_dark`, `theme_void`
- [ ] Golden tests: all themes, legend positions

## Phase 5 — Facets and output (MVP)
- [ ] `facet_wrap` (nrow, ncol)
- [ ] `facet_grid("rows ~ cols")`
- [ ] Facet strips
- [ ] Facet `scales = "free" / "free_x" / "free_y"`
- [ ] `->render(w, h)` with a `dpi` option
- [ ] `->save_png(path, w, h)`
- [ ] `image_convert()` (BGRA, premultiplied)
- [ ] `examples/basic.c`
- [ ] `examples/sdl3_viewer.c` (resize re-render, pixel density → DPI)
- [ ] README with quick start
- [ ] Example gallery (code next to image)
- [ ] Tag v0.1 (MVP milestone)

## Phase 6 — Stats and geoms expansion
- [ ] `geom_boxplot` / `stat_boxplot`
- [ ] `geom_violin` / `stat_ydensity`
- [ ] `geom_density` / `stat_density` (KDE, `bw.nrd0`)
- [ ] `geom_smooth` / `stat_smooth` (`lm`, with SE ribbon)
- [ ] `stat_smooth` `loess` method
- [ ] `geom_ribbon`
- [ ] `geom_errorbar`, `geom_pointrange`, `geom_linerange`, `geom_crossbar`
- [ ] `geom_segment`, `geom_rect`
- [ ] `geom_tile`, `geom_raster`
- [ ] `geom_step`
- [ ] `geom_label`
- [ ] `geom_rug`
- [ ] `geom_jitter`
- [ ] `geom_freqpoly`
- [ ] `geom_contour` (marching squares)
- [ ] `geom_density_2d`
- [ ] `geom_hex`, `geom_bin_2d`
- [ ] `position_dodge`, `position_dodge2`
- [ ] `position_fill`, `position_jitter`, `position_nudge`
- [ ] `after_stat()` and `after_scale()` mappings
- [ ] Unit tests vs R values (KDE, loess, quantiles, binning)

## Phase 7 — Scales expansion
- [ ] Transforms: `log10`, `sqrt`, `reverse`
- [ ] `limits`, `breaks`, `labels`, `expand` arguments
- [ ] `scale_*_manual`, `scale_*_identity`
- [ ] `scale_*_gradient`, `gradient2`, `gradientn`
- [ ] `scale_*_brewer`, `distiller`, `fermenter` (palette tables)
- [ ] `scale_*_viridis_d`, `_c`, `_b`
- [ ] Date and datetime column types
- [ ] `scale_x_date`, `scale_x_datetime` with break labelling
- [ ] Label formatters: percent, comma, dollar, scientific

## Phase 8 — Coordinates
- [ ] `coord_flip`
- [ ] `coord_fixed`
- [ ] `coord_cartesian(xlim, ylim)` zoom without dropping data
- [ ] `coord_trans`
- [ ] `coord_polar` / `coord_radial` with geometry subdivision

## Phase 9 — Aesthetic expressions
- [ ] Expression tokenizer and parser
- [ ] Evaluator: arithmetic and comparisons
- [ ] Functions: `log`, `sqrt`, `exp`, `abs`, `factor`, `cut_width`
- [ ] String literals, plus migrating the `factor()` special case to the parser
- [ ] Unit tests for the expression engine

## Phase 10 — Polish
- [ ] `annotate()`
- [ ] `guides()`, `guide_legend(nrow, reverse)`
- [ ] Title and caption alignment options
- [ ] Performance: 1M-point scatter, glyph and shape caching
- [ ] Optional SVG backend via the canvas interface
- [ ] API reference documentation
- [ ] Full gallery
