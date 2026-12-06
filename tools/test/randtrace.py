#!/usr/bin/env python3
"""Compares two random number traces (-TESTRANDTRACE=<file>, Source/Engine/Inc/UnLaunchTest.h): where do two runs that
should be the same game first draw differently?
  randtrace.py <trace A> <trace B> [--a-bin <native program>] [--a-base 0x56555000] [--b-maps <dir of .map files>]
A trace has one line per random number (the addresses of the code that drew it; a Windows build's are
<module>+<offset>) and '# <note>' lines, written by the
script natives FRand and Rand before they draw (the script function and the object, the same on every build). The
traces are compared as runs of draws between notes: the first note, or the first run of another length, where they
differ is printed with the draws around it, named where a program (addr2line; --a-base is a PIE's load address, as
setarch -R gives a 32-bit one) or a stock-layout build's .map files are given for that side.
"""
import argparse, bisect, glob, os, re, subprocess, sys


def read(path):
    events = []
    for line in open(path, errors='replace'):
        line = line.rstrip('\n')
        if line.startswith('# '):
            events.append(('note', line[2:]))
        elif '+' in line:                                   # a Windows build's <module>+<offset>
            mod, off = line.strip().rsplit('+', 1)
            events.append(('draw', [(mod.lower(), int(off, 16))]))
        elif line.strip():
            events.append(('draw', [int(a, 16) for a in line.split()]))
    return events


def segments(events):
    """[(note or None, [draws after it])]"""
    out = [(None, [])]
    for kind, value in events:
        if kind == 'note':
            out.append((value, []))
        else:
            out[-1][1].append(value)
    return out


class Namer:
    def __init__(self, binary=None, base=0, maps=None):
        self.binary, self.base, self.cache, self.syms, self.bases = binary, base, {}, [], {}
        for m in glob.glob(os.path.join(maps, '*.map')) if maps else []:
            dll = os.path.basename(m)[:-4]
            for line in open(m, errors='replace'):
                b = re.match(r'\s*Preferred load address is ([0-9a-f]+)', line)
                if b:
                    for ext in ('.dll', '.exe'):
                        self.bases[(dll + ext).lower()] = int(b.group(1), 16)
                    if dll.lower() == 'launch':                 # (the launcher's map names U2XMP.exe)
                        self.bases['u2xmp.exe'] = int(b.group(1), 16)
                f = re.match(r'\s*0001:[0-9a-f]+\s+(\S+)\s+([0-9a-f]{16})\s', line)
                if f:
                    self.syms.append((int(f.group(2), 16), dll + '!' + f.group(1)))
        self.syms.sort()
        self.keys = [s[0] for s in self.syms]

    def name(self, addr):
        if addr in self.cache:
            return self.cache[addr]
        if isinstance(addr, tuple):                         # (<module>, <offset>): at the module's preferred address
            mod, off = addr
            if mod not in self.bases:
                self.cache[addr] = '%s+%x' % addr
                return self.cache[addr]
            addr = self.bases[mod] + off
        n = '%x' % addr
        if self.syms:
            i = bisect.bisect_right(self.keys, addr) - 1
            if i >= 0:
                n = '%s+0x%x' % (self.syms[i][1], addr - self.syms[i][0])
        elif self.binary:
            r = subprocess.run(['addr2line', '-f', '-C', '-e', self.binary, '%x' % (addr - self.base)],
                               capture_output=True, text=True)
            fn = r.stdout.splitlines()[0] if r.stdout else '??'
            n = fn if fn != '??' else n
        self.cache[addr] = n
        return n

    def draw(self, frames):
        return ' < '.join(self.name(a) for a in frames[:3])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('a'); ap.add_argument('b')
    ap.add_argument('--a-bin'); ap.add_argument('--a-base', default='0x56555000')
    ap.add_argument('--b-maps')
    o = ap.parse_args()
    sa, sb = segments(read(o.a)), segments(read(o.b))
    na, nb = Namer(o.a_bin, int(o.a_base, 16)), Namer(maps=o.b_maps)
    print('A: %d notes, %d draws   B: %d notes, %d draws' % (
        len(sa) - 1, sum(len(d) for _, d in sa), len(sb) - 1, sum(len(d) for _, d in sb)))
    for i in range(min(len(sa), len(sb))):
        (ta, da), (tb, db) = sa[i], sb[i]
        if ta != tb or len(da) != len(db):
            print('first difference after %d notes (%d draws in common before it):' % (
                i, sum(len(d) for _, d in sa[:i])))
            for j in range(max(0, i - 2), i):
                print('   both: %s  (+%d draws)' % (sa[j][0], len(sa[j][1])))
            print('   A: %s' % ta)
            for d in da[:12]:
                print('        %s' % na.draw(d))
            print('   B: %s' % tb)
            for d in db[:12]:
                print('        %s' % nb.draw(d))
            return 1
    print('the same notes and draws as far as the shorter trace goes')
    return 0


if __name__ == '__main__':
    sys.exit(main())
