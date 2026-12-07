#!/usr/bin/env python3
"""Runs a scenario file (tools/test/scenario.py's lines) against the installed APK on the running Android emulator.

  tools/test/android-scenario.py <out dir> <scenario file> [-- engine args...]
  tools/test/android-scenario.py ../run/android-emu/goals tools/test/scenarios/u2-goals-android.scn -- -nosound

The emulator is android-emu-start.sh's: adb's serial and the emulator's console come from android-emu-env.sh (sourced
for this script when ANDROID_SERIAL is not set). The engine args go to the launcher as its ARGS extra (the launcher's
countdown then starts the game, and it appends CPUSPEED=3000). Lines, one step each (# comments):

  wait <s>                           sleep
  waitlog <s> <text>                 until <text> is in the engine's log (logcat tag <game>), at most <s> seconds
  waitexit <s>                       until the game process is gone, at most <s> seconds
  shot <name>                        the screen (adb screencap) as <out dir>/<name>.png
  key <name>...                      adb shell input keyevent (Escape, Return, space, tab, arrows, digits, letters, F1..)
  keydown <name> / keyup <name>      the emulator's hardware keyboard through its console: a held key
  rel <dx> <dy>                      a look turn: a drag of dx*REL_SCALE, dy*REL_SCALE pixels on the right half of the
                                     screen (the touch overlay's drag-look), 300 ms; the emulator has no relative mouse
  tap <x> <y>                        a touch at a screen position (landscape pixels)
  swipe <x1> <y1> <x2> <y2> <ms>     a touch drag (on the left half: the overlay's move stick)
  move / click / type                not available on the emulator: logged and skipped

WAIT_SCALE=<f> multiplies every wait and time limit (an ARM library under the emulator's translation runs several
times slower than the x86_64 one the scenarios are timed for). The game is stopped at the end; logcat.txt goes to
<out dir>. Exit status 1 when a waitlog timed out.
"""
import os, subprocess, sys, time

REL_SCALE = float(os.environ.get('REL_SCALE', '1'))
WAIT_SCALE = float(os.environ.get('WAIT_SCALE', '1'))
KEYS = {'escape': 'ESCAPE', 'return': 'ENTER', 'enter': 'ENTER', 'space': 'SPACE', 'tab': 'TAB', 'up': 'DPAD_UP',
        'down': 'DPAD_DOWN', 'left': 'DPAD_LEFT', 'right': 'DPAD_RIGHT'}


def emulator_env():
    """android-emu-env.sh's variables, when the caller has not sourced it."""
    if os.environ.get('U2_EMU_APP'):
        return
    env = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'android-emu-env.sh')
    out = subprocess.run(['bash', '-c', '. "$1" && env -0', 'env', env], capture_output=True, check=True).stdout
    for item in out.split(b'\0'):
        if b'=' in item:
            k, v = item.decode(errors='replace').split('=', 1)
            os.environ[k] = v


def adb(*a, **kw):
    return subprocess.run(['adb'] + list(a), capture_output=True, text=kw.get('text', True), timeout=kw.get('timeout', 60))


def keycode(name):
    n = name.lower()
    if n in KEYS:
        return 'KEYCODE_' + KEYS[n]
    if len(n) == 1 and n.isalnum():
        return 'KEYCODE_' + n.upper()
    if n.startswith('f') and n[1:].isdigit():
        return 'KEYCODE_' + n.upper()
    sys.exit('no Android key for ' + name)


def logcat():
    return adb('logcat', '-d', '-s', os.environ['U2_EMU_NAME'], timeout=60).stdout


def main():
    a = sys.argv[1:]
    extra = []
    if '--' in a:
        i = a.index('--')
        a, extra = a[:i], a[i + 1:]
    if len(a) != 2:
        sys.exit(__doc__)
    emulator_env()
    out, scen = os.path.abspath(a[0]), a[1]
    os.makedirs(out, exist_ok=True)
    steps = [l.strip() for l in open(scen) if l.strip() and not l.strip().startswith('#')]
    if adb('get-state').returncode != 0:
        sys.exit('no device %s (tools/test/android-emu-start.sh)' % os.environ.get('ANDROID_SERIAL'))
    adb('shell', 'am', 'force-stop', os.environ['U2_EMU_APP'])
    adb('logcat', '-c')
    # adb hands the command to the device's shell: the arguments are quoted again for it.
    app, classes = os.environ['U2_EMU_APP'], os.environ['U2_EMU_CLASSES']
    adb('shell', 'am', 'start', '-n', app + '/' + classes + '.MainActivity', '--es', classes + '.ARGS', "'%s'" % ' '.join(extra))
    t0 = time.time()
    rc = 0
    size = None
    for s in steps:
        w = s.split()
        op = w[0]
        print('%7.1f %s' % (time.time() - t0, s), flush=True)
        if op == 'wait':
            time.sleep(float(w[1]) * WAIT_SCALE)
        elif op == 'waitlog':
            limit, text = float(w[1]) * WAIT_SCALE, s.split(None, 2)[2]
            end = time.time() + limit
            while text not in logcat():
                if time.time() > end:
                    print('waitlog failed: %s' % text)
                    rc = 1
                    break
                time.sleep(1)
            if rc:
                break
        elif op == 'waitexit':
            end = time.time() + float(w[1]) * WAIT_SCALE
            while adb('shell', 'pidof', os.environ['U2_EMU_APP'] + ':game').stdout.strip() and time.time() < end:
                time.sleep(1)
        elif op == 'shot':
            png = adb('exec-out', 'screencap', '-p', text=False).stdout
            open(os.path.join(out, w[1] + '.png'), 'wb').write(png)
        elif op == 'key':
            for k in w[1:]:
                adb('shell', 'input', 'keyevent', keycode(k))
        elif op in ('keydown', 'keyup'):
            adb('emu', 'event', 'send', 'EV_KEY:KEY_%s:%d' % (w[1].upper(), 1 if op == 'keydown' else 0))
        elif op == 'rel':
            if size is None:
                o = adb('shell', 'wm', 'size').stdout.split()[-1].split('x')
                size = (max(int(o[0]), int(o[1])), min(int(o[0]), int(o[1])))
            x, y = int(size[0] * 0.70), int(size[1] * 0.40)
            dx, dy = int(float(w[1]) * REL_SCALE), int(float(w[2]) * REL_SCALE)
            adb('shell', 'input', 'swipe', str(x), str(y), str(x + dx), str(y + dy), '300')
        elif op == 'tap':
            adb('shell', 'input', 'tap', w[1], w[2])
        elif op == 'swipe':
            adb('shell', 'input', 'swipe', *w[1:6])
        else:
            print('  (skipped: no %s on the emulator)' % op)
    open(os.path.join(out, 'logcat.txt'), 'w').write(adb('logcat', '-d').stdout)
    adb('shell', 'am', 'force-stop', os.environ['U2_EMU_APP'])
    sys.exit(rc)


main()
