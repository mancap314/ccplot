# cyplot

A ggplot2-style plotting library in pure C11 with a fluent interface. See
[PLAN.md](PLAN.md) for the design and [TASKS.md](TASKS.md) for progress.

## Task tracking (always)
- When a task in TASKS.md is finished, tick its checkbox (`- [x]`) and update
  the **Status** line: the done/total count and the current phase. Do this
  right away, not at the end of the session.
- "Finished" means it builds with both MinGW gcc and MSVC, and its tests pass.
- If work reveals a new task, or a task needs splitting, edit TASKS.md and keep
  the count correct.

## Git workflow (always)
- Remote: private GitHub repo `mancap314/cyplot`. The default branch is `main`.
- **One commit per finished TASKS.md task.** Each commit holds the task's code,
  its tests, and the TASKS.md checkbox and Status update. The subject line names
  the task, for example `Phase 1: stroker caps (butt/round/square)`.
- Never commit a task that fails to build or test on gcc or MSVC.
- **Push to `origin main` after every commit**, then check CI with `gh run list`.
  If CI fails on Linux or macOS, fix it before starting the next task.
- Never commit build output, secrets, or large generated files. Golden PNGs
  under `tests/golden/` are the exception: they are intentional.

## Dev scripts (Git Bash, gcc and MSVC's cl on PATH)
- `tools/check.sh` builds and tests the gcc-debug and msvc-debug presets.
  `--release` adds the Release presets. Run it before every task commit.
- `tools/commit.sh "<task text prefix>" "<subject>" ["<body>"]`:
  - ticks the task and recounts the Status line;
  - refuses to commit if the latest CI run failed;
  - commits everything and pushes.
  `CYPLOT_LOCAL=1` commits without the CI check and the push (while CI
  cannot run); push and check CI once it is back.
  Set `CYPLOT_COAUTHOR` (for example `"Claude Opus 5.5 <noreply@anthropic.com>"`)
  to add the Co-Authored-By trailer.
- Commits that are not a task, such as fixes or TASKS.md edits, use plain git.

## Performance and thread safety
- No hidden mutable global state. A `static` variable, at file or function
  scope, must be `const`, a `CY_THREAD_LOCAL` value, or a never-written
  sentinel. Caches and scratch data belong to the plot, the render or the
  call (pass a context). Lazily initialised globals (`static int done`) are
  forbidden: compute up front, or per call when it is cheap.
- Optimisations must keep output identical: goldens and the R reference
  tests (`test_rvalues`) must not change.
- Compare `tools/cyplot_bench` (Release build) with
  `tools/bench_baseline.txt` before and after performance work.

## Conventions
- The public API mirrors ggplot2 names. The entry point is `cyplot(df, aes(...))`.
- License: MIT. Keep it that way:
  - Never translate or copy code under GPL/LGPL (R, R packages such as MASS or
    hexbin) or Numerical Recipes. Implement those algorithms from papers,
    documentation and observed behaviour, then check results against R.
  - Code or data under MIT/BSD/Apache-style licences (ggplot2, scales,
    isoband, ColorBrewer, dloess) may be used with its notice kept and listed
    in THIRD_PARTY_NOTICES.md.
