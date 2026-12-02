"""
Sets cyplot's version everywhere it is written:
- CMakeLists.txt: project(VERSION);
- include/cyplot.h: CYPLOT_VERSION_MAJOR, _MINOR, _PATCH and _STRING;
- tests/install/CMakeLists.txt: find_package(cyplot MAJOR.MINOR);
- README.md: the FetchContent tag and find_package.

    python tools/set_version.py 0.3.0           # rewrite
    python tools/set_version.py 0.3.0 --check   # report only

test_version checks that the header and CMakeLists.txt agree; this script
keeps the rest in step. See docs/releasing.md.
SPDX-License-Identifier: MIT
"""
import re
import sys


def main():
    if len(sys.argv) < 2 or not re.fullmatch(r'\d+\.\d+\.\d+', sys.argv[1]):
        sys.exit('usage: set_version.py MAJOR.MINOR.PATCH [--check]')
    version = sys.argv[1]
    major, minor, patch = version.split('.')
    check = '--check' in sys.argv
    edits = [
        ('CMakeLists.txt', r'(project\(cyplot\s+VERSION )\d+\.\d+\.\d+', r'\g<1>' + version),
        ('include/cyplot.h', r'(#define CYPLOT_VERSION_MAJOR )\d+', r'\g<1>' + major),
        ('include/cyplot.h', r'(#define CYPLOT_VERSION_MINOR )\d+', r'\g<1>' + minor),
        ('include/cyplot.h', r'(#define CYPLOT_VERSION_PATCH )\d+', r'\g<1>' + patch),
        ('include/cyplot.h', r'(#define CYPLOT_VERSION_STRING ")\d+\.\d+\.\d+', r'\g<1>' + version),
        ('tests/install/CMakeLists.txt', r'(find_package\(cyplot )\d+\.\d+', rf'\g<1>{major}.{minor}'),
        ('README.md', r'(GIT_TAG )(v\d+\.\d+\.\d+|main)', rf'\g<1>v{version}'),
        ('README.md', r'(find_package\(cyplot )\d+\.\d+', rf'\g<1>{major}.{minor}'),
    ]
    ok = True
    for path, pattern, repl in edits:
        s = open(path, encoding='utf-8').read()
        new, n = re.subn(pattern, repl, s, count=1, flags=re.S)
        if n != 1:
            print(f'{path}: pattern not found: {pattern}')
            ok = False
            continue
        if new != s:
            print(f'{path}: {"would change" if check else "changed"} ({pattern.split("(")[1][:30]}...)')
            if not check:
                open(path, 'w', encoding='utf-8', newline='').write(new)
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
