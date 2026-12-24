#!/usr/bin/env python3
"""Regenerate Engine/Config/android/ from the native inis.

  tools/dev/sync-android-ini.py [--game xmp]            rewrite the Android files
  tools/dev/sync-android-ini.py [--game xmp] --check    exit 1 if they are not what this script would write

--game xmp: XMP's set, Engine/Config/xmp/android/ from Engine/Config/xmp/.

The Android app carries Engine/Config/android/ in its APK and installs the files into the game folder's System/
before the game starts (Android/app/build.gradle, Storage.installSystemFiles). Each is the native file with the
differences listed in DELTAS below and nothing else, so a change of the native defaults reaches the device without
anybody copying it. Bytes are kept as they are (Latin-1) and the files are LF: a CR in a native file stops the script.
"""
import os, re, sys
here = os.path.dirname(os.path.abspath(__file__))
xmp = '--game' in sys.argv and sys.argv[sys.argv.index('--game') + 1] == 'xmp'
cfg = os.path.join(here, '..', '..', 'Engine', 'Config', *(['xmp'] if xmp else []))
out_dir = os.path.join(cfg, 'android')
rel = ('xmp/' if xmp else '') + 'android/'
FILES = ('Default.ini', 'DefUser.ini')

# (file, section, key, native value expected, Android value)
DELTAS = [
    # Android has no desktop OpenGL: OpenGLDrv runs through gl4es (GL4ESDrv.GL4ESRenderDevice). (XMP's ini names
    # one render device.)
    ('Default.ini', 'Engine.Engine', 'RenderDevice', 'OpenGLDrv.OpenGLRenderDevice', 'GL4ESDrv.GL4ESRenderDevice'),
] + ([
    # The frame paced by the display, as GL4ESDrv's compiled default.
    ('Default.ini', 'OpenGL4Drv.OpenGL4RenderDevice', 'UseVSync', 'False', 'True'),
] if xmp else [
    ('Default.ini', 'Engine.Engine', 'GameRenderDevice', 'OpenGLDrv.OpenGLRenderDevice', 'GL4ESDrv.GL4ESRenderDevice'),
    ('Default.ini', 'Engine.Engine', 'WindowedRenderDevice', 'OpenGLDrv.OpenGLRenderDevice', 'GL4ESDrv.GL4ESRenderDevice'),
])

def build(name):
    data = open(os.path.join(cfg, name), 'rb').read().decode('latin-1')
    if '\r' in data:
        sys.exit('%s has CR line endings: Engine/Config is LF' % name)
    lines = data.split('\n')
    for f, section, key, native, android in DELTAS:
        if f != name:
            continue
        cur = None; done = False
        for i, line in enumerate(lines):
            m = re.match(r'\[(.+)\]\s*$', line)
            if m:
                cur = m.group(1); continue
            if cur == section and line.startswith(key + '='):
                if line != key + '=' + native:
                    sys.exit('%s [%s] %s: the native file has %r, this script expects %r: update DELTAS' % (name, section, key, line, key + '=' + native))
                lines[i] = key + '=' + android
                done = True
                break
        if not done:
            sys.exit('%s: [%s] %s not found' % (name, section, key))
    return '\n'.join(lines).encode('latin-1')

def main():
    check = '--check' in sys.argv
    bad = 0
    if not check:
        os.makedirs(out_dir, exist_ok=True)
    for name in FILES:
        want = build(name)
        path = os.path.join(out_dir, name)
        have = open(path, 'rb').read() if os.path.exists(path) else b''
        if have == want:
            print(rel + '%s is up to date' % name)
        elif check:
            print(rel + '%s is not the native file with the Android deltas (run tools/dev/sync-android-ini.py)' % name); bad = 1
        else:
            tmp = path + '.tmp'
            open(tmp, 'wb').write(want); os.replace(tmp, path)
            print(rel + '%s rewritten (%d bytes)' % (name, len(want)))
    sys.exit(bad)

main()
