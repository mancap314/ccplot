# Contributing to cyplot

Thank you for trying cyplot. Bug reports, plots that look different from
ggplot2, and missing features are all welcome, as issues or pull requests.

## Reporting a problem

[Open an issue](https://github.com/mancap314/cyplot/issues/new/choose) and
pick the form that fits:

- **Bug:** a crash, a wrong result or an error that should not happen.
  Give a small C program that shows it, what you expected, and your
  platform and compiler.
- **Differs from ggplot2:** a plot that does not look like ggplot2's. Give
  the C code and the R code, and attach both images if you can. cyplot
  follows ggplot2 4.0; say if you compare with another version.
- **Feature request:** something ggplot2 has that cyplot does not, or
  something new. Say what you would write in R, if it exists there.

Security problems: see [SECURITY.md](SECURITY.md). Please do not report them
in a public issue.

## Building and testing

You need CMake 3.21 or newer and a C11 compiler: gcc, clang or MSVC.

```sh
cmake --preset gcc-debug          # or msvc-debug, gcc-release, msvc-release
cmake --build --preset gcc-debug
ctest --preset gcc-debug
```

On other systems, a plain build works too:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build
```

Useful options: `-DCYPLOT_SANITIZE=ON` (gcc/clang: AddressSanitizer and
UndefinedBehaviorSanitizer), `-DCYPLOT_TSAN=ON` (ThreadSanitizer),
`-DBUILD_SHARED_LIBS=ON` (the shared library).

On Windows with both MinGW gcc and MSVC on the PATH, `tools/check.sh
--release` builds and tests all four presets.

CI builds and tests every push on Linux, macOS and Windows: gcc, clang,
MSVC, MinGW, the sanitizers, the shared library and an installed package.

## What a change needs

- **Tests.** Every change comes with tests under `tests/unit/`:
  - unit tests for computations;
  - golden images (`tests/golden/`) for anything drawn. Create or update a
    golden by name with `CYPLOT_UPDATE_GOLDEN=<name>`. Use `=1` only when
    every image should change: it rewrites all of them.
- **Checked against R.** Behaviour that copies ggplot2 is compared with R:
  - numbers in `tests/unit/test_rvalues.c` (from `tools/r_reference.R`);
  - drawings with a script in `tools/ref/` that draws the same plots with
    ggplot2 and ragg. Compare them with `tools/imgdiff`.
- **Documentation.** Public API changes go into `docs/reference.md` and
  `CHANGELOG.md` (under `[Unreleased]`). The reference's code examples are
  compiled and run by `test_doc_examples`, so keep them working.
- **Compatibility.** Read the [compatibility policy](docs/compatibility.md)
  before changing the public API. Deprecate before removing.

## Code conventions

- C11, no compiler extensions; warning-free with `-Wall -Wextra
  -Wpedantic` and MSVC `/W4`.
- The public API mirrors ggplot2's names (`geom_point`, `.colour`,
  `theme(.axis_text_x = ...)`), with R's `.` written as `_`.
- No hidden mutable global state. A `static` variable must be `const`,
  thread-local, or a sentinel that is never written. Caches belong to the
  plot, the render or the call.
- Errors name the call and the argument: `geom_x(.arg): what is wrong`.
- Performance work keeps the output identical: the goldens and the R
  reference tests must not change. Compare `tools/cyplot_bench` (a
  Release build) with `tools/bench_baseline.txt` before and after.

## Licence

cyplot is MIT-licensed, and contributions are accepted under the same
licence.

- Never translate or copy code under the GPL or LGPL (R itself, and R
  packages such as MASS or hexbin) or from Numerical Recipes. Implement
  such algorithms from papers, documentation and observed behaviour, then
  check the results against R.
- Code under MIT, BSD or Apache-style licences (ggplot2, scales, isoband,
  ColorBrewer) may be used: keep its notice and list it in
  [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## How issues are triaged

Each new issue gets one of these labels:

- `bug`: confirmed with a reproduction, fixed in the next patch release;
- `ggplot2-difference`: a confirmed difference from ggplot2;
- `enhancement`: a feature, planned in [TASKS.md](TASKS.md) when accepted;
- `question` or `documentation`: answered, and the docs improved if
  needed.

A report that cannot be reproduced is asked for more detail and closed
after a month without an answer.
