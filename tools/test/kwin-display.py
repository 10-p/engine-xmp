#!/usr/bin/env python3
"""A private X display drawn by the GPU on a machine whose desktop has no output: a nested KWin with a virtual
framebuffer (kwin_wayland --virtual) whose Xwayland listens on display :N, on sockets made here and handed to it
(as the desktop session's KWin is started). It stays in the foreground: kill it (TERM) to stop the display.
  kwin-display.py <:N> <W>x<H>"""
import os, signal, socket, subprocess, sys

disp, size = sys.argv[1], sys.argv[2]
n = int(disp.lstrip(':'))
w, h = size.split('x')
path = f'/tmp/.X11-unix/X{n}'
os.makedirs('/tmp/.X11-unix', exist_ok=True)
if os.path.exists(path):
    sys.exit(f'kwin-display.py: {path} exists (display :{n} in use?)')
socks = []
for addr in (path, '\0' + path):            # the socket file and the abstract socket X clients try first
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.bind(addr)
    s.listen(16)
    socks.append(s)
args = ['kwin_wayland', '--virtual', '--xwayland', '--socket', f'u2-test-{n}-{os.getpid()}', '--width', w,
        '--height', h, '--xwayland-display', f':{n}']
for s in socks:
    args += ['--xwayland-fd', str(s.fileno())]
env = dict(os.environ)
env.setdefault('XDG_RUNTIME_DIR', f'/run/user/{os.getuid()}')
env.pop('DISPLAY', None)
env.pop('WAYLAND_DISPLAY', None)
child = None
def stop(*_):
    if child and child.poll() is None:
        child.terminate()
signal.signal(signal.SIGTERM, stop)
signal.signal(signal.SIGINT, stop)
try:
    child = subprocess.Popen(args, env=env, pass_fds=[s.fileno() for s in socks],
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    while True:
        try:
            child.wait()
            break
        except InterruptedError:
            continue
finally:
    try:
        os.unlink(path)
    except FileNotFoundError:
        pass
