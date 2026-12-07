#!/usr/bin/env python3
"""Regenerate Engine/Config/web/ from the native inis.

  tools/dev/sync-web-ini.py [--game xmp]            rewrite the web files
  tools/dev/sync-web-ini.py [--game xmp] --check    exit 1 if they are not what this script would write

--game xmp: XMP's set, Engine/Config/xmp/web/ from Engine/Config/xmp/ (the engine makes U2XMP.ini and User.ini from
them on a first start, Core/Src/UnMisc.cpp).

The web build preloads Engine/Config/web/Default.ini and DefUser.ini as /System/Default.ini and /System/DefUser.ini
(Source/SDLLaunch/CMakeLists.txt), from which the engine makes Unreal2.ini and User.ini on a first start. Each is the
native file with the differences listed in DELTAS and ADDITIONS below and nothing else, so a change of the native defaults reaches
the browser without anybody copying it. Bytes are kept as they are (Latin-1) and the files are LF: a CR in a native
file stops the script.
"""
import os, re, sys
here = os.path.dirname(os.path.abspath(__file__))
xmp = '--game' in sys.argv and sys.argv[sys.argv.index('--game') + 1] == 'xmp'
cfg = os.path.join(here, '..', '..', 'Engine', 'Config', *(['xmp'] if xmp else []))
out_dir = os.path.join(cfg, 'web')
rel = ('xmp/' if xmp else '') + 'web/'
FILES = ('Default.ini', 'DefUser.ini')

# (file, section, key, native value expected, web value)
DELTAS = [
    # A browser has WebGL only: OpenGLDrv runs through gl4es (GL4ESDrv.GL4ESRenderDevice) on the viewport's context.
    # (XMP's ini names one render device.)
    ('Default.ini', 'Engine.Engine', 'RenderDevice', 'OpenGLDrv.OpenGLRenderDevice', 'GL4ESDrv.GL4ESRenderDevice'),
] + ([] if xmp else [
    ('Default.ini', 'Engine.Engine', 'GameRenderDevice', 'OpenGLDrv.OpenGLRenderDevice', 'GL4ESDrv.GL4ESRenderDevice'),
    ('Default.ini', 'Engine.Engine', 'WindowedRenderDevice', 'OpenGLDrv.OpenGLRenderDevice', 'GL4ESDrv.GL4ESRenderDevice'),
]) + [
    # The page's canvas is the window: a browser grants fullscreen to a player's gesture only (the page's own
    # fullscreen control), so the game starts in the canvas.
    ('Default.ini', 'SDL2Drv.SDL2Client', 'StartupFullscreen', 'True', 'False'),
] + ([
    # A browser has no sockets: XMP's packets go over the page's WebRTC data channels (Source/WebRTCDrv).
    ('Default.ini', 'Engine.Engine', 'NetworkDevice', 'IpDrv.TcpNetDriver', 'WebRTCDrv.WebRTCNetDriver'),
] if xmp else [])

# (file, section, key, web value): sections the native file does not have, added at its end; consecutive entries of
# one section are one section.
ADDITIONS = [
    # XMP's first start asks to update the list of master servers, which a browser cannot reach: answered.
    ('Default.ini', 'Intro.MegaMonkey', 'RunOnce', 'True'),
    # The WebRTC driver's own section, engine-ut2004's: no rate limit on a data channel, and downloads allowed. What
    # it does not set the driver takes from the game's [IpDrv.TcpNetDriver] values (WebRTCNetDriver.cpp
    # NormalizeConfigDefaults).
    ('Default.ini', 'WebRTCDrv.WebRTCNetDriver', 'AllowDownloads', 'True'),
    ('Default.ini', 'WebRTCDrv.WebRTCNetDriver', 'MaxClientRate', '1000000'),
    ('Default.ini', 'WebRTCDrv.WebRTCNetDriver', 'MaxInternetClientRate', '1000000'),
    ('Default.ini', 'WebRTCDrv.WebRTCNetDriver', 'MaxDownloadSize', '268435456'),
    ('Default.ini', 'WebRTCDrv.WebRTCNetDriver', 'NetServerMaxTickRate', '120'),
    ('Default.ini', 'WebRTCDrv.WebRTCNetDriver', 'LanServerMaxTickRate', '120'),
] if xmp else []

def build(name):
    data = open(os.path.join(cfg, name), 'rb').read().decode('latin-1')
    if '\r' in data:
        sys.exit('%s has CR line endings: Engine/Config is LF' % name)
    lines = data.split('\n')
    for f, section, key, native, web in DELTAS:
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
                lines[i] = key + '=' + web
                done = True
                break
        if not done:
            sys.exit('%s: [%s] %s not found' % (name, section, key))
    added = None
    for f, section, key, web in ADDITIONS:
        if f != name:
            continue
        while lines and lines[-1] == '':
            lines.pop()
        if section != added:
            if '[%s]' % section in lines:
                sys.exit('%s: [%s] is in the native file: make it a DELTAS entry' % (name, section))
            lines += ['', '[%s]' % section]
            added = section
        lines += ['%s=%s' % (key, web)]
    if added:
        lines += ['']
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
            print(rel + '%s is not the native file with the web deltas (run tools/dev/sync-web-ini.py)' % name); bad = 1
        else:
            tmp = path + '.tmp'
            open(tmp, 'wb').write(want); os.replace(tmp, path)
            print(rel + '%s rewritten (%d bytes)' % (name, len(want)))
    sys.exit(bad)

main()
