#!/usr/bin/env python3
"""Completes a class header written by the retail game's own exporter (Source/<Package>/Inc/Retail/<Package>Classes.h,
see retail-dump.sh) with the script structs it uses and does not declare.

The exporter declares a struct only when its script marks it native. The others were declared by hand in headers
of the retail source, which we do not have; XMP's hand-written headers declare some of them, not all. This tool
declares the missing ones from the layout dump of the running retail game (ucc layoutdump): every variable with
its type, in the order of its offset, and checks of the size and of every offset against the dump, so a
declaration that does not give the retail layout does not compile.

  retail-structs.py <layout dump> <header> <Source dir> [--skip FName,FName...] [--xmp]

A struct is declared in front of the first top-level declaration of the header that uses it. Structs that a
header under <Source dir> (outside Retail/) already declares are left to that header; with --xmp only the headers
of the package and of the packages it depends on (build.py) count, the ones it is compiled with. The header is
rewritten in place; running the tool again on its own output changes nothing.
"""
import glob, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from layout import load

BEGIN = '// >>> script structs declared from the retail layout (tools/msvcabi/retail-structs.py)'
BEGIN_XMP = "// >>> script structs declared from the game's layout dump (tools/msvcabi/retail-structs.py)"
END = '// <<<'
SIMPLE = {'ByteProperty': 'BYTE', 'IntProperty': 'INT', 'FloatProperty': 'FLOAT', 'NameProperty': 'FName',
          'StrProperty': 'FString', 'ClassProperty': 'class UClass*', 'PointerProperty': 'INT',
          'DelegateProperty': 'FScriptDelegate'}


def cpp_class(dump, path):
    """C++ name of a script class: A for actors, U for the rest."""
    name, cur = path.split('.')[-1], path
    while cur in dump:
        if cur == 'Engine.Actor':
            return 'A' + name
        cur = dump[cur]['super']
    return 'U' + name


def item_type(dump, kind, ref):
    if kind in SIMPLE:
        return SIMPLE[kind]
    if kind == 'ObjectProperty':
        return 'class %s*' % cpp_class(dump, ref) if ref != '-' else 'class UObject*'
    if kind == 'StructProperty':
        return 'F' + ref.split('.')[-1]
    raise ValueError('no C++ type for ' + kind)


def declare(dump, path):
    s = dump[path]
    name = 'F' + path.split('.')[-1]
    sup = s['super']
    lines = ['// %s' % path, 'struct %s%s' % (name, '' if sup == 'None' else ' : public F' + sup.split('.')[-1]), '{']
    checks = []
    for p in sorted(s['props'], key=lambda p: (p['off'], p['bit'])):
        dim = '[%d]' % p['dim'] if p['dim'] != 1 else ''
        if p['type'] == 'BoolProperty':
            lines.append('    BITFIELD %s:1;' % p['name'])
            continue
        if p['type'] == 'ArrayProperty':
            kind, ref = p['ref'].split(':', 1)
            t = 'TArray<%s>' % item_type(dump, kind, ref)
        else:
            t = item_type(dump, p['type'], p['ref'])
        lines.append('    %s %s%s;' % (t, p['name'], dim))
        checks.append('RETAIL_LAYOUT( __builtin_offsetof(%s,%s)==%d );' % (name, p['name'], p['off']))
    lines.append('};')
    lines.append('RETAIL_LAYOUT( sizeof(%s)==%d );' % (name, s['size']))
    return lines + checks


def uses(dump, path):
    """The structs a struct needs complete: its parent and the structs it holds by value."""
    s = dump[path]
    out = set()
    if s['super'] != 'None':
        out.add(s['super'])
    for p in s['props']:
        if p['type'] == 'StructProperty':
            out.add(p['ref'])
        elif p['type'] == 'ArrayProperty' and p['ref'].startswith('StructProperty:'):
            out.add(p['ref'].split(':', 1)[1])      # (an array's element type has to be declared too)
    return out


def main():
    a = sys.argv[1:]
    skip = set()
    if '--skip' in a:
        i = a.index('--skip'); skip = set(a[i + 1].split(',')); del a[i:i + 2]
    # --xmp: an XMP header (Source/<Package>/Inc/<Package>Classes.h), whose block names the game's dump.
    global BEGIN
    if '--xmp' in a:
        a.remove('--xmp'); BEGIN = BEGIN_XMP
    if len(a) != 3:
        sys.exit(__doc__)
    dump, header, source = load(a[0]), a[1], a[2]
    text = open(header, encoding='latin-1', newline='').read()
    nl = '\r\n' if '\r\n' in text else '\n'
    # Take out what an earlier run put in.
    for b in (BEGIN, BEGIN_XMP):
        text = re.sub(re.escape(b) + r'.*?' + re.escape(END) + r'[^\r\n]*\r?\n', '', text, flags=re.S)
    lines = text.split(nl)

    # Structs by C++ name. (Two script structs of one name in different classes would clash in C++ too.)
    by_name = {}
    for path, s in dump.items():
        if s['kind'] == 'S':
            by_name.setdefault('F' + path.split('.')[-1], []).append(path)
    # What hand-written headers and the header itself declare already.
    package = os.path.basename(header).replace('Classes.h', '')
    compiled_with = None
    if BEGIN == BEGIN_XMP:
        import build
        compiled_with = {package} | set(build.PACKAGES.get(package, {}).get('deps', []))
    declared = set(re.findall(r'^(?:struct|class)\s+(?:\w+_API\s+)?(F\w+)\s*(?::[^;{]*)?$', text, re.M))
    for f in glob.glob(os.path.join(source, '*', 'Inc', '*.h')):
        if os.path.realpath(f) == os.path.realpath(header):
            continue                    # (an XMP header lies among them: its own earlier blocks do not count)
        if compiled_with is not None and os.path.basename(os.path.dirname(os.path.dirname(f))) not in compiled_with:
            continue                    # (a package this one is not compiled with declares nothing for it)
        h = open(f, encoding='latin-1').read()
        declared |= set(re.findall(r'^\s*(?:struct|class)\s+(?:\w+_API\s+)?(F\w+)\b(?!\s*;)', h, re.M))
        declared |= set(re.findall(r'^\s*typedef\b[^;{]*?\b(F\w+)\s*;', h, re.M))
        declared |= set(re.findall(r'^\s*}\s*(F\w+)\s*;', h, re.M))   # (the end of a typedef struct _F... { } F...;)

    def start_of(i):       # the top-level declaration a line belongs to
        while i > 0 and not re.match(r'(class|struct|enum)\s', lines[i]):
            i -= 1
        return i

    need, first = {}, {}
    for i, line in enumerate(lines):
        for name in re.findall(r'\bF[A-Z]\w+\b', line):
            if name in by_name and name not in declared and name not in skip:
                paths = [p for p in by_name[name] if p.split('.')[0] == package] or by_name[name]
                need.setdefault(name, paths[0]); first.setdefault(name, start_of(i))
    # Close over the structs those hold, and move each in front of whatever needs it.
    changed = True
    while changed:
        changed = False
        for name in list(need):
            for dep in uses(dump, need[name]):
                d = 'F' + dep.split('.')[-1]
                if d in declared or d in skip:
                    continue
                if d not in need:
                    need[d] = dep; first[d] = first[name]; changed = True
                elif first[d] > first[name]:
                    first[d] = first[name]; changed = True

    # Order at one place: a struct after the structs it uses.
    def depth(name, seen=()):
        deps = ['F' + d.split('.')[-1] for d in uses(dump, need[name])]
        return 1 + max([depth(d, seen + (name,)) for d in deps if d in need and d not in seen] or [0])

    at = {}
    for name in need:
        at.setdefault(first[name], []).append(name)
    out, count = [], 0
    for i, line in enumerate(lines):
        if i in at:
            block = [BEGIN]
            for name in sorted(at[i], key=lambda n: (depth(n), n)):
                block += declare(dump, need[name]); count += 1
            out += block + [END]
        out.append(line)
    text = nl.join(out)
    macro = ('#ifndef RETAIL_LAYOUT' + nl + '#define RETAIL_LAYOUT(x) static_assert( x, "the retail layout: " #x )' + nl + '#endif' + nl)
    if '#define RETAIL_LAYOUT' not in text:
        k = text.index('#ifndef NAMES_ONLY')
        k = text.index('#ifndef NAMES_ONLY', k + 1) if text.count('#ifndef NAMES_ONLY') > 1 else k
        k = text.index(nl, k) + len(nl)
        text = text[:k] + macro + text[k:]
    open(header, 'w', encoding='latin-1', newline='').write(text)
    print('%s: %d script structs declared from the layout' % (os.path.basename(header), count))


if __name__ == '__main__':
    main()
