#!/bin/sh
# Starts a private X display for one test run and stays in the foreground: kill it to stop the display.
#   private-display.sh <:N> <W>x<H>
#   private-display.sh --mode            prints the mode the callers use: gpu, kwin, egl or soft
# U2_DISPLAY=gpu (the default where a Wayland session and Xwayland exist): a rootful Xwayland, drawn by the
# machine's GPU (it shows as a window on the desktop while it runs). U2_DISPLAY=soft: Xvfb, software GL.
# U2_DISPLAY=kwin (the default with no Wayland session but KWin installed): a nested KWin with a virtual framebuffer
# whose Xwayland draws on the GPU (tools/test/kwin-display.py), for a machine whose desktop has no output, where a
# rootful Xwayland presents about one frame a second.
# U2_DISPLAY=egl: no X display at all; a native program draws on the GPU through EGL's device platform (SDL's
# offscreen video driver) (xrun.sh). Not for wine.
mode=${U2_DISPLAY:-}
if [ -z "$mode" ]; then
  if [ -n "${WAYLAND_DISPLAY:-}" ] && command -v Xwayland >/dev/null 2>&1; then mode=gpu
  elif command -v kwin_wayland >/dev/null 2>&1; then mode=kwin
  else mode=soft; fi
fi
if [ "${1:-}" = "--mode" ]; then echo "$mode"; exit 0; fi
disp=$1; size=$2
case $mode in
  egl) echo "private-display.sh: U2_DISPLAY=egl runs without an X display" >&2; exit 2 ;;
  kwin) exec python3 "$(dirname "$0")/kwin-display.py" "$disp" "$size" ;;
  gpu) exec Xwayland "$disp" -geometry "$size" -nolisten tcp ;;
  *)   exec Xvfb "$disp" -screen 0 "${size}x24" -nolisten tcp ;;
esac
