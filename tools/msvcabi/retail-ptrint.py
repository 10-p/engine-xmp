#!/usr/bin/env python3
"""Post-pass of the generated class headers (retail-dump.sh "headers", after retail-gccpack.py): writes the C++ type of
the native placeholders for INT. The retail game's packages declare as `int` the script variables in which C++ keeps
a pointer (KarmaParams.KarmaData, Actor.LightingTag, ...); the stock exporter writes them `INT`, which truncates the
pointer where pointers are 8 bytes. The table GNativePlaceholders in Source/Core/Src/UnClass.cpp, by which UStruct::Link
gives these variables their C++ size, names them with their C++ spelling (CppType, `PTRINT`); this pass puts that
spelling in place of `INT` in the declaration of the member (`INT X;`, `INT X[N];`) or of the element of a dynamic
array (`TArrayNoInit<INT> X;`) in the header of the entry's package (<Package>Classes.h). In the stock-ABI build
PTRINT is INT (Core/Inc/UnVcWin32.h), so that build compiles the same.

    retail-ptrint.py [--xmp] <header>...            rewrites the headers in place; prints each member it changed
    retail-ptrint.py [--xmp] --check <header>...    exit 1 when a header still needs it, or an entry names no member of
                                                    its class
--xmp: XMP's headers (Source/<Package>/Inc/<Package>Classes.h), with the table as XMP sees it (its #if U2_RETAIL
blocks); without it the retail game's (Inc/Retail/).
"""
import os
import re
import subprocess
import sys

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
TABLE = os.path.join(REPO, 'Source', 'Core', 'Src', 'UnClass.cpp')
ENTRY = re.compile(r'\{\s*TEXT\("(\w+)"\)\s*,\s*TEXT\("(\w+)"\)\s*,\s*TEXT\("(\w+)"\)\s*,.*,\s*(PH_Member|PH_ArrayElement)\s*,'
                   r'\s*(NULL|TEXT\("(\w+)"\))\s*\}')
CLASS = re.compile(r'^(?:class|struct)\s+(?:\w+_API\s+)?([AUF])(\w+)\b')


def placeholders(game):
    """(package, struct, property, kind, cpp type) of every table entry that has a C++ spelling, in the game's view of
    the table (its U2_RETAIL blocks: tools/dev/xmp-restore.py)."""
    view = subprocess.run([sys.executable, os.path.join(REPO, 'tools', 'dev', 'xmp-restore.py'), '--view', game, TABLE],
                          capture_output=True, text=True, check=True)
    text = view.stdout
    start = text.index('GNativePlaceholders[]')
    body = text[start:text.index('};', start)]
    out = []
    for line in body.split('\n'):
        if line.strip().startswith('//'):
            continue
        m = ENTRY.search(line)
        if m and m.group(6):
            out.append((m.group(1), m.group(2), m.group(3), m.group(4), m.group(6)))
    return out


def process(path, entries, check):
    package = os.path.basename(path)[:-len('Classes.h')]
    mine = [e for e in entries if e[0].lower() == package.lower()]
    if not mine:
        return [], []
    lines = open(path, newline='').read().split('\n')
    changed, found = [], set()
    owner = None
    for i, line in enumerate(lines):
        m = CLASS.match(line)
        if m:
            owner = m.group(2)
            continue
        if line.startswith('}'):
            owner = None
            continue
        if owner is None:
            continue
        for (pkg, struct, prop, kind, cpp) in mine:
            if struct.lower() != owner.lower():
                continue
            if kind == 'PH_Member':
                pat = re.compile(r'^(\s+)(INT|' + re.escape(cpp) + r')(\s+' + re.escape(prop) + r')\b(\s*\[[^\]]*\])?')
            else:
                pat = re.compile(r'^(\s+)(TArrayNoInit|TArray)<\s*(INT|' + re.escape(cpp) + r')\s*>(\s+' + re.escape(prop) + r')\b')
            n = pat.match(line)
            if not n:
                continue
            found.add((pkg, struct, prop))
            if kind == 'PH_Member' and n.group(2) == 'INT':
                lines[i] = n.group(1) + cpp + line[n.end(2):]
                changed.append(f'{path}: {struct}.{prop}')
            elif kind == 'PH_ArrayElement' and n.group(3) == 'INT':
                lines[i] = n.group(1) + n.group(2) + '<' + cpp + '>' + line[n.end(3) + 1:]
                changed.append(f'{path}: {struct}.{prop}')
    if changed and not check:
        open(path, 'w', newline='').write('\n'.join(lines))
    missing = [f'{path}: no member {e[1]}.{e[2]}' for e in mine if (e[0], e[1], e[2]) not in found]
    return changed, missing


def main():
    args = sys.argv[1:]
    check = '--check' in args
    game = 'xmp' if '--xmp' in args else 'retail'
    args = [a for a in args if a not in ('--check', '--xmp')]
    if not args:
        sys.exit(__doc__)
    entries = placeholders(game)
    changed, missing = [], []
    for path in args:
        c, m = process(path, entries, check)
        changed += c
        missing += m
    for c in changed:
        print(('needs PTRINT: ' if check else 'PTRINT: ') + c)
    for m in missing:
        print('missing: ' + m)
    sys.exit(1 if check and (changed or missing) else 0)


if __name__ == '__main__':
    main()
