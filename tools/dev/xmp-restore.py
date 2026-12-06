#!/usr/bin/env python3
"""XMP's code back in the files that the retail work changed: each region whose XMP view (the file as the
preprocessor sees it without U2_RETAIL and U2_STOCK_ABI) differs from a base revision's is wrapped as

    #if U2_RETAIL
    <the region as it is>
    #else
    <the base revision's lines>
    #endif

(a region that only the XMP view sees is replaced in place, and lines only the base has are added under
#if !U2_RETAIL), so the file's XMP view is the base revision's code (comments, white space and XMP_VIRTUAL aside),
and its retail view (U2_RETAIL defined, U2_STOCK_ABI left to the build) is what it was, line for line. Both are
checked before a file is written.

  xmp-restore.py [--base <rev>] [--check] <file>...
      rewrite the files (run from the repository root); --check only reports
  xmp-restore.py --view xmp|retail [--rev <rev>] <file>
      print one view of a file (of the working tree, or of a revision)

The base is the last revision that built XMP (b17b500 by default). Other conditionals are left as they are. A region
grows until both of its sides hold whole conditional blocks, whole continued lines and whole comments.
"""
import argparse, difflib, re, subprocess, sys

XMP = {'U2_RETAIL': 0, 'U2_STOCK_ABI': 0}
RETAIL = {'U2_RETAIL': 1}
DIRECTIVE = re.compile(r'\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)', re.S)


def evaluate(expr, syms):
    """0 or 1 when the expression is decided by syms alone (a symbol of value 0 is undefined), else None: one that
    names none of them is never decided here, and the other identifiers of one that does are tried at a range of
    values (they may be compared with numbers)."""
    e = expr.strip()
    if not any(re.search(r'\b%s\b' % s, e) for s in syms):
        return None
    for s, v in syms.items():
        e = re.sub(r'defined\s*\(\s*%s\s*\)' % s, str(1 if v else 0), e)
        e = re.sub(r'defined\s+%s\b' % s, str(1 if v else 0), e)
        e = re.sub(r'\b%s\b' % s, str(v), e)
    e = re.sub(r'\bdefined\s*\(\s*(\w+)\s*\)', r'\1', e)
    e = re.sub(r'\bdefined\s+(\w+)', r'\1', e)
    idents = sorted(set(re.findall(r'\b[A-Za-z_]\w*\b', e)))
    py = e.replace('&&', ' and ').replace('||', ' or ')
    py = re.sub(r'!(?!=)', ' not ', py)
    if len(idents) > 4:
        return None
    seen = set()
    values = (0, 1, 2, -1, 1300, 100000)
    for k in range(len(values) ** len(idents)):
        env = {n: values[(k // len(values) ** i) % len(values)] for i, n in enumerate(idents)}
        try:
            seen.add(1 if eval(py, {'__builtins__': {}}, env) else 0)
        except Exception:
            return None
        if len(seen) > 1:
            return None
    return seen.pop() if seen else None


class Text:
    """A file as logical lines (units: physical lines joined by backslash-newlines), each with its code (comments
    removed), whether it begins and ends inside a block comment, and whether it is a conditional directive."""

    def __init__(self, lines):
        self.raw = lines
        self.units = []                 # (first raw index, last raw index)
        i = 0
        while i < len(lines):
            j = i
            while lines[j].rstrip('\n').endswith('\\') and j + 1 < len(lines):
                j += 1
            self.units.append((i, j))
            i = j + 1
        self.code, self.cstart, self.cend, self.dir = [], [], [], []
        state = 'code'
        for a, b in self.units:
            text = ''.join(lines[k].rstrip('\n')[:-1] if k < b else lines[k].rstrip('\n') for k in range(a, b + 1))
            self.cstart.append(state == 'block')
            out, k = [], 0
            while k < len(text):
                c, n = text[k], text[k:k + 2]
                if state == 'block':
                    if n == '*/':
                        state, k = 'code', k + 2
                        out.append(' ')
                    else:
                        k += 1
                    continue
                if state in ('"', "'"):
                    out.append(c)
                    if c == '\\':
                        out.append(text[k + 1:k + 2]); k += 2; continue
                    if c == state:
                        state = 'code'
                    k += 1
                    continue
                if n == '//':
                    break
                if n == '/*':
                    state, k = 'block', k + 2
                    out.append(' ')
                    continue
                if c in '"\'':
                    state = c
                out.append(c)
                k += 1
            if state in ('"', "'"):
                state = 'code'
            self.cend.append(state == 'block')
            t = ''.join(out)
            m = None if self.cstart[-1] else DIRECTIVE.match(t)
            self.dir.append((m.group(1), m.group(2)) if m else None)
            t = re.sub(r'\bXMP_VIRTUAL\b', 'virtual', t)
            t = re.sub(r'\bXMP_PURE\b', '=0;', t)
            self.code.append(re.sub(r'\s+', '', t))

    def text(self, u):
        a, b = self.units[u]
        return self.raw[a:b + 1]

    def scan(self, syms):
        """kept: the units the view keeps. blocks: (first, last) unit of every block the view decides, with its
        directives; an undecided block with a decided #elif counts as decided, whole."""
        keep, blocks, stack = [], [], []
        def active():
            return all((s['state'] == 'taking') if s['decided'] else s['live'] for s in stack)
        for u, d in enumerate(self.dir):
            if not d:
                if active():
                    keep.append(u)
                continue
            kw, rest = d
            if kw in ('if', 'ifdef', 'ifndef'):
                name = rest.split()[0] if rest.split() else ''
                if kw == 'ifdef':
                    v = (1 if syms[name] else 0) if name in syms else None
                elif kw == 'ifndef':
                    v = (0 if syms[name] else 1) if name in syms else None
                else:
                    v = evaluate(rest, syms)
                if v is None:
                    if active():
                        keep.append(u)
                    stack.append(dict(decided=False, start=u, live=True, after1=False, mixed=False))
                else:
                    stack.append(dict(decided=True, state='taking' if v else 'skipping', start=u))
            elif kw == 'elif':
                top = stack[-1]
                v = evaluate(rest, syms)
                if top['decided']:
                    if top['state'] == 'taking':
                        top['state'] = 'done'
                    elif top['state'] == 'skipping':
                        if v is None:
                            raise ValueError(f'line {self.units[u][0] + 1}: an undecided #elif after a decided #if')
                        top['state'] = 'taking' if v else 'skipping'
                else:
                    stack.pop()
                    outer = active()
                    stack.append(top)
                    if top['after1']:
                        top['live'] = False
                    elif v is None:
                        top['live'] = True
                        if outer:
                            keep.append(u)
                    elif v == 0:
                        top['live'] = False; top['mixed'] = True
                    else:
                        top['live'] = True; top['after1'] = True; top['mixed'] = True
                        if outer:
                            keep.append(u)
            elif kw == 'else':
                top = stack[-1]
                if top['decided']:
                    top['state'] = 'taking' if top['state'] == 'skipping' else 'done'
                else:
                    top['live'] = not top['after1']
                    stack.pop()
                    if active() and top['live']:
                        keep.append(u)
                    stack.append(top)
            elif kw == 'endif':
                if not stack:
                    raise ValueError(f'line {self.units[u][0] + 1}: #endif without #if')
                top = stack.pop()
                if top['decided'] or top['mixed']:
                    blocks.append((top['start'], u))
                if not top['decided'] and active():
                    keep.append(u)
        if stack:
            raise ValueError('unbalanced conditionals')
        return keep, blocks

    def view(self, syms):
        return [l for u in self.scan(syms)[0] for l in self.text(u)]


def balance(dirs):
    """(opens, closes) of a run of units' directives: blocks left open at the end, and directives that close or
    continue a block opened before the start. Balanced is (0, 0)."""
    depth, before = 0, 0
    for d in dirs:
        if not d:
            continue
        kw = d[0]
        if kw in ('if', 'ifdef', 'ifndef'):
            depth += 1
        elif kw in ('elif', 'else'):
            if depth == 0:
                before = max(before, 1)
        elif kw == 'endif':
            if depth == 0:
                before += 1
            else:
                depth -= 1
    return depth, before


def restore(cur_lines, base_lines):
    """Returns the new raw lines, or None when the XMP views already agree but for comments and white space."""
    cur, base = Text(cur_lines), Text(base_lines)
    xk, xblocks = cur.scan(XMP)
    rk = set(cur.scan(RETAIL)[0])
    xs = set(xk)
    bk, _ = base.scan(XMP)
    bkpos = {u: v for v, u in enumerate(bk)}
    # Code units of each side's view: the compared sequence. Hunks live in these coordinates.
    cc = [u for u in xk if cur.code[u]]
    bc = [u for u in bk if base.code[u]]
    ops = difflib.SequenceMatcher(None, [cur.code[u] for u in cc], [base.code[u] for u in bc],
                                  autojunk=False).get_opcodes()
    todo = [[i1, i2, j1, j2] for t, i1, i2, j1, j2 in ops if t != 'equal']
    if not todo:
        return None
    outer = [None] * len(cur.units)
    for s0, e0 in sorted(xblocks, key=lambda x: x[1] - x[0], reverse=True):
        for u in range(s0, e0 + 1):
            if outer[u] is None:
                outer[u] = (s0, e0)
    cpos = {u: c for c, u in enumerate(cc)}
    bpos = {u: c for c, u in enumerate(bc)}

    def xonly(h):
        """Units only the XMP view keeps, inside a branch that a decided block keeps for XMP alone."""
        if h[0] == h[1]:
            return False
        return all(u in xs and u not in rk and outer[u] for u in range(cc[h[0]], cc[h[1] - 1] + 1))

    def cur_span(h):
        """The units a region takes on the current side: whole decided blocks and whole comments."""
        u1, u2 = cc[h[0]], cc[h[1] - 1]
        x = xonly(h)
        while True:
            v1, v2 = u1, u2
            if not x:
                if outer[u1]:
                    u1 = outer[u1][0]
                if outer[u2]:
                    u2 = outer[u2][1]
            while u1 > 0 and cur.cstart[u1]:
                u1 -= 1
            while u2 < len(cur.units) - 1 and cur.cend[u2]:
                u2 += 1
            if (u1, u2) == (v1, v2):
                return u1, u2

    def base_span(h):
        """The base view's units of a region (view indices): its code units and the comments around them, whole."""
        if h[2] == h[3]:
            return None
        v1, v2 = bkpos[bc[h[2]]], bkpos[bc[h[3] - 1]]
        while v1 > 0 and base.cstart[bk[v1]]:
            v1 -= 1
        while v2 < len(bk) - 1 and base.cend[bk[v2]]:
            v2 += 1
        return v1, v2

    def insert_after(h):
        """The unit after which an insertion goes: past the comment the previous code unit leaves open."""
        u = cc[h[0] - 1] if h[0] > 0 else -1
        while 0 <= u < len(cur.units) - 1 and cur.cend[u]:
            u += 1
        return u

    done, k = [], 0
    while k < len(todo):
        h = todo[k]; k += 1
        while True:
            changed = False
            if done and (done[-1][1] >= h[0] or done[-1][3] >= h[2]):
                p = done.pop()
                h = [min(p[0], h[0]), max(p[1], h[1]), min(p[2], h[2]), max(p[3], h[3])]; changed = True
            if k < len(todo) and (todo[k][0] <= h[1] or todo[k][2] <= h[3]):
                n = todo[k]; k += 1
                h = [min(n[0], h[0]), max(n[1], h[1]), min(n[2], h[2]), max(n[3], h[3])]; changed = True
            if changed:
                continue
            back = fwd = False
            for dirs in ([cur.dir[u] for u in cc[h[0]:h[1]]], [base.dir[u] for u in bc[h[2]:h[3]]]):
                opens, closes = balance(dirs)
                back |= bool(closes)
                fwd |= bool(opens)
            if h[0] < h[1]:
                u1, u2 = cur_span(h)
                inside = [cpos[u] for u in range(u1, u2 + 1) if u in cpos]
                back |= min(inside) < h[0]
                fwd |= max(inside) + 1 > h[1]
            else:
                # An insertion goes past the comment the code before it leaves open; one that closes on a code unit
                # takes that unit into the region.
                u = insert_after(h)
                if u >= 0 and u in cpos and cpos[u] >= h[0]:
                    fwd = True
            s = base_span(h)
            if s:
                inside = [bpos[bk[v]] for v in range(s[0], s[1] + 1) if bk[v] in bpos]
                back |= min(inside) < h[2]
                fwd |= max(inside) + 1 > h[3]
            if back:
                if h[0] == 0 or h[2] == 0:
                    raise ValueError(f'cannot grow the region at code unit {h[0] + 1} back')
                h = [h[0] - 1, h[1], h[2] - 1, h[3]]; changed = True
            if fwd:
                if h[1] == len(cc) or h[3] == len(bc):
                    raise ValueError(f'cannot grow the region at code unit {h[1]} on')
                h = [h[0], h[1] + 1, h[2], h[3] + 1]; changed = True
            if not changed:
                break
        done.append(h)

    # Edits as (first raw line, last raw line + 1, new lines), applied from the end.
    edits = []
    for h in done:
        s = base_span(h)
        repl = [l for v in range(s[0], s[1] + 1) for l in base.text(bk[v])] if s else []
        if h[0] == h[1]:
            u = insert_after(h)
            at = cur.units[u][1] + 1 if u >= 0 else 0
            if u >= 0 and u in xs and u not in rk and outer[u]:
                edits.append((at, at, repl))                             # (inside a branch only XMP keeps)
            else:
                edits.append((at, at, ['#if !U2_RETAIL\n'] + repl + ['#endif\n']))
        else:
            u1, u2 = cur_span(h)
            r1, r2 = cur.units[u1][0], cur.units[u2][1]
            if xonly(h):
                edits.append((r1, r2 + 1, repl))
            else:
                block = ['#if U2_RETAIL\n'] + cur.raw[r1:r2 + 1] + (['#else\n'] + repl if repl else []) + ['#endif\n']
                edits.append((r1, r2 + 1, block))
    edits.sort()
    for a, b in zip(edits, edits[1:]):
        if a[1] > b[0]:
            raise ValueError(f'regions at raw lines {a[0] + 1} and {b[0] + 1} overlap')
    out = list(cur.raw)
    for r1, r2, block in reversed(edits):
        out[r1:r2] = block
    return out


def git_show(rev, path):
    r = subprocess.run(['git', 'show', f'{rev}:{path}'], capture_output=True)
    return r.stdout.decode('latin-1').splitlines(True) if r.returncode == 0 else None


def read(path):
    lines = open(path, encoding='latin-1', newline='').read().splitlines(True)
    if lines and not lines[-1].endswith('\n'):
        lines[-1] += '\n'
    return lines


def xmp_code(lines):
    t = Text(lines)
    return [t.code[u] for u in t.scan(XMP)[0] if t.code[u]]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--base', default='b17b500')
    ap.add_argument('--check', action='store_true')
    ap.add_argument('--view', choices=('xmp', 'retail'))
    ap.add_argument('--rev')
    ap.add_argument('files', nargs='+')
    o = ap.parse_args()
    if o.view:
        f = o.files[0]
        lines = git_show(o.rev, f) if o.rev else read(f)
        sys.stdout.write(''.join(Text(lines).view(XMP if o.view == 'xmp' else RETAIL)))
        return
    bad = 0
    for f in o.files:
        cur = read(f)
        base = git_show(o.base, f)
        if base is None:
            print(f'{f}: not in {o.base}, left')
            continue
        if base and not base[-1].endswith('\n'):
            base[-1] += '\n'
        try:
            new = restore(cur, base)
            if new is None:
                continue
            if xmp_code(new) != xmp_code(base):
                raise ValueError("the XMP view would not be the base revision's")
            if Text(new).view(RETAIL) != Text(cur).view(RETAIL):
                raise ValueError('the retail view would change')
        except ValueError as e:
            print(f'{f}: {e}')
            bad += 1
            continue
        print(f'{f}: restored ({len(new) - len(cur):+d} lines)')
        if not o.check:
            open(f, 'w', encoding='latin-1', newline='').write(''.join(new))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
