# ccplot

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
- Remote: private GitHub repo `mancap314/ccplot`. The default branch is `main`.
- **One commit per finished TASKS.md task.** Each commit holds the task's code,
  its tests, and the TASKS.md checkbox and Status update. The subject line names
  the task, for example `Phase 1: stroker caps (butt/round/square)`.
- Never commit a task that fails to build or test on gcc or MSVC.
- **Push to `origin main` after every commit**, then check CI with `gh run list`.
  If CI fails on Linux or macOS, fix it before starting the next task.
- Never commit build output, secrets, or large generated files. Golden PNGs
  under `tests/golden/` are the exception: they are intentional.

## Conventions
- The public API mirrors ggplot2 names. The entry point is `ccplot(df, aes(...))`.
- License: MIT.
