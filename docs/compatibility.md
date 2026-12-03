# Compatibility policy

What a new cyplot version promises about code written for an older one.
These promises apply from 1.0.0 on. For the changes from 0.x, see
[Before 1.0](#before-10) at the end.

## Version numbers

cyplot uses [semantic versioning](https://semver.org): MAJOR.MINOR.PATCH.
The version is in `CYPLOT_VERSION_STRING` and `cyplot_version()`.

| Release | Example | May contain |
|---|---|---|
| Patch | 1.2.0 → 1.2.1 | bug fixes only |
| Minor | 1.2 → 1.3 | new features and deprecations; nothing removed |
| Major | 1.x → 2.0 | the removal of deprecated names, other breaking changes |

## What the API is

The API is everything declared in [include/cyplot.h](../include/cyplot.h)
and documented in the [reference](reference.md), with these exceptions:

- **Private names:** names ending in `_`. This covers the struct fields
  `_cy`, `type_`, `kind_`, `set_` and `deprecated_`, the method members
  behind the argument macros (`geom_point_`, `coord_transform_`, ...), and
  the helper macros such as `CY_COORD_ARGS_DEPRECATED_`. Call the
  documented names: `geom_point()`, not `geom_point_()`.
- **Internal headers:** everything under `src/`, and the tools under
  `tools/`.
- **Messages:** the wording of error messages from `cyplot_last_error()`.
  Whether a call fails is part of the API; the exact text is not.

The CMake target `cyplot::cyplot` and the documented CMake options are part
of the API too.

## Source compatibility

**Within a major version, a program that compiles and runs with one release
compiles and runs with every later one, and does the same.**

- **What minor releases add:** new functions, new arguments (new fields in
  the argument structs), new values for existing arguments, and new
  datasets.
- **Positional arguments keep their places.** New fields go after the
  existing ones, never before. The first arguments of `aes("x", "y")` or
  `ggtitle("Title", "Subtitle")` keep their meaning.
- **Defaults keep their meaning.** A new argument's default keeps the
  previous behaviour.
- **New short names can collide with your identifiers.** A minor release
  may add short macros such as `geom_polygon`, which could clash with a
  name in your code. If that's a concern, define `CYPLOT_NO_SHORT_NAMES`
  and use the `cy_` names, which cannot collide.

## Binary compatibility

**Patch releases keep the ABI: replace the library and relink. Minor
releases do not: rebuild your program against the new header.**

- Argument structs are passed by value, and a minor release may add fields
  to them.
- The plot object's method table may grow.

A program built against an older header would then pass structs of the
wrong size. The shared library's soname carries MAJOR.MINOR, so the dynamic
loader never pairs a program with a library of a different minor version.

## Output

The look of a plot is what cyplot is for, but its exact bytes are not part
of the API:

- **Patch releases:** they change output only to fix a bug, such as a plot
  drawn wrongly or different from ggplot2.
- **Minor releases:** they may change output to follow ggplot2, when ggplot2
  changes a default or a style, or to render better. The changelog lists
  such changes.
- **Determinism within a release:**
  - the same plot gives the same PNG pixels, SVG and PDF, whatever the
    number of threads (`->threads(n)`) and the SIMD level;
  - across platforms and compilers, pixels may differ by a level or two of
    anti-aliasing (the golden tests allow 2 in 255).

## Following ggplot2

cyplot follows ggplot2's names and defaults. When ggplot2 renames or
deprecates something, cyplot adds the new name in a minor release and
deprecates the old one. It removes the old name only in a major release.

## Deprecation

Removing a name takes at least one minor release in which it is deprecated:

1. **The replacement is added**, and the old name is marked deprecated in
   the reference and the changelog.
2. **The old name keeps working**, and gives exactly the output of its
   replacement. `tests/unit/test_deprecated.c` checks each one.
3. **Compilers say so where they can.** A deprecated function or macro
   makes gcc, clang and MSVC warn where it is used. Define
   `CYPLOT_NO_DEPRECATION_WARNINGS` to silence the warnings. A deprecated
   argument cannot warn portably, because C compilers do not report
   deprecated struct fields set through designated initializers, so it is
   marked in the reference only.
4. **The old name is removed** in the next major release at the earliest.

### Deprecated now

| Deprecated | Use instead | Why |
|---|---|---|
| `coord_trans()` | `coord_transform()` | ggplot2 4.0 renamed it |
| `.trans` in position scales | `.transform` | ggplot2 3.5 renamed it |
| `geom_label(.label_size)`, `annotate("label", .label_size)` | `.linewidth` | ggplot2 3.5: the border's width is `linewidth` |
| `geom_violin(.draw_quantiles)` | `.quantiles` with `.quantile_linetype = "solid"` | ggplot2 4.0 |
| `coord_radial(.direction = -1)` | `.reverse = "theta"` | ggplot2 4.0 |

## Platforms

cyplot supports C11 compilers (gcc, clang, and MSVC 2019 16.8 or later) on
Linux, macOS and Windows, built with CMake 3.21 or later. CI builds and
tests all of them.

Dropping a compiler or a platform, or raising a minimum version, happens
only in a minor or major release, and is announced in the changelog.

## Before 1.0

In 0.x releases, a minor release (0.1 → 0.2) could break the API, as
semantic versioning allows. 1.0.0 broke it one last time, after the
[API review for 1.0](api_review.md); the
[changelog](../CHANGELOG.md#100---2026-12-03) lists each change:

- `ggtitle(.title = ...)` is now `ggtitle(.label = ...)`;
- `guide_legend(.byrow = 1)` is now `theme(.legend_byrow = 1)`;
- the project was renamed from ccplot to cyplot, because another plotting
  library already uses that name. Every name changed accordingly: the
  header `cyplot.h`, the entry point `cyplot()`, the prefixes `cy_`, `Cy`
  and `CY_` (were `cc_`, `Cc`, `CC_`), `CYPLOT_*` macros and options, and
  the CMake target `cyplot::cyplot`.

From 1.0.0 on, the rules above apply.
