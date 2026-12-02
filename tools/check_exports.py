"""
Checks that a shared cyplot library exports exactly its public API: the
functions declared with CYPLOT_API in include/cyplot.h, no more, no fewer.

    python tools/check_exports.py include/cyplot.h <libcyplot.so | .dylib | cyplot.dll>

Reads the exports with nm (ELF, Mach-O), objdump or dumpbin (DLL). Exits 1
and lists the differences when they do not match.
SPDX-License-Identifier: MIT
"""
import re
import shutil
import subprocess
import sys


def declared(header):
    s = open(header, encoding='utf-8').read()
    s = re.sub(r'/\*.*?\*/', '', s, flags=re.S)
    return set(re.findall(r'^CYPLOT_API\b[^;(]*?\b(\w+)\s*\(', s, flags=re.M))


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, check=True).stdout


def exported(lib):
    if lib.endswith('.dll'):
        if shutil.which('objdump'):
            out = run(['objdump', '-p', lib])
            # the export table: rows starting "[ord]" after "[Ordinal/Name Pointer]
            # Table", the name last (binutils versions put more in between)
            table = out.split('[Ordinal/Name Pointer] Table', 1)
            if len(table) == 2:
                names = set()
                for line in table[1].splitlines():
                    if not re.match(r'^\s*\[\s*\d+\]', line):
                        if names:
                            break  # past the table
                        continue
                    names.add(line.split()[-1])
                if names:
                    return names
        out = run(['dumpbin', '/nologo', '/exports', lib])
        return set(re.findall(r'^\s+\d+\s+[0-9A-F]+\s+[0-9A-F]+\s+(\w+)', out, flags=re.M))
    if lib.endswith('.dylib'):
        out = run(['nm', '-gU', lib])
        return set(n[1:] for n in re.findall(r'^\S+\s+[TD]\s+(\S+)', out, flags=re.M) if n.startswith('_'))
    out = run(['nm', '-D', '--defined-only', lib])
    return set(re.findall(r'^\S+\s+[TD]\s+(\S+)', out, flags=re.M))


def main():
    want = declared(sys.argv[1])
    have = exported(sys.argv[2])
    missing, extra = sorted(want - have), sorted(have - want)
    print(f'{len(want)} public functions declared, {len(have)} symbols exported')
    if missing:
        print('declared but not exported:', ', '.join(missing))
    if extra:
        print('exported but not public:', ', '.join(extra))
    sys.exit(1 if missing or extra else 0)


if __name__ == '__main__':
    main()
