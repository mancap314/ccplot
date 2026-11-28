#!/bin/sh
# Builds and tests ccplot with the gcc and MSVC presets, printing only
# diagnostics and the test summary. This is the "finished" check from
# CLAUDE.md: a task is done when this passes on both compilers.
#
#   tools/check.sh                 gcc-debug and msvc-debug
#   tools/check.sh --release       also gcc-release and msvc-release
#   tools/check.sh -- -R geoms     extra arguments after -- go to ctest
#
# Needs MinGW gcc and MSVC's cl on PATH (e.g. Git Bash started from a VS
# developer prompt). Exits non-zero if any build or test fails.
cd "$(dirname "$0")/.." || exit 2

presets="gcc-debug msvc-debug"
while [ $# -gt 0 ]; do
  case "$1" in
    --release) presets="$presets gcc-release msvc-release"; shift ;;
    --) shift; break ;;
    *) echo "usage: $0 [--release] [-- ctest-args...]"; exit 2 ;;
  esac
done

rc=0
for p in $presets; do
  echo "== $p"
  if ! cmake --preset "$p" >/dev/null 2>&1; then
    echo "configure failed"; cmake --preset "$p" 2>&1 | tail -20; rc=1; continue
  fi
  if ! out=$(cmake --build --preset "$p" 2>&1); then
    echo "$out" | grep -E "error|warning|FAILED" | head -30; rc=1; continue
  fi
  echo "$out" | grep -iE "warning" | head -10
  tout=$(ctest --preset "$p" "$@" 2>&1) || rc=1
  echo "$tout" | grep -E "tests passed|\*\*\*Failed|Failed|Exception|\[FAIL\]|failed checks" | head -30
done
exit $rc
