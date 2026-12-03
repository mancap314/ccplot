# cyplot — Development Plan

A ggplot2-style grammar-of-graphics plotting library in pure C11. It renders to
an RGBA pixel buffer that can be shown with SDL3 or any other renderer, or saved
as PNG. The public API is a fluent interface using the technique from
[*Fluent interface in C: look ma, no `this`*](https://opensource.googleblog.com/2026/11/fluent-interface-in-c-look-ma-no-this.html).

```c
Image *img =
  cyplot(mtcars, aes(.x = "wt", .y = "mpg", .colour = "factor(cyl)"))
    ->geom_point(.size = 3, .alpha = 0.7)
    ->geom_smooth(.method = "lm", .se = true)
    ->facet_wrap("~ am")
    ->scale_colour_brewer(.palette = "Set1")
    ->labs(.title = "Fuel economy", .x = "Weight (1000 lbs)")
    ->theme_minimal(.base_size = 12)
    ->render(800, 600);

image_save_png(img, "plot.png");
```

---

## 1. Goals and non-goals

**Goals**
- Match ggplot2's feature set and naming as closely as C allows: the same
  function names, argument names, defaults and visual defaults (`theme_grey`,
  the hue palette, the expansion rules, tick placement).
- Pure C11. The only dependency is the vendored `stb_truetype.h` (the PNG
  encoder is cyplot's own; tools and tests also use `stb_image.h` and
  `stb_image_write.h`). No other runtime dependencies.
- Build with both MinGW gcc and MSVC. Linux and macOS should come for free.
- Output looks visually close to ggplot2. Pixel-identical output is not a goal.
- The renderer is behind a small backend interface. PNG, SVG and PDF output
  are all required: vector formats are what scientific publishers ask for.

**Non-goals**
- The R operator syntax (`+`) and R's non-standard evaluation. Column names and
  formulas are strings.
- The ggplot2 extension ecosystem and plotmath.
- Interactivity. The caller's renderer (for example SDL3) handles display.

---

## 2. API conventions

| ggplot2 | cyplot |
|---|---|
| `ggplot(df, aes(x = wt))` | `cyplot(df, aes(.x = "wt"))` |
| `+ geom_point(size = 3)` | `->geom_point(.size = 3)` |
| `facet_wrap(~ cyl)` | `->facet_wrap("~ cyl")` |
| `ggsave("f.png", w, h)` | `->render(w, h)` then `image_save_png(img, path)`, or `->save_png(path, w, h)` |

- **Named and optional arguments.** Each method is a macro over a
  designated-initializer compound literal:
  `#define geom_point(...) geom_point_((GeomPointArgs){ __VA_ARGS__ })`.
  A zero or NULL field means "use the ggplot default". Where 0 is a meaningful
  value, the field gets a `has_` flag or an `NA` sentinel.
- **Fluent runtime.** This follows the article's design:
  - a common header struct with function-pointer members;
  - a per-type `self()` holding the current object, with an intrusive stack for
    nesting, which is `_Thread_local` under C11;
  - reference counting for temporaries. Objects such as `aes()` start with
    `refs == 0` and are freed by the method that consumes them.
- **Re-binding a stored plot.** A stored plot is re-entered with `$(p)->...`.
  `cyplot()` binds automatically. This is a documented pitfall: calling
  `p->geom_point()` after building a second plot `q` acts on `q`.
  - **Debug-build guard:** each method asserts that the current self matches
    the receiver, where it can tell.
- **Sticky errors.** A chain can't return an error midway. Errors are recorded
  on the plot, and later methods do nothing. `render()` returns NULL, and the
  message is available from `cyplot_last_error()`.
- **Ownership:**
  - `render()` returns an `Image*` that the caller owns and frees with
    `image_free()`.
  - The plot is freed with `cyplot_free(p)`. A one-shot chain that ends in
    `->render()` or `->save_png()` frees itself.
  - Data frames are reference-counted and shared.
- **Short names.** Unprefixed names (`aes`, `geom_point`, `theme_minimal`) are
  macros in `cyplot.h`. Define `CYPLOT_NO_SHORT_NAMES` to get only the
  prefixed `cy_` forms.

---

## 3. Architecture

The pipeline mirrors `ggplot_build()` and `ggplot_gtable()`:

```
 Fluent API (cyplot.h)  ──builds──▶  Plot spec (layers, scales, coord, facet, theme, labels)
                                          │
                          render(w,h)     ▼
  1. evaluate aesthetics per layer (column lookup, expressions)
  2. facet: assign rows to panels
  3. stat: compute (bin, density, boxplot, smooth...)
  4. position: adjust (stack, dodge, jitter, fill)
  5. scales: train, then map (continuous/discrete → colour, size, shape...)
  6. coord: transform data → panel space (cartesian, flip, polar)
  7. layout: measure text, place panels/axes/strips/legends/titles (gtable-like)
  8. draw: geoms emit primitives → Canvas
                                          │
                                          ▼
 Raster core: path → stroke/fill → coverage AA → RGBA8 Image
```

### Source layout

```
cyplot/
  include/cyplot.h          public API (single include)
  src/
    raster/   canvas.c path.c stroke.c raster.c text.c color.c
    runtime/  chain.c (self stack, refcount)
    data/     frame.c csv.c datasets.c group.c
    grammar/  plot.c layer.c aes.c expr.c
    geom/     geom_point.c geom_line.c geom_bar.c ...
    stat/     stat_bin.c stat_density.c stat_smooth.c ...
    position/ position.c
    scale/    scale.c breaks.c palettes.c trans.c
    coord/    coord_cartesian.c coord_flip.c coord_polar.c
    facet/    facet_wrap.c facet_grid.c
    layout/   gtable.c guides.c axis.c
    theme/    theme.c elements.c themes_builtin.c
    output/   image.c png.c
  third_party/stb/          stb_truetype.h, stb_image_write.h
  assets/fonts/             embedded open-licensed sans font (as C array)
  examples/                 basic.c, sdl3_viewer.c, gallery.c
  tests/                    unit/ golden/ tools/imgdiff.c
  tools/ref/                optional R scripts producing reference ggplot PNGs
  CMakeLists.txt
```

---

## 4. Phases

Estimates are in focused working sessions with me, including render, inspect
and fix iterations. Each phase ends with passing tests and a short demo image.

### Phase 0: Scaffolding (0.5 session)
- CMake project, C11, strict warnings: `-Wall -Wextra -pedantic` and `/W4`.
  Builds as a static library with Ninja for both gcc and MSVC.
- Vendor the stb headers. A minimal test runner with no framework dependency.
- `imgdiff` tool: per-pixel tolerance, writes a diff image.
- **Done when:** `cmake --build` and `ctest` pass on both compilers.

### Phase 1: Raster core (2 sessions)
- `Image` (RGBA8, straight alpha on output, premultiplied internally).
  `Canvas` with a clip-rect stack and affine transform.
- Paths: move, line, cubic and arc. Curve flattening.
- Stroker:
  - miter, round and bevel joins;
  - butt, round and square caps;
  - dash patterns, to match ggplot's `linetype` values 0–6.
- Coverage-accumulation scanline rasterizer with non-zero and even-odd fill and
  sub-pixel accuracy.
- Colour:
  - parse ggplot colour names (all of R's `colors()`) and `#RRGGBB[AA]`;
  - alpha blending;
  - HCL → sRGB conversion, needed for ggplot's default hue palette.
- Text: `stb_truetype` with an embedded font, a glyph cache, measurement
  (width, ascent, descent), hjust/vjust, and rotation (needed for 90° labels).
- Point shapes: R's `pch` 0–25.
- **Done when:** golden images for lines, joins, dashes, polygons, all 26
  shapes and rotated text are visually clean with no jaggies.

### Phase 2: Fluent runtime and data frame (1 session)
- `chain.c`: the generic header, the self stack, refcount, `$()`, and a
  sticky-error helper.
- `DataFrame`:
  - column types `double`, `string` and `factor` (levels), with `NA`;
  - `df_from_csv()`;
  - builder API: `df_new()->col_d("x", arr, n)->col_s(...)`;
  - group-by on discrete columns.
- Built-in datasets: `mtcars`, `iris`, `mpg`. `diamonds` comes later, as an
  optional data file.
- **Done when:** unit tests cover CSV parsing, factor levels, grouping and
  refcount lifetime (checked under ASan with gcc).

### Phase 3: Grammar pipeline MVP (2–3 sessions)
- `Plot`, `Layer` and `aes()`: x, y, colour, fill, size, shape, alpha,
  linetype, group and label. Column names plus a `factor(col)` special case.
- Stats: `identity`, `count`, `bin`.
- Positions: `identity`, `stack`.
- Geoms: `point`, `line`, `path`, `col`, `bar`, `histogram`, `area`, `text`,
  `hline`, `vline`, `abline`.
- Scales:
  - continuous and discrete position scales with ggplot's expansion rule
    (5% continuous, 0.6 units discrete);
  - the extended Wilkinson break algorithm, as in `scales::extended_breaks`;
  - defaults for colour and fill (hue for discrete, gradient for continuous),
    size, shape and alpha;
  - `labs()`, `xlab()`, `ylab()`, `ggtitle()`.
- `coord_cartesian`.
- **Done when:** scatter, line, bar and histogram plots of `mtcars` and `mpg`
  render with correct axes and breaks.

### Phase 4: Layout, guides, themes (2–3 sessions)
- gtable-like layout engine: text measurement drives margins; titles,
  subtitle, caption, axis titles, tick labels and panel.
- Axes: ticks, labels, `guide_axis(angle=)`, and overlap avoidance.
- Legends:
  - discrete and continuous colour bars;
  - legend keys drawn by each geom (`draw_key_point`, `draw_key_rect`, ...);
  - merging legends that share a title and breaks;
  - `legend.position`.
- Theme system:
  - `element_text`, `element_line`, `element_rect`, `element_blank`;
  - ggplot's inheritance tree, `base_size` scaling, and `theme()` overrides;
  - built-in themes: `theme_grey` (default), `theme_bw`, `theme_minimal`,
    `theme_classic`, `theme_light`, `theme_dark`, `theme_void`.
- **Done when:** default output is recognisably ggplot, with the grey panel,
  white grid and legend on the right.

### Phase 5: Facets and output (1–2 sessions)
- `facet_wrap(nrow, ncol, scales)` and `facet_grid("rows ~ cols")`, with
  strips and `scales = "free" / "free_x" / "free_y"`.
- `render()`, `save_png()`, and an `image_to_sdl` example (SDL3 lives in the
  example only, never as a library dependency).
- `image_convert(img, CY_FMT_BGRA | CY_PREMULTIPLIED)` for renderers that need
  another layout, such as Win32 GDI or Cairo.
- The SDL3 example re-renders on window resize and uses the window's pixel
  density as the DPI, so plots stay sharp on high-DPI displays.
- **Done when:** `examples/sdl3_viewer.c` shows a faceted plot.

> **MVP milestone, about 9–12 sessions.** Tag v0.1. Write the README and an
> example gallery.

### Phase 6: Stats and geoms expansion (3–4 sessions)
- `boxplot`, `violin`, `density` (KDE with `bw.nrd0`), `smooth` (`lm` and
  `loess` with an SE ribbon), `ribbon`, `errorbar`, `pointrange`,
  `linerange`, `crossbar`, `segment`, `rect`, `tile`, `raster`, `step`,
  `label`, `rug`, `jitter`, `freqpoly`, `contour` (marching squares),
  `density_2d`, `hex`, `bin_2d`.
- Positions: `dodge`, `dodge2`, `fill`, `jitter`, `nudge`.
- `after_stat()` and `after_scale()` mappings.

### Phase 7: Scales expansion (2 sessions)
- Transforms: `log10`, `sqrt`, `reverse`. `limits`, `breaks`, `labels` and
  `expand` arguments.
- Colour scales: `manual`, `identity`, `gradient`, `gradient2`, `gradientn`,
  `brewer`/`distiller`/`fermenter` (embedded palette tables), and `viridis`
  in its d, c and b variants.
- Date and datetime column types, with `scale_x_date` and break labelling.
- Label formatters in the style of `scales::percent`, `comma`, `dollar` and
  `scientific`.

### Phase 8: Coordinates (1–2 sessions)
- `coord_flip`, `coord_fixed`, `coord_cartesian(xlim, ylim)` (zoom without
  dropping data), `coord_trans`, `coord_polar`/`coord_radial`. Polar needs
  geometry subdivision so straight lines curve.

### Phase 9: Aesthetic expressions (1–2 sessions)
- A small expression parser and evaluator for `aes`: arithmetic,
  comparisons, `log`, `sqrt`, `exp`, `abs`, `factor`, `cut_width`, and string
  literals. This turns the Phase 3 `factor()` special case into a general
  mechanism.

### Phase 10: Polish (ongoing)
- `annotate()`, `guides()`, `guide_legend(nrow, reverse)`, and
  `ggtitle`/`caption` alignment options.
- Performance: large scatter plots of 1M points, and glyph and shape caching.
- SVG and PDF backends through the drawing interface (PDF with the bundled
  font embedded), and physical output sizes (in, cm, mm, px with dpi).
- API reference docs and a gallery showing the cyplot code next to each
  image.

**Everyday-ggplot coverage (about 80%) is reached after Phase 9: roughly
20–25 sessions in total.**

### Phase 13: 3D plots (beyond ggplot2)

ggplot2 has no 3D. cyplot adds static 3D views projected onto the 2D
canvas, as R's `persp()` draws them. The design below is section 8.

---

## 5. Testing strategy

- **Unit tests** for pure logic: breaks, expansion, KDE, loess, quantiles,
  binning, CSV parsing, colour parsing, HCL conversion and the expression
  parser. These are checked against values computed by R.
- **Golden-image tests:** each feature has a tiny program that renders a PNG.
  `imgdiff` compares it with `tests/golden/` within a tolerance. Goldens are
  updated only after a human or Claude has inspected them visually.
- **Reference comparison (optional):** `tools/ref/*.R` produces the same plot
  in real ggplot2 at the same size, for side-by-side review. R isn't installed
  yet, so installing R would enable this.
- **Memory:** gcc builds with ASan and UBSan in CI. A leak check for
  refcounted chains, so every ephemeral object is freed.

---

## 6. Decisions (defaults chosen, change any)

| Decision | Default |
|---|---|
| C standard | C11, for `_Thread_local` and compound literals. MSVC supports it via `/std:c11`. |
| Compilers | MinGW gcc 13 and MSVC 19.44, both supported through CMake and Ninja. |
| Fluent runtime | Our own minimal implementation of the article's pattern, rather than vendoring `iso-c-chaining`. It is tailored to plot objects, and the license stays simple. |
| Font | Embedded Liberation Sans (SIL OFL 1.1), metric-compatible with Arial and close to ggplot's default look. |
| `aes` expressions | An R subset (Phase 9): arithmetic, comparisons, logic, string literals and about 30 functions (`log`, `factor`, `cut_width`, `ifelse`, `paste`, ...), also inside `after_stat()`. No user-defined functions or `stage()`. |
| Pixel format | RGBA8, sRGB, straight alpha in the returned `Image`. |
| DPI | `render(w, h)` in pixels with a `dpi` option (default 96). `base_size` is in points, like ggplot. |
| License | MIT. A `LICENSE` file is added in Phase 0. The vendored stb headers (public domain or MIT) and Liberation Sans (OFL 1.1) are compatible, and their notices are kept in `third_party/` and `assets/fonts/`. |

## 7. Risks

- **Layout fidelity.** ggplot's spacing rules come from many theme defaults
  and from how gtable combines them. They will be tuned against reference
  images, which is why R reference images are valuable.
- **The fluent `self()` model.** Interleaving two stored plots without `$()`
  silently targets the wrong plot. This is mitigated with debug assertions and
  documentation.
- **Loess and the stats numerics.** These are validated against R output.
- **Text quality.** `stb_truetype` has no hinting, so small fonts may look
  soft. The fallback is rendering glyphs with 3× horizontal oversampling.

---

## 8. 3D plots (Phase 13)

### Scope

- **In:** static perspective views of points, lines and surfaces inside a
  box, with axes, legends, facets and themes; PNG, SVG and PDF alike.
- **Out:** interactive rotation; lighting beyond Lambert shading; correct
  ordering of surfaces that intersect each other, or of translucent
  surfaces (the painter's algorithm draws whole primitives, so
  intersecting polygons can be wrong where they cross; `persp()` has the
  same limit); 3D text, arrows and other geoms (they fail with an error
  under `coord_3d`); polar and transformed coordinates in 3D.
- **R's licence:** `persp()` and `trans3d()` are GPL. Everything here is
  derived from R's documentation and from the matrices and colours R
  returns, checked numerically against R, never translated from its source.

### API

```c
cyplot(df, aes("x", "y", .z = "z", .colour = "g"))
    ->geom_point()
    ->coord_3d(.theta = 30, .phi = 30)           /* persp()'s view */
    ->labs(.z = "height")
    ->render(600, 500);

cyplot(volcano_df, aes("x", "y", .z = "z", .fill = "z"))
    ->geom_surface(.colour = "grey30", .linewidth = 0.2)
    ->coord_3d(.theta = 135, .phi = 30, .ltheta = -120, .shade = 0.75);
```

- **`z` is a position aesthetic** under `coord_3d`, with its own trained
  scale: `scale_z_continuous(.name, .limits, .breaks, .labels, .transform,
  .expand)`, `zlim()`, `labs(.z)`. Without `coord_3d`, `z` keeps its 2D
  meaning (the height of `geom_contour`) and is not a position.
- **`coord_3d(.theta, .phi, .r, .d, .scale, .expand)`**: persp()'s viewing
  parameters with its defaults (`theta = 0`, `phi = 15`, `r = sqrt(3)`,
  `d = 1`, `scale = 1`, `expand = 1`), plus shading for surfaces:
  `.ltheta`, `.lphi` (light direction, default -135 and 0) and `.shade`
  (NA: no shading). `.box = 1`, `.axes = 1` toggle the box and the axes.
- **`geom_surface()`**: gridded x, y, z (one row per grid point, like
  `geom_raster`) drawn as quads. Fill from the fill scale (mapped, e.g. to
  z) or a constant; edges as a wireframe from `.colour` and `.linewidth`;
  `.fill = "NA"` gives a wireframe alone.
- **Points and lines**: `geom_point`, `geom_path`, `geom_line` (and
  `geom_segment` with `zend`, later) accept z under `coord_3d`.

### The viewing transform

As `persp()` documents and returns it (the 4x4 matrix used by
`trans3d()`), a data point goes through:

1. **Scaling into the unit box:** each axis to [-1, 1] over its view range
   (`scale = 1`), or all axes by the largest range so the data keep their
   proportions (`scale = 0`); z is then multiplied by `expand`.
2. **Rotation:** about the z axis by `-theta` (azimuth) and about the x
   axis by `phi` (colatitude), the viewer looking down from above.
3. **Translation** of the eye to distance `r` from the box centre, and
   **perspective**: the homogeneous w grows with depth, `d` > 1 weakening
   and `d` < 1 strengthening the perspective.

The projected (x, y) are then fitted into the panel, keeping their aspect
ratio, as `persp()` fits them into the plot region. The matrix is checked
against `persp()`'s return value for several views, and projected points
against `trans3d()`.

### Drawing

- **The box:** of its 6 faces, the 3 facing away from the viewer are drawn
  first, filled with `panel.background` and gridded with `panel.grid` at
  the breaks; the front edges are drawn on top when `.box = 1`.
- **Axes:** each of x, y and z is drawn along one visible box edge chosen
  from the view (the edge on the outline nearest the viewer for x and y,
  a vertical outline edge for z), with ticks pointing out of the box, tick
  labels and the title placed and justified in projected space. They use
  `axis.text`, `axis.ticks` and `axis.title`.
- **Depth-sorted primitives:** under `coord_3d`, geoms do not draw. They
  emit primitives (a point, a segment, a polygon) with their projected
  coordinates, style and depth (the eye-space distance of their centre).
  After all layers, the primitives are sorted far to near and drawn: the
  painter's algorithm. Ties keep layer order, then row order, so the
  output is deterministic and the same in PNG, SVG and PDF.
- **Lines** are emitted as one segment per data step so they interleave
  correctly with points and surfaces.
- **Shading:** a facet's colour is multiplied by `((1 + c) / 2)^shade`,
  `c` the cosine between the facet's normal and the light, as `persp()`
  documents.

### Layout

The 3D panel replaces the panel area; its axes live inside the panel
(there are no axis rows and columns around it). Titles, legends, facets
and themes work as in 2D: each facet panel gets its own view of the same
box. The z scale feeds legends like any other scale when z is also mapped
to fill or colour.

### Performance

A 200 x 200 surface is 40,000 quads (80,000 triangles): projection and
sorting are O(n log n), and the drawing reuses the raster engine's
polygon fill. Target: within the time of the equivalent 2D plot
(`geom_raster` of the same grid, a 2D scatter of the same points).
