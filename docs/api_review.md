# API review for 1.0

The public API ([include/cyplot.h](../include/cyplot.h)) compared with
ggplot2 4.0.4, before the API is frozen for 1.0. The review covers names,
argument structs, defaults and namespaces.

## Method

[tools/api_check.py](../tools/api_check.py) reads the header and finds
every function's argument struct, its fields, and the defaults the macros
set. [tools/api_formals.R](../tools/api_formals.R) lists the formal
arguments and defaults of the ggplot2 (and scales) functions with the same
names. The check compares them, with ggplot2's dots written as
underscores:

```sh
python tools/api_check.py include/cyplot.h x x names.txt     # the names to look up
Rscript tools/api_formals.R names.txt formals.tsv aes.txt
python tools/api_check.py include/cyplot.h formals.tsv aes.txt > report.md
```

The report lists:

- the fields a function's struct has that the ggplot2 function does not;
- the explicit defaults on both sides;
- the ggplot2 arguments that cyplot does not take.

Run it again before each release.

## Breaking changes

Two names differed from ggplot2's for the same thing. They now follow
ggplot2:

| Before (0.2.0) | Now | Why |
|---|---|---|
| `ggtitle(.title = "...")` | `ggtitle(.label = "...")` | ggplot2's argument is `label` (`ggtitle(label, subtitle)`). Positional use, `ggtitle("Title", "Subtitle")`, is unchanged. |
| `guide_legend(.byrow = 1)` | `theme(.legend_byrow = 1)` | ggplot2 3.5 moved `byrow` from `guide_legend()` to the `legend.byrow` theme setting. |

## Checked and unchanged

**Names and spellings.** Every other field is named as its ggplot2
argument, with dots as underscores. That includes ggplot2 4.0's newer
spellings:

- boxplot parts: `staplewidth`, `outliers`, `whisker_colour`,
  `median_linewidth` and so on;
- violin quantiles: `quantiles`, `quantile_colour`, ...;
- `geom_label` parts: `border_colour`, `text_colour`, `label_padding`;
- `coord_radial(.reverse)`, `contour_var`;
- `transform` (with the older `trans` still accepted);
- the theme's `ink`, `paper` and `accent`.

Both `colour` and `color` are accepted.

**Defaults.** Every default that cyplot sets explicitly agrees with
ggplot2's. `CY_NA` and `NULL` stand for ggplot2's `NULL`, `NA` and
`waiver()`: "not given, use the default". For example, `theme_grey()`
without `.base_size` means 11, and `guide_axis()` without `.n_dodge`
means 1.

**Namespace.** Every function and type is prefixed `cy_`, `cyplot_`, `Cc`
or `CY_`. The short ggplot2 names (`cyplot`, `geom_point`, `Plot`, ...)
are macros that can be switched off: `CYPLOT_NO_SHORT_NAMES` turns them all
off, `CYPLOT_NO_DATASET_NAMES` the datasets only, and `CYPLOT_NO_DOLLAR`
turns off `$` / `$$`.

## Differences kept on purpose

These follow from C, not from oversight:

- **One argument, two fields:** an R argument that takes either a number
  or a name becomes two fields. Density's `bw` is `.bw = 0.3` or
  `.bw_rule = "nrd"`. Scale labels are `.labels` (strings) or `.label_fn`
  (`label_percent()`, ...).
- **Vectors in `annotate()`:** R takes vectors through `x`, `y` and so
  on. In C, `.x` sets one annotation, and `.xs = cy_c(2, 4)` sets many
  (also `.ys`, `.xmins`, `.labels`, ...).
- **Shared argument structs:** the geoms share `CyLayerArgs`; the coords,
  some scale families, the positions and the elements each share one
  struct. A field set on a function that does not use it is ignored, for
  example `coord_cartesian(.theta = "y")`. The task on error messages
  (TASKS.md, Phase 12) should report these instead.
- **cyplot's own additions:**
  - `->threads(n)`;
  - `render()`, `render_dpi()`, `render_svg()`, `save_png()`, `save_svg()`,
    `save_pdf()`;
  - `ggsave(.text_as_paths, .compression)`;
  - `read_csv()`, `df_new()` and the `col_*` builders.
- **`aes()` takes strings:** column names or R expressions, such as
  `aes("x", .colour = "factor(cyl)")`, since C has no unevaluated
  arguments.

## Not taken yet

None of these is needed to freeze the API. Each can come later as a new
field or function without breaking code that compiles today.

- **In Phase 12:**
  - `labs(.tag)` and the `plot.tag` theme settings;
  - facet `labeller`;
  - `arrow()` on segments, paths and lines;
  - `sec_axis()` / `dup_axis()`.

  (`geom_polygon` came in Phase 12, after this review.)
- **Scales:** `minor_breaks`, `n_breaks`, `oob`, `na_value` on position
  scales; `position` (axis side); `guide` on continuous position scales;
  `aesthetics` (one scale for several aesthetics); `space`; `palette`;
  `timezone`.
- **Coordinates:** `clip`; `coord_radial(.rotate_angle)`.
- **Facets:**
  - `facet_wrap`: `dir`, `strip_position`, `as_table`, `drop`, `axes`,
    `axis_labels`, `space`;
  - `facet_grid`: `switch`, `space`, `margins`, `shrink`.
- **Guides:** `title`, `minor_ticks`, `cap` and `position` on
  `guide_axis`; `direction`, `override_aes` and `position` on legends; bar
  options such as `nbin`, `display` and `draw_ulim`.
- **Geoms:**
  - `lineend` / `linejoin` / `linemitre` on lines and polygons;
  - `geom_text(.parse, .check_overlap)`;
  - `geom_raster(.interpolate)`;
  - `geom_rug(.outside, .length)`;
  - `geom_crossbar`'s `middle_*`;
  - `size_unit`.
- **Theme:**
  - the side-specific elements (`axis.text.x.top`, `axis.line.y.right`,
    ...);
  - `legend.key.width/height`, `legend.justification`, `legend.box`;
  - `panel.spacing`, `panel.ontop`;
  - `strip.placement`;
  - `aspect.ratio`;
  - the `geom`, `point` and `polygon` elements.
- **Labels:** `scales::label_number(.style_positive, .style_negative,
  .scale_cut, .trim)`.
- **Text:** fonts other than Liberation Sans (`family`).

## Final check for 1.0.0

Re-run on 2026-12-03 with the [method](#method) above, against ggplot2
4.0.4, after Phase 12 added `geom_polygon`, facet labellers, plot tags,
arrows and secondary axes. Their names and arguments follow ggplot2, with
these differences kept on purpose:

- `sec_axis()` and `dup_axis()` take `.label_fn` for a label function, as
  the position scales do (R passes a function as `labels`). The
  transformation is a formula string, `"~ . * 2"`.
- `theme(.plot_tag_position_xy = { x, y })` is ggplot2's numeric
  `plot.tag.position`: a C field has one type.
- `arrow(.units)` replaces R's `unit()`: `.length` is a number.
- Labellers are values (`label_both()`), and `labeller()` takes
  `.vars = { { "cyl", &label_both() } }` for R's `cyl = label_both`.

Not taken, and addable later without breaking code:
`sec_axis(.guide)`; `labeller(.keep_as_numeric)`; `label_parsed` and
`label_bquote`; `lineend` / `linejoin` / `linemitre` on `geom_polygon`;
secondary axes on discrete and date scales.

The deprecated names of [compatibility.md](compatibility.md#deprecated-now)
stay in 1.0: they were deprecated in this release, so the policy removes
them in 2.0 at the earliest.

## Additions in 1.1.0

The 3D plots have no ggplot2 counterpart. Their names follow ggplot2's
patterns and R's `persp()`: `coord_3d(.theta, .phi, .r, .d, .scale,
.expand, .ltheta, .lphi, .shade)` takes `persp()`'s parameters and
defaults; `scale_z_continuous()`, `zlim()` and `labs(.z)` mirror the x and
y names; `geom_surface()` takes the arguments of the other geoms.
