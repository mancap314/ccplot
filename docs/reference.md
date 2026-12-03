# cyplot API reference

cyplot is a ggplot2-style plotting library in pure C11. This page lists the
whole public API of [`include/cyplot.h`](../include/cyplot.h), grouped as in
ggplot2. For worked examples with images, see the [gallery](gallery/README.md).

Every name follows ggplot2, with R's `.` written as `_` (`plot.title`
becomes `.plot_title`). Where cyplot differs from ggplot2, this page says so.

**Contents**

1. [How a cyplot program looks](#1-how-a-cyplot-program-looks)
2. [Arguments, NA and defaults](#2-arguments-na-and-defaults)
3. [Objects, ownership and errors](#3-objects-ownership-and-errors)
4. [Data frames](#4-data-frames)
5. [Plots and aesthetics](#5-plots-and-aesthetics)
6. [Expressions in aes()](#6-expressions-in-aes)
7. [Layers: geoms](#7-layers-geoms)
8. [Stats and positions](#8-stats-and-positions)
9. [Annotations](#9-annotations)
10. [Scales](#10-scales)
11. [Coordinate systems](#11-coordinate-systems)
12. [Facets](#12-facets)
13. [Labels and guides](#13-labels-and-guides)
14. [Themes](#14-themes)
15. [Output: images, PNG, SVG, PDF](#15-output-images-png-svg-pdf)
16. [Differences from ggplot2](#16-differences-from-ggplot2)

---

## 1. How a cyplot program looks

```c
#include "cyplot.h"

int main(void)
{
    Image *img = cyplot(mpg, aes("displ", "hwy", .colour = "class"))
                     ->geom_point()
                     ->geom_smooth(.method = "lm")
                     ->labs(.title = "Fuel economy")
                     ->theme_bw()
                     ->render(800, 600);
    if (!img) {
        fprintf(stderr, "%s\n", cyplot_last_error());
        return 1;
    }
    image_save_png(img, "plot.png");
    image_free(img);
    return 0;
}
```

- `cyplot(data, mapping)` starts a plot, like `ggplot(data, aes(...))`.
- Each `->method(...)` adds to it, like `+` in ggplot2. Methods are function
  pointers that act on the current plot, so you never pass `self`.
- `render()`, `save_png()`, `save_svg()`, `save_pdf()` and `ggsave()` end
  the chain.

## 2. Arguments, NA and defaults

Optional arguments are designated initializers. Leave one out to get
ggplot2's default:

```c
->geom_point(.size = 3, .alpha = 0.5, .colour = "steelblue")
```

- **Positional arguments.** Some arguments may come first without a name:
  `aes("wt", "mpg")` (x, y), `geom_point(aes(...), data)` (mapping, data),
  `facet_wrap("~ class")`, `coord_polar()`'s arguments are all named.
- **`CY_NA`.** NaN means "not given" for numbers, so `.hjust = 0` is a real
  value, different from leaving `.hjust` out.
- **Vectors.** `cy_c(1, 2, 3)` is R's `c(1, 2, 3)` for numbers (a
  `CyDoubles`); `cy_s("a", "b")` is `c("a", "b")` for strings (a
  `CyStrings`). They live as long as the enclosing statement, which is
  long enough: cyplot copies what it keeps.
- **Fixed-size pairs.** Limits and positions take C arrays:
  `.xlim = { 2, 4 }`, `.bounds = { 0, INFINITY }`.
- **`CY_NO_BREAKS`, `CY_NO_LABELS`.** R's `breaks = NULL` and
  `labels = NULL`: no breaks or labels at all.
- **Short and long names.** Every short name (`geom_point`, `Image`,
  `labs`) has a `cy_`-prefixed form. Define `CYPLOT_NO_SHORT_NAMES` before
  including the header to get only the long ones (for example if `labs`
  clashes with C's `labs()`).

## 3. Objects, ownership and errors

**The current object.** Plots and data frames are fluent objects. Creating
one makes it the current object of its type (per thread); each method acts
on it. `$(p)` (or `cy_bind(p)`) makes a stored object current again so a
chain can continue on it.

**Ownership.** An object made in a chain belongs to that chain and is freed
when the chain ends (by `render()` and friends, or when a plot takes a data
frame). To keep one, end the chain with `->$$` (or `->keep()`) and free it
yourself:

```c
Plot *p = cyplot(mtcars, aes("wt", "mpg"))->geom_point()->$$;
Image *a = $(p)->render(400, 300);         /* p is kept: still usable */
Image *b = $(p)->theme_bw()->render(400, 300);
cyplot_free(p);
image_free(a);
image_free(b);
```

- `cyplot_free(Plot *)`, `df_free(DataFrame *)` free kept objects (and are
  fine on objects that were never kept).
- A plot keeps a reference to every data frame it uses, so you may free your
  own data frame right after building the plot.
- `$`, `$$`: '$' in identifiers works in gcc, clang and MSVC. Define
  `CYPLOT_NO_DOLLAR` and use `cy_bind()` / `->keep()` if you prefer.

**Errors.** A failing method marks its object as failed and records a
message; later methods do nothing, and `render()` returns NULL (the
`save_*()` functions return -1).

Messages name the call and the argument, as ggplot2's do:
`scale_x_continuous(.transform): unknown transform "log2"`. Errors found
while rendering also name the layer:
`Plot: layer 1 (geom_histogram): stat_bin(.bins): bins must be at least 1`.

| Function | Meaning |
|---|---|
| `cyplot_last_error()` | The first error message of this thread, or `""`. |
| `cyplot_clear_error()` | Clears it. |
| `cyplot_failed(obj)` | 1 if a plot or data frame has failed. |
| `cyplot_version()`, `CYPLOT_VERSION_STRING` | The library version. |

**Threads.** The current object and the error message are per thread, and
cyplot keeps no other global mutable state, so separate plots can be built
and rendered on separate threads at once.

- A kept data frame can be shared by plots on several threads (its
  reference count changes atomically); nothing changes it while plots read
  it.
- Run the methods of one object (a chain, `$(obj)`) on one thread at a
  time: chains are not locked.
- A render may use threads of its own (`->threads(n)`); its output is the
  same for every count.

The test suite renders plots from eight threads at once, with a shared
data frame, and runs under ThreadSanitizer in CI.

## 4. Data frames

```c
DataFrame *df = df_new()
                    ->col_d("x", (double[]){ 1, 2, 3 }, 3)
                    ->col_s("group", (const char *[]){ "a", "b", NULL }, 3) /* NULL = NA */
                    ->col_f("size", (const char *[]){ "S", "L", "M" }, 3,
                            .levels = (const char *[]){ "S", "M", "L" }, .nlevels = 3)
                    ->col_date("day", (const char *[]){ "2024-01-01", "2024-01-02", "2024-01-03" }, 3)
                    ->$$;
/* ... */
df_free(df);
```

| Method | Column |
|---|---|
| `col_d(name, values, n)` | Numbers (doubles); NaN is NA. |
| `col_i(name, values, n)` | Numbers from ints; `CY_NA_INT` is NA. |
| `col_s(name, values, n)` | Strings (copied); NULL is NA. |
| `col_f(name, values, n, .levels, .nlevels)` | A factor; levels default to the sorted unique values. |
| `col_date(name, values, n)` | Dates from `"YYYY-MM-DD"` strings (stored as days since 1970-01-01). |
| `col_datetime(name, values, n)` | Date-times from `"YYYY-MM-DD HH:MM:SS"` (seconds since 1970-01-01, UTC). |
| `rownames(names, n)` | Row names. |

A column with an existing name replaces it; all columns have the same length.

**Reading CSV.** `read_csv("file.csv")` (also `df_from_csv`) reads like R's
`read.csv()`: `.text` for CSV in memory, `.sep`, `.no_header`, `.na` (extra
NA strings, NULL-terminated), `.strings_as_factors`. Columns where every
value parses as a number are numeric, ISO dates become date columns, the
rest are strings. On error the data frame is failed, never NULL.

**Datasets.** `mtcars`, `iris`, `mpg` and `economics` give fresh copies of R's
and ggplot2's datasets.

**Reading columns.** `cy_df_nrow`, `cy_df_ncol`, `cy_df_find` (index or -1),
`cy_df_name`, `cy_df_type` (`CY_COL_NUM`, `CY_COL_STR`, `CY_COL_FACTOR`,
`CY_COL_DATE`, `CY_COL_DATETIME`), `cy_df_num`, `cy_df_str`, `cy_df_codes`,
`cy_df_nlevels`, `cy_df_level`, `cy_df_rowname`, `cy_is_na`.

## 5. Plots and aesthetics

`cyplot(data, mapping)`: both optional, both positional. Layers without data
of their own use the plot's.

`aes(x, y, ...)` maps aesthetics to data. Each value is a column name or an
[expression](#6-expressions-in-aes):

| Aesthetics | |
|---|---|
| Position | `x`, `y`, `xmin`, `xmax`, `ymin`, `ymax`, `xend`, `yend`, `xintercept`, `yintercept`, `intercept`, `slope`, `lower`, `middle`, `upper`, `z` |
| Appearance | `colour` (or `color`), `fill`, `size`, `shape`, `alpha`, `linetype`, `linewidth`, `label` |
| Grouping and weights | `group`, `subgroup` (`geom_polygon`'s holes), `weight` |

A column name is used as written, even if it is not valid R syntax
(`"my col"`); in expressions such names need backticks.

## 6. Expressions in aes()

Any aesthetic that is not a column name is evaluated as a small subset of R:

<!-- example: expr -->
```c
aes("displ * 2", "log(hwy)", .colour = "hwy > 25")
aes("cut_width(displ, 1)", "hwy/cty")
aes("hwy", .y = "after_stat(count / max(count))")
aes(.colour = "'fixed label'")      /* a string literal: one constant level */
```

- **Values:** numbers, strings (`"..."` or `'...'`), `TRUE`, `FALSE`, `NA`,
  `Inf`, `NaN`, `NULL`, `pi`, column names (`` `odd name` `` in backticks).
- **Operators**, with R's precedence: `^`, unary `-` and `+`, `%%`, `%/%`,
  `*`, `/`, `+`, `-`, comparisons (`==`, `!=`, `<`, `>`, `<=`, `>=`), `!`,
  `&`, `|`, `&&`, `||` (element-wise in cyplot).
- **Functions:** `log(x, base)`, `log10`, `log2`, `log1p`, `exp`, `expm1`,
  `sqrt`, `abs`, `floor`, `ceiling`, `trunc`, `round(x, digits)`, `sin`,
  `cos`, `tan`, `factor(x, levels, labels)`, `as.factor`, `cut_width(x,
  width, center, boundary, closed)`, `as.numeric`, `as.character`,
  `is.na`, `ifelse(test, yes, no)`, `paste(..., sep)`, `paste0`, `c(...)`,
  `min`, `max`, `sum`, `mean` (with `na.rm`), `seq_along`. Arguments match
  by name, then by position, as in R.
- **Results.** Numbers give continuous scales (a date plus a number stays a
  date). Strings, factors and logicals give discrete scales (logicals as
  `FALSE` / `TRUE`).
- **`after_stat()`** evaluates on the variables a stat computes:
  `after_stat(density)`, `after_stat(count / sum(count))`, also written
  around it (`100 * after_stat(prop)`) or as `..count..`.
- **`after_scale()`** supports `after_scale(fill)` and
  `after_scale(alpha(colour, 0.4))`.
- **Default titles** follow ggplot2: `displ*2` is titled `displ * 2`;
  `after_stat(count)` is titled `count`; a constant is titled by its
  aesthetic.

## 7. Layers: geoms

Every geom takes the layer arguments below; geom-specific arguments follow
in the table.

**Common layer arguments**

| Argument | Meaning |
|---|---|
| `mapping`, `data` | Positional: the layer's `aes()` and data frame (default: the plot's). |
| `.inherit_aes` | 0: do not combine with the plot's mapping (default 1). |
| `.stat`, `.position` | Override the geom's stat (by name) or position (see [section 8](#8-stats-and-positions)). |
| `.show_legend` | 1 always, 0 never (default: when the layer maps a legend's aesthetic). |
| `.colour`, `.fill`, `.size`, `.alpha`, `.shape`, `.linetype`, `.linewidth`, `.stroke` | Constant aesthetics. Colours are R colour names, `"#RRGGBB"`, `"#RRGGBBAA"` or `"NA"`; linetypes are `"solid"`, `"dashed"`, `"dotted"`, `"dotdash"`, `"longdash"`, `"twodash"`, `"blank"` or hex dash patterns like `"44"`; shapes are R's 0-25. |
| `.orientation` | `"x"` or `"y"` (horizontal); detected from the data by default. |
| `.na_rm` | Remove missing values silently. |

**Geoms**

| Geom | Default stat | Required | Specific arguments |
|---|---|---|---|
| `geom_point` | identity | x, y | |
| `geom_jitter` | identity (position jitter) | x, y | `.width`, `.height` |
| `geom_line`, `geom_path`, `geom_step` | identity | x, y | `.arrow`, `.arrow_fill` ([arrows](#arrows)); `geom_step`: `.direction` (`"hv"`, `"vh"`, `"mid"`) |
| `geom_col` | identity | x, y | `.width` |
| `geom_bar` | count | x or y | `.width` |
| `geom_histogram`, `geom_freqpoly` | bin | x or y | `.bins`, `.binwidth`, `.boundary`, `.center`, `.closed`, `.pad` |
| `geom_area` | align | x, y | `.outline_type` |
| `geom_ribbon` | identity | x, ymin, ymax | `.outline_type` (`"both"`, `"upper"`, `"lower"`, `"full"`) |
| `geom_density` | density | x or y | `.bw`, `.bw_rule`, `.adjust`, `.kernel`, `.n`, `.trim`, `.bounds` |
| `geom_violin` | ydensity | x, y | `.scale` (`"area"`, `"count"`, `"width"`), `.trim`, `.bounds`, `.quantiles`, `.quantile_linetype`, `.quantile_colour`, `.quantile_linewidth`; `.draw_quantiles` is deprecated (use `.quantiles` with `.quantile_linetype = "solid"`) |
| `geom_boxplot` | boxplot | x, y | `.coef`, `.notch`, `.notchwidth`, `.varwidth`, `.outliers`, `.outlier_colour` / `_fill` / `_shape` / `_size` / `_stroke` / `_alpha`, `.staplewidth`, part styles `.whisker_` / `.staple_` / `.median_` / `.box_` + `colour`, `linetype`, `linewidth`, `.fatten` |
| `geom_smooth` | smooth | x, y | `.method` (`"lm"`, `"loess"`), `.formula` (`"y ~ x"`, `"y ~ poly(x, k)"`), `.se`, `.level`, `.span`, `.fullrange`, `.n` |
| `geom_errorbar`, `geom_linerange` | identity | x, ymin, ymax | `.width` (errorbar) |
| `geom_pointrange`, `geom_crossbar` | identity | x, y, ymin, ymax | `.fatten` |
| `geom_segment` | identity | x, y, xend, yend | `.arrow`, `.arrow_fill` ([arrows](#arrows)) |
| `geom_rect` | identity | xmin, xmax, ymin, ymax | |
| `geom_polygon` | identity | x, y | `.rule` (`"evenodd"`, `"winding"`): how the rings of a `subgroup` path fill. One polygon per group, drawn in data order; with `subgroup`, the group's subgroups are the rings of one path, so an inner ring cuts a hole. An NA position splits a polygon; with `subgroup`, NA rows are left out (ggplot2 stops with an error) |
| `geom_surface` | identity | x, y, z | A surface from gridded data (one row per grid point): quads between neighbouring points, for `coord_3d()`. A cell's fill is the mean of its corners' (map fill to z for a height colouring); `.colour` and `.linewidth` draw the wireframe, `.fill = "NA"` leaves it alone. A missing point leaves a hole. Defaults: white with ink edges, as `persp()`. Without `coord_3d()`, the cells draw as a flat map. |
| `geom_tile` | identity | x, y | `.width`, `.height` |
| `geom_raster` | identity | x, y | (cells as one image; Cartesian coordinates only) |
| `geom_text` | identity | x, y, label | `.hjust`, `.vjust`, `.angle`, `.lineheight`, `.fontface`, `.nudge_x`, `.nudge_y` |
| `geom_label` | identity | x, y, label | as `geom_text`, plus `.label_padding`, `.label_r`, `.linewidth` (the border), `.border_colour`, `.text_colour`; `.label_size` is deprecated (use `.linewidth`) |
| `geom_hline`, `geom_vline` | identity | yintercept / xintercept (or `.yintercept` / `.xintercept`) | |
| `geom_abline` | identity | | `.intercept`, `.slope` (default 0 and 1) |
| `geom_rug` | identity | x and/or y | `.sides` (any of `"trbl"`) |
| `geom_contour` | contour | x, y, z | `.bins`, `.binwidth`, `.breaks` |
| `geom_density_2d` | density_2d | x, y | `.h`, `.adjust`, `.n`, `.contour`, `.contour_var` |
| `geom_bin_2d` | bin_2d | x, y | `.bins`, `.binwidth` |
| `geom_hex` | binhex | x, y | `.bins`, `.binwidth` |

Default colours come from the theme's `ink`, `paper` and `accent`
([section 14](#14-themes)), as in ggplot2 4.0: points and lines in the ink,
bars a 35% mix, boxplots and violins outlined in a 20% mix and filled with
paper, smooths and contours in the accent.

### Arrows

`arrow(.angle, .length, .ends, .type, .units)` is grid's `arrow()`, for
`geom_segment`, `geom_path`, `geom_line`, `geom_step` and
`annotate("segment")`:

| Field | Meaning |
|---|---|
| `.angle` | half the head's opening, in degrees (30) |
| `.length` | the length of the head's sides (0.25) |
| `.units` | of the length: `"inches"` (the default), `"cm"`, `"mm"`, `"pt"` |
| `.ends` | `"last"` (the default), `"first"`, `"both"` |
| `.type` | `"open"` (the default), or `"closed"`: a triangle filled with `.arrow_fill` (default: the line's colour) |

<!-- example: cyplot(mpg, aes("displ", "hwy", .xend = "displ + 0.5", .yend = "hwy")) -->
```c
->geom_segment(.arrow = arrow(.type = "closed"), .arrow_fill = "orange")
->geom_path(.arrow = arrow(.length = 0.4, .units = "cm", .ends = "both"))
```

The fields can also be given in order, as `arrow(angle, length, ends,
type)` in R: `arrow(20, 0.1)`. Heads are drawn with the line's colour,
width and line type, and the legend keys show them. A path whose colour
varies along it (one segment per row) gets heads only at its two ends, as
in ggplot2.

## 8. Stats and positions

**Stats** (by name in `.stat`): `identity`, `count`, `bin`, `density`,
`ydensity`, `boxplot`, `smooth`, `align`, `contour`, `density_2d`, `bin_2d`,
`binhex`. Their computed variables (`count`, `density`, `ncount`, `scaled`,
`prop`, `level`, ...) are available to `after_stat()`.

**Positions** (in `.position`, by name or with arguments):

| Position | Arguments |
|---|---|
| `"identity"`, `position_identity()` | |
| `"stack"`, `position_stack()` | `.vjust`, `.reverse` |
| `"fill"`, `position_fill()` | `.vjust`, `.reverse` |
| `"dodge"`, `position_dodge(width)` | `.preserve` (`"total"`, `"single"`), `.reverse` |
| `"dodge2"`, `position_dodge2(width)` | `.preserve`, `.padding`, `.reverse` |
| `"jitter"`, `position_jitter(width, height)` | `.seed` (cyplot uses seed 1 when none is given; offsets match R's `runif()` for a seed) |
| `"nudge"`, `position_nudge()` | `.x`, `.y` |

## 9. Annotations

`annotate(geom, ...)` adds a layer from values instead of data, not
inheriting the plot mapping and not shown in legends:

```c
->annotate("rect", .xmin = 3, .xmax = 4.2, .ymin = -INFINITY, .ymax = INFINITY, .fill = "blue", .alpha = 0.2)
->annotate("text", .x = 4, .y = 25, .label = "Note")
->annotate("point", .xs = cy_c(2, 4), .ys = cy_c(20, 30), .size = 4)
```

- Positions: `.x`, `.y`, `.xmin`, `.xmax`, `.ymin`, `.ymax`, `.xend`,
  `.yend` (one value), or `.xs`, `.ys`, ... (`cy_c()` vectors); labels:
  `.label` or `.labels = cy_s(...)`. Length-1 values recycle.
- Constants: `.colour`, `.fill`, `.alpha`, `.size`, `.linewidth`,
  `.linetype`, `.shape`, `.stroke`, `.hjust`, `.vjust`, `.angle`,
  `.lineheight`, `.fontface`, `.label_padding`, `.label_r` (`.label_size`
  is deprecated: `.linewidth` sets a label's border).
- Infinite positions sit on the panel edges.

## 10. Scales

**Continuous positions.** `scale_x_continuous()` and `scale_y_continuous()`,
plus the shortcuts `scale_x_log10()`, `scale_y_log10()`, `scale_x_sqrt()`,
`scale_y_sqrt()`, `scale_x_reverse()`, `scale_y_reverse()`:

| Argument | Meaning |
|---|---|
| `.name` | Axis title (wins over `labs()`). |
| `.transform` | `"identity"`, `"log10"`, `"sqrt"`, `"reverse"`; applied before stats. `.trans` is its deprecated name. |
| `.limits = { lo, hi }` | Data outside becomes NA (`CY_NA` ends follow the data). |
| `.breaks = cy_c(...)`, `.labels = cy_s(...)` | Breaks in data units and their labels. |
| `.label_fn` | A label formatter: `label_number()`, `label_comma()`, `label_percent()`, `label_dollar()`, `label_scientific()`, with `.accuracy`, `.scale`, `.prefix`, `.suffix`, `.big_mark`, `.decimal_mark` (`.digits` for scientific). |
| `.expand` | `expansion(.mult = { lo, hi }, .add = { lo, hi })`; `expansion()` for none. |
| `.sec_axis` | A secondary axis: `sec_axis()` or `dup_axis()` (below). |

**Secondary axes.** `.sec_axis = sec_axis(transform, .name, .breaks,
.labels, .label_fn)` adds an axis on the top (x) or the right (y) that shows
the primary values through `transform`, R's one-sided formula of `.` as a
string. `dup_axis()` copies the primary axis: its title, breaks and labels,
unless given.

```c
->scale_y_continuous(.sec_axis = sec_axis("~ . * 1.8 + 32", .name = "Fahrenheit"))
->scale_y_continuous(.sec_axis = sec_axis("~ 235.21 / .", .name = "L/100km"))
->scale_x_continuous(.sec_axis = dup_axis())
```

- The transformation is any [expression](#6-expressions-in-aes) of `.`
  (`.x` works too), and must be monotonic over the axis.
- As in ggplot2, the breaks are computed on the secondary range with the
  primary's transform (log breaks under `scale_y_log10()`), then placed by
  interpolation. `.breaks` are in secondary units. `sec_axis()` has no
  title unless `.name` is given.
- With facets, the top axis goes on the top panels and the right axis on
  the right ones (on every panel with free scales); `facet_grid`'s strips
  sit between the panels and these axes.
- The top and right axes use `axis_text_x`, `axis_text_y`, `axis_title_x`
  and `axis_title_y` mirrored, as ggplot2's themes define
  `axis.text.x.top` and the others; they cannot be styled on their own.
- Not supported: discrete and date scales, `coord_trans()` and the polar
  coordinates (the secondary axis is then not drawn).

**The z position.** `scale_z_continuous()` takes the arguments of
`scale_y_continuous()` (no `.sec_axis`), for the z axis of 3D plots;
`zlim(lo, hi)` sets its limits and `labs(.z = ...)` its title. Without 3D
coordinates, `z` is only the height that `geom_contour` reads.

**Discrete positions.** `scale_x_discrete()`, `scale_y_discrete()`:
`.limits` (levels shown, in order), `.breaks`, `.labels`, `.name`.

**Dates.** `scale_x_date()`, `scale_y_date()`, `scale_x_datetime()`,
`scale_y_datetime()`: `.date_breaks` and `.date_minor_breaks` (`"10 years"`,
`"3 months"`, `"6 hours"`, ...), `.date_labels` (strftime: `%Y %y %m %d %e
%b %B %a %A %j %H %I %p %M %S %F %T`), `.breaks` and `.limits` as ISO strings,
`.labels`. Date columns get these scales automatically.

**Colour and other appearance scales.** Each comes in `colour` (also
`color`) and `fill` versions; manual and identity scales also exist for
`size`, `shape`, `linetype`, `alpha` and `linewidth`. All take `.name`,
`.limits`, `.breaks`, `.labels`, `.na_value` and `.guide` (`"legend"`,
`"none"`, `"colourbar"`).

| Scale | Arguments |
|---|---|
| `scale_colour_manual`, `scale_fill_manual`, `scale_size_manual`, `scale_shape_manual`, `scale_linetype_manual`, `scale_alpha_manual`, `scale_linewidth_manual` | `.values = cy_s(...)` (in level order) |
| `scale_colour_identity`, `scale_fill_identity`, `scale_size_identity`, `scale_shape_identity`, `scale_linetype_identity`, `scale_alpha_identity`, `scale_linewidth_identity` | the data are the values; no legend unless `.guide = "legend"` |
| `scale_colour_gradient`, `scale_fill_gradient` | `.low`, `.high` |
| `scale_colour_gradient2`, `scale_fill_gradient2` | `.low`, `.mid`, `.high`, `.midpoint` (default 0) |
| `scale_colour_gradientn`, `scale_fill_gradientn` | `.colours = cy_s(...)`, `.values = cy_c(...)` |
| `scale_colour_continuous`, `scale_fill_continuous` | the default gradient |
| `scale_colour_brewer`, `scale_fill_brewer` | `.palette` (`"Set2"`, `"Blues"`, ...), `.type`, `.direction` |
| `scale_colour_distiller`, `scale_fill_distiller` | ColorBrewer palettes for continuous data |
| `scale_colour_fermenter`, `scale_fill_fermenter` | ColorBrewer palettes for binned data |
| `scale_colour_viridis_d`, `scale_fill_viridis_d` | `.option` (`"viridis"`, `"magma"`, `"inferno"`, `"plasma"`, `"cividis"`, `"rocket"`, `"mako"`, `"turbo"`), `.begin`, `.end`, `.direction`, `.alpha` |
| `scale_colour_viridis_c`, `scale_fill_viridis_c`, `scale_colour_viridis_b`, `scale_fill_viridis_b` | continuous and binned viridis, same arguments |

Every `colour` scale has a `color` spelling: `scale_color_manual`,
`scale_color_identity`, `scale_color_gradient`, `scale_color_gradient2`,
`scale_color_gradientn`, `scale_color_continuous`, `scale_color_brewer`,
`scale_color_distiller`, `scale_color_fermenter`, `scale_color_viridis_d`,
`scale_color_viridis_c`, `scale_color_viridis_b`.

## 11. Coordinate systems

| Coordinates | Arguments |
|---|---|
| `coord_cartesian()` | `.xlim`, `.ylim` (zoom without dropping data), `.expand` |
| `coord_flip()` | as `coord_cartesian`; x drawn vertically |
| `coord_fixed(.ratio = 1)`, `coord_equal()` | y units per x unit on screen |
| `coord_transform()` | `.x`, `.y`: `"log10"`, `"sqrt"`, `"reverse"`; positions transformed after stats, straight lines bend. `coord_trans()` is its deprecated name |
| `coord_polar()` | `.theta` (`"x"` or `"y"`), `.start` (radians from 12 o'clock), `.direction` (1 clockwise, -1) |
| `coord_radial()` | `.theta`, `.start`, `.end` (partial arcs), `.inner_radius` (0-1, a donut), `.expand`, `.reverse` (`"none"`, `"theta"`, `"r"`, `"thetar"`), `.r_axis_inside`, `.thetalim`, `.rlim` |
| `coord_3d()` | A 3D view of x, y and z (`aes(.z = ...)`), projected as R's `persp()` does: `.theta`, `.phi` (degrees; 0, 15), `.r` (eye distance, sqrt(3)), `.d` (perspective strength, 1), `.scale` (1: each axis fills the box; 0: proportions kept), `.expand` (z, 1); `.shade`, `.ltheta`, `.lphi` shade surfaces; `.box`, `.axes`. The box spans the data, unexpanded. The three walls behind the data are filled with `panel.background` (outlined with `panel.border`) and gridded at the breaks; the front edges are dotted. The x and y axes run along the front edges of the floor, z up a side edge (the one where its labels clear the others); they use `axis.text`, `axis.title`, `axis.ticks` and `axis.line`, and tick labels that would overlap are left out. Layers are drawn far to near (the painter's algorithm), the same in PNG, SVG and PDF; geoms without a 3D form are an error. `geom_point` draws a 3D scatter (marks keep their size; colour, size, shape and alpha legends as in 2D). `geom_path` and `geom_line` draw one segment per step at its own depth, with round ends (a dash pattern restarts at each step; arrows are not drawn in 3D). `geom_surface` draws surfaces as depth-sorted quads. With `.shade`, surfaces are lit as `persp()` lights them: a cell's fill is multiplied by `((1 + d) / 2)^shade`, `d` the cosine between its normal and the light from `.ltheta`, `.lphi` (checked against the colours R draws). Facets give each panel its own view (with free scales, its own box); legends, titles, tags and themes work as in 2D. |

### 3D plots

ggplot2 has no 3D. `coord_3d()` adds static 3D views, projected as R's
`persp()` projects them (its matrices and `trans3d()` projections are
checked against R). Map z with `aes(.z = ...)`:

```c
->geom_point()->coord_3d(.theta = 30, .phi = 20)
->coord_3d(.theta = -40, .phi = 25, .scale = 0, .expand = 0.5)
```

- **Geoms:** `geom_point` (a 3D scatter), `geom_path` and `geom_line`, and
  `geom_surface` (gridded x, y, z as quads: filled, e.g. `.fill = "z"`,
  shaded with `.shade`, or a wireframe with `.fill = "NA"`). Other geoms
  under `coord_3d()` are an error.
- **Drawing:** every point, line segment and surface cell is drawn far to
  near (the painter's algorithm), the same in PNG, SVG and PDF.
  Intersecting surfaces can overlap wrongly where they cross, as in
  `persp()`.
- **The box:** the three walls behind the data use `panel.background`,
  `panel.border` and `panel.grid.major`; the front edges are dotted. The
  box spans the data, unexpanded.
- **Axes** follow the visible edges and use `axis.text`, `axis.title`,
  `axis.ticks` and `axis.line`; the z axis is set with
  `scale_z_continuous()`, `zlim()` and `labs(.z)`.
- **Shading** (`.shade`, `.ltheta`, `.lphi`) multiplies a surface cell's
  fill by `((1 + d) / 2)^shade`, as `persp()` does; its colours are
  checked against R's.
- **Facets, legends, titles and themes** work as in 2D; each facet panel
  gets its own view.

See the [gallery](gallery/README.md#3d-plots-beyond-ggplot2) for examples.

## 12. Facets

- `facet_wrap("~ class", .nrow, .ncol, .scales)`: one panel per value,
  wrapped. `facet_wrap("class")` also works.
- `facet_grid("drv ~ cyl", .scales)`: rows by `drv`, columns by `cyl`;
  `". ~ cyl"` for columns only.
- `.scales`: `"fixed"` (default), `"free"`, `"free_x"`, `"free_y"`.
- Facet variables may be [expressions](#6-expressions-in-aes)
  (`"~ cyl > 4"`), and `+` combines several (`"~ cyl + drv"`).
- `.labeller`: the strip labels, as ggplot2's labellers.

| Labeller | Strip label |
|---|---|
| `label_value()` | the value (the default) |
| `label_both()` | `"cyl: 4"`; `.sep` replaces `": "` |
| `label_context()` | `label_value()` for one variable, `label_both()` for several |
| `label_wrap_gen(width)` | the value wrapped into lines shorter than `width` characters |
| `as_labeller(cy_s("f", "Front", "r", "Rear"))` | a lookup table, value then label. Values not in it are labelled `NA`, as in ggplot2 |
| `labeller(...)` | a labeller per variable or margin (below) |

Every labeller takes `.multi_line`: with several variables, `1` (the
default) stacks one strip per variable, `0` joins them on one strip with
`", "`.

`labeller()` labels each variable on its own:
- `.vars = { { "cyl", &label_both() }, { "drv", &as_labeller(...) } }`
  gives some variables their own labeller (up to four);
- `.rows = &label_both()` or `.cols = ...` label all the row or column
  variables of `facet_grid` (in `facet_wrap`, either applies);
- `.fn = "label_both"` is the labeller for the rest, ggplot2's `.default`
  (`label_value` when not set);
- a lookup inside `labeller()` keeps the values it does not list.

```c
->facet_wrap("~ year + drv", .labeller = label_both())
->facet_grid("drv ~ cyl", .labeller = labeller(.rows = &label_both(),
             .vars = { { "cyl", &as_labeller(cy_s("4", "four", "8", "eight")) } }))
```

`label_parsed` and `label_bquote` (plotmath) are not available.

## 13. Labels and guides

**Labels.** `labs(.title, .subtitle, .caption, .tag, .x, .y, .z, .colour,
.fill, .size, .shape, .alpha, .linetype, .linewidth)`; `xlab("...")`,
`ylab("...")`, `ggtitle("title", "subtitle")`. An empty string removes a
title.

**Tags.** `labs(.tag = "A")` labels a plot for a figure with several
panels, as ggplot2 does. The `plot_tag` theme element styles it (by default
1.2 times the base size, centred). Where it goes:
- `theme(.plot_tag_position = ...)`: `"topleft"` (the default), `"top"`,
  `"topright"`, `"left"`, `"right"`, `"bottomleft"`, `"bottom"`,
  `"bottomright"`;
- `theme(.plot_tag_location = ...)`: `"margin"` (the default) gives the
  tag its own row or column inside the plot margin; `"plot"` puts it over
  the plot, and `"panel"` over the panel area, without moving anything;
- `theme(.plot_tag_position_xy = { x, y })`: a point in npc (ggplot2's
  numeric `plot.tag.position`), over the plot unless
  `.plot_tag_location = "panel"`.

**Axis guides.** `guides(.x = guide_axis(...), .y = ...)` with
`guide_axis(.angle, .n_dodge, .check_overlap)`.

**Legend guides.** `guides(.colour = ..., .fill = ..., .size = ..., .shape =
..., .alpha = ..., .linetype = ..., .linewidth = ...)` with:

| Guide | Arguments |
|---|---|
| `guide_legend()` | `.title`, `.nrow`, `.ncol`, `.reverse`, `.order`; on a continuous colour it shows keys instead of a bar. Keys fill columns first; `theme(.legend_byrow = 1)` fills rows first |
| `guide_colourbar()` (`guide_colorbar`) | `.title`, `.reverse`, `.order` |
| `guide_coloursteps()` (`guide_colorsteps`) | `.title`, `.reverse`, `.order` (binned scales) |
| `guide_none()` | no legend for that aesthetic |

`guides()` wins over a scale's `.guide`. Horizontal legends (top or bottom)
put five keys per row by default. Legends with the same title and labels
merge, and a layer draws a key only for the values present in its data, as
in ggplot2 3.5 and later.

## 14. Themes

**Complete themes.** `theme_grey()` (also `theme_gray()`, the default),
`theme_bw()`, `theme_minimal()`, `theme_classic()`, `theme_light()`,
`theme_dark()`, `theme_void()`. Arguments: `.base_size` (11, positional),
`.base_line_size`, `.base_rect_size`, and ggplot2 4.0's colours:

- `.ink` (default `"black"`): text, lines and the colour geoms draw with;
- `.paper` (default `"white"`): backgrounds;
- `.accent` (default `"#3366FF"`): smooths and contours.

Theme element colours are mixtures of ink and paper, so
`theme_grey(.ink = "white", .paper = "grey15")` gives a dark theme with
matching greys and geom defaults.

**theme().** Modifies elements of the current theme, merging into them:

```c
->theme(.axis_text_x = element_text(.angle = 45, .hjust = 1),
        .panel_grid_minor = element_blank(),
        .legend_position = "bottom")
```

- **Element constructors:** `element_text(.size, .colour, .face, .hjust,
  .vjust, .angle, .lineheight, .margin = { t, r, b, l })`,
  `element_line(.colour, .linewidth, .linetype, .lineend)`,
  `element_rect(.fill, .colour, .linewidth, .linetype)`,
  `element_blank()`. `rel(x)` gives a size relative to the parent element.
- **Elements:** `line`, `rect`, `text`, `title`, `axis_line` (`_x`, `_y`),
  `axis_text` (`_x`, `_y`), `axis_ticks` (`_x`, `_y`), `axis_title` (`_x`,
  `_y`), `legend_background`, `legend_key`, `legend_text`, `legend_title`,
  `panel_background`, `panel_border`, `panel_grid` (`_major`, `_minor`, and
  `_x` / `_y` of each), `plot_background`, `plot_title`, `plot_subtitle`,
  `plot_caption`, `plot_tag`, `strip_background`, `strip_text` (`_x`, `_y`).
- **Settings:** `.legend_position` (`"right"`, `"left"`, `"top"`,
  `"bottom"`, `"none"`, `"inside"`), `.legend_position_inside = { x, y }`,
  `.legend_direction`, `.legend_byrow = 1` (legend keys fill rows first),
  `.plot_title_position` and
  `.plot_caption_position` (`"panel"` or `"plot"`), `.plot_tag_position`,
  `.plot_tag_location` and `.plot_tag_position_xy` (see
  [Tags](#13-labels-and-guides)), `.legend_key_size`,
  `.legend_spacing`, `.legend_box_spacing`, `.axis_ticks_length` (points),
  `.plot_margin` and `.legend_margin` (`{ t, r, b, l }` in points).

## 15. Output: images, PNG, SVG, PDF

| Method | Result |
|---|---|
| `->render(width, height)` | An `Image *` of that many pixels at 96 dpi, or NULL on error. |
| `->render_dpi(width, height, dpi)` | The same at another dpi (text, points and lines scale with it). |
| `->save_png(path, width, height)` | A PNG file; 0 on success. |
| `->render_svg(width, height, .dpi, .text_as_paths)` | The plot as an SVG 1.1 string; free it with `cy_string_free()`. |
| `->save_svg(path, width, height, .dpi, .text_as_paths)` | An SVG file. |
| `->save_pdf(path, width, height, .dpi)` | A one-page PDF 1.4 file (the page is the pixel size at dpi, in points). |
| `->ggsave(filename, width, height, .units, .dpi, .device, .text_as_paths, .compression)` | A PNG, SVG or PDF at a physical size (see below). |
| `->threads(n)` | Threads that render this plot: 0 (the default) is one per processor, 1 the calling thread only. The output is identical for every count. Each render starts its threads when it first needs them and stops them when done. |

**ggsave()** follows ggplot2: the format comes from the file extension
(`.png`, `.svg`, `.pdf`, or `.device`), `.units` is `"in"` (default),
`"cm"`, `"mm"` or `"px"`, and `.dpi` is 300 by default. Text and line
sizes are in points, so a figure looks the same at any dpi: a PNG gets
`width × dpi` pixels (and records its dpi), a PDF page or SVG document gets
the physical size.

All three formats draw from the same recorded drawing, so they share the
layout exactly. SVG and PDF keep text as text in Liberation Sans (embedded
in PDF as a subset, so it is selectable and searchable); SVG can write glyph
outlines instead with `.text_as_paths = 1`. `.compression` sets the PNG's
zlib level: 0 stores, 1 is the fastest, 9 the smallest, and the default
(-1) is 6.

**Images.** `Image` is RGBA8, sRGB, straight alpha, `stride` bytes per row.

| Function | Meaning |
|---|---|
| `image_new(w, h)`, `image_free(img)` | Create (transparent) or free an image. |
| `image_save_png(img, path)`, `cy_image_save_png_dpi(img, path, dpi)`, `cy_image_save_png_level(img, path, dpi, level)` | Write a PNG (with a resolution; at a zlib level 0..9, -1 for the default 6). |
| `image_convert(img, format)` | Another pixel layout: `CY_FMT_BGRA`, `CY_FMT_ARGB`, `CY_FMT_ABGR`, combined with `CY_PREMULTIPLIED` (for Cairo, Win32 DIBs, ...). SDL3 `SDL_PIXELFORMAT_RGBA32` and OpenGL `GL_RGBA` take the native layout. |

## 16. Differences from ggplot2

cyplot follows ggplot2 4.0 and checks its output against R, but some things
differ:

- **Expressions** are a subset of R: no user functions, no `stage()`, and
  `&&` / `||` work element-wise.
- **Fonts:** Liberation Sans only (metric-compatible with Arial and
  Helvetica). There is no `family` argument.
- **Time zones:** date-times are UTC.
- **Random numbers:** `position_jitter()` without a seed uses seed 1, so
  plots are reproducible (ggplot2 picks a random seed).
- **`coord_radial()`:** an outside r axis is drawn on the left only (never at
  the bottom); `rotate.angle` and secondary axes are not supported.
- **Weighted violin quantiles** use the unweighted data.
- **Not implemented yet:** `stage()`; secondary axes on discrete and date
  scales.
