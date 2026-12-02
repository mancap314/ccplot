"""
One-off rename of the project from ccplot to cyplot (December 2026): the
name and the identifier prefixes, in every tracked text file.

    python tools/rename_cyplot.py            # rewrite in place
    python tools/rename_cyplot.py --dry-run  # count only

ccplot -> cyplot, CCPLOT -> CYPLOT; and, at word starts, the prefixes
cc_ -> cy_, Cc<Upper> -> Cy<Upper>, CC_ -> CY_, cct_ -> cyt_, CCT_ -> CYT_,
and the private field _cc -> _cy. Binary files and the vendored stb
sources are left alone.
SPDX-License-Identifier: MIT
"""
import re
import subprocess
import sys

RULES = [
    (re.compile(r'ccplot'), 'cyplot'),
    (re.compile(r'CCPLOT'), 'CYPLOT'),
    (re.compile(r'\bcct_'), 'cyt_'),
    (re.compile(r'\bCCT_'), 'CYT_'),
    (re.compile(r'\bcc_'), 'cy_'),
    (re.compile(r'\bCc(?=[A-Z])'), 'Cy'),
    (re.compile(r'\bCC_'), 'CY_'),
    (re.compile(r'\b_cc\b'), '_cy'),
]
SKIP_PREFIXES = ('third_party/stb/stb_',)


def main():
    dry = '--dry-run' in sys.argv
    files = subprocess.run(['git', 'ls-files'], capture_output=True, text=True, check=True).stdout.split('\n')
    total = 0
    changed = 0
    for f in files:
        if not f or f.startswith(SKIP_PREFIXES) or f == 'tools/rename_cyplot.py':
            continue
        try:
            raw = open(f, 'rb').read()
        except OSError:
            continue
        if b'\0' in raw:
            continue  # binary
        try:
            text = raw.decode('utf-8')
        except UnicodeDecodeError:
            continue
        new = text
        n = 0
        for pat, rep in RULES:
            new, k = pat.subn(rep, new)
            n += k
        if n:
            total += n
            changed += 1
            if not dry:
                open(f, 'wb').write(new.encode('utf-8'))
    print(f'{total} replacements in {changed} files' + (' (dry run)' if dry else ''))


if __name__ == '__main__':
    main()
