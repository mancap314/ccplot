#!/bin/sh
# Commits a finished TASKS.md task, following the git workflow in CLAUDE.md.
#
#   tools/commit.sh "<start of task text>" "<commit subject>" ["<body>"]
#
# 1. Refuses to commit while the latest CI run has failed (fix CI first).
# 2. Ticks the first unticked task whose text starts with the given string,
#    then recounts the done/total numbers on the Status line.
# 3. Commits all changes (git add -A; .gitignore keeps build output out),
#    with the co-author trailer from $CCPLOT_COAUTHOR if set, and pushes.
#
# With CCPLOT_LOCAL=1 it skips the CI check and the push (for when CI cannot
# run); push later with `git push` and check CI then.
#
# Run tools/check.sh first: this script does not build or test.
cd "$(dirname "$0")/.." || exit 2
[ $# -ge 2 ] || { echo "usage: $0 <task-prefix> <subject> [body]"; exit 2; }
task="$1"; subject="$2"; body="$3"

ci_status() {
  gh run list --limit 1 --json status,conclusion,displayTitle \
    -q '.[0] | .status + " " + .conclusion + " | " + .displayTitle'
}
if [ -n "$CCPLOT_LOCAL" ]; then
  ci="skipped (local commit)"
else
  ci=$(ci_status)
  case "$ci" in
    "completed failure"*|"completed cancelled"*) echo "BLOCKED: latest CI run failed: $ci"; exit 4 ;;
  esac
fi

awk -v t="$task" 'BEGIN { done = 0 }
  { if (!done && index($0, "- [ ] " t) == 1) { sub(/^- \[ \] /, "- [x] "); done = 1 } print }
  END { if (!done) exit 3 }' TASKS.md > TASKS.md.tmp
if [ $? -ne 0 ]; then echo "task not found (or already ticked): $task"; rm -f TASKS.md.tmp; exit 3; fi
mv TASKS.md.tmp TASKS.md
d=$(grep -c '^- \[x\]' TASKS.md); t=$(grep -c '^- \[[ x]\]' TASKS.md)
sed -i "s#^\*\*Status:\*\* [0-9]* / [0-9]* tasks done#**Status:** $d / $t tasks done#" TASKS.md
echo "previous CI: $ci"

set -- -m "$subject"
[ -n "$body" ] && set -- "$@" -m "$body"
[ -n "$CCPLOT_COAUTHOR" ] && set -- "$@" -m "Co-Authored-By: $CCPLOT_COAUTHOR"
git add -A
git commit -q "$@" || exit 1
if [ -z "$CCPLOT_LOCAL" ]; then git push -q || exit 1; fi
git log --oneline -1 && grep '^\*\*Status' TASKS.md
