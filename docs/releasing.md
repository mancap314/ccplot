# Releasing cyplot

The checklist for a release, in order. `X.Y.Z` is the new version. What a
patch, minor or major release may change is set by the
[compatibility policy](compatibility.md).

## 1. Ready

- [ ] `main` is green in CI (all jobs, including the shared-library and
      ThreadSanitizer jobs).
- [ ] The release type fits the changes:
  - **Patch:** only fixes.
  - **Minor:** additions and deprecations, nothing removed or renamed.
    Before 1.0, a minor may break, but every break is listed in the
    changelog.
  - **Major:** removes the deprecated names (see
    [compatibility.md](compatibility.md#deprecated-now)).
- [ ] The API still matches ggplot2's names. Run the check from the
      [API review](api_review.md#method) and look at anything new:

```sh
python tools/api_check.py include/cyplot.h x x names.txt
Rscript tools/api_formals.R names.txt formals.tsv aes.txt
python tools/api_check.py include/cyplot.h formals.tsv aes.txt > report.md
```

- [ ] Every new deprecated name is in `tests/unit/test_deprecated.c`, in the
      reference and in [compatibility.md](compatibility.md#deprecated-now).
- [ ] Every open issue is triaged (see
      [CONTRIBUTING.md](../CONTRIBUTING.md#how-issues-are-triaged)), and the
      bugs meant for this release are fixed.

## 2. Version and changelog

- [ ] Set the version everywhere it is written (CMakeLists.txt, cyplot.h,
      tests/install, the README):

```sh
python tools/set_version.py X.Y.Z
```

- [ ] In [CHANGELOG.md](../CHANGELOG.md), rename `[Unreleased]` to
      `[X.Y.Z] - YYYY-MM-DD`, start a new empty `[Unreleased]`, and update the
      compare links at the bottom.
- [ ] Check the changelog: breaking changes first, each with what to write
      instead.

## 3. Check

- [ ] Build and test locally, Debug and Release, gcc and MSVC:

```sh
tools/check.sh --release
```

- [ ] For a release that changes performance, run `cyplot_bench` (Release
      build) and compare it with `tools/bench_baseline.txt`. Update
      [benchmarks.md](benchmarks.md) if the numbers moved.
- [ ] Commit `Release X.Y.Z` and push. Wait for CI to pass on that commit.

## 4. Tag and publish

- [ ] Tag the commit that CI passed, then push the tag:

```sh
git tag -a vX.Y.Z <commit> -m "cyplot X.Y.Z" -m "<the changelog section>"
git push origin vX.Y.Z
```

- [ ] Create the GitHub release from the changelog section. Write it for
      someone who does not know cyplot yet: start with one sentence on what
      cyplot is.

```sh
gh release create vX.Y.Z --title "cyplot X.Y.Z" --notes-file notes.md --verify-tag
```

- [ ] Check the release page: marked Latest, links pointing at the tag.

## 5. After

- [ ] The README's FetchContent example points at the new tag
      (`set_version.py` set it); between releases it may point at `main`.
- [ ] Announce the release where it matters. For a minor release with
      deprecations, give the replacements.
