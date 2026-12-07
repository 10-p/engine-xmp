#!/usr/bin/env bash
# One run of the installed APK on the running emulator with an engine command line, until the engine's fixed-tick
# test run ends, the game process dies, or a time limit; then its log and pictures are pulled.
#
#   tools/test/android-emu-run.sh <name> <max seconds> <engine args...>
#   tools/test/android-emu-run.sh m01a-x86_64 600 m01a.un2 -nosound -TESTRUN -TESTEXIT=1805 -TESTSHOTS=150,450,900,1800
#
# The emulator is android-emu-start.sh's (android-emu-env.sh), the APK installed by android-emu-test.sh (or adb install
# --abi). The arguments go to the launcher as its ARGS extra, map first; the launcher appends CPUSPEED=3000 after them,
# so a -TESTEXEC= list ends with a command that takes no arguments of its own. Ended by "TestRun: tick N exit" in the
# log, the game process gone, or <max seconds>: an ARM library under the emulator's translation runs several times
# slower than x86_64, so judge it by the ticks it reached, not by seconds.
# Output in <work>/run/android-emu/<name>/: logcat.txt, <game>.log (the game's log, Unreal2.log or U2XMP.log), shot-<i>.png (the engine's
# Shot*.bmp in order; -TESTSHOTS), screen.png with SHOT=1 (the screen at the end), summary.txt (how it ended, the
# exit tick and random number, the first fatal lines, the number of shots).
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
. "$HERE/android-emu-env.sh"
[ $# -ge 3 ] || { sed -n 2,16p "$0"; exit 2; }
name=$1; max=$2; shift 2
ARGS="$*"
PKG=$U2_EMU_APP
SYS=/sdcard/$U2_EMU_NAME/System
OUT="$U2_WORK/run/android-emu/$name"; rm -rf "$OUT"; mkdir -p "$OUT"
adb get-state >/dev/null 2>&1 || { echo "no device $ANDROID_SERIAL (tools/test/android-emu-start.sh)"; exit 1; }
adb shell am force-stop $PKG
adb shell "rm -f $SYS/Shot*.bmp"
adb logcat -c
t0=$(date +%s)
# adb hands the command to the device's shell: the arguments are quoted again for it.
adb shell am start -n "$PKG/$U2_EMU_CLASSES.MainActivity" --es "$U2_EMU_CLASSES.ARGS" "'$ARGS'" >/dev/null
started=0; end=""
while :; do
  sleep 5
  now=$(( $(date +%s) - t0 ))
  adb logcat -d > "$OUT/logcat.txt" 2>/dev/null
  pid=$(adb shell pidof "$PKG:game" 2>/dev/null | tr -d '\r')
  [ -n "$pid" ] && started=1
  if grep -q 'TestRun: tick [0-9]* exit' "$OUT/logcat.txt"; then end=exit; sleep 3; break; fi
  if [ $started = 1 ] && [ -z "$pid" ]; then end=died; break; fi
  if [ $now -ge "$max" ]; then end=timeout; break; fi
done
adb logcat -d > "$OUT/logcat.txt" 2>/dev/null
[ "${SHOT:-0}" = 1 ] && adb exec-out screencap -p > "$OUT/screen.png"
adb shell am force-stop $PKG
adb pull "$SYS/$U2_EMU_NAME.log" "$OUT/$U2_EMU_NAME.log" >/dev/null 2>&1
for f in $(adb shell "ls $SYS/" | tr -d '\r' | grep '^Shot.*\.bmp$' | sort); do
  adb pull "$SYS/$f" "$OUT/$f" >/dev/null 2>&1
done
adb shell "rm -f $SYS/Shot*.bmp"
python3 - "$OUT" <<'PY'
import glob, os, sys
from PIL import Image
out = sys.argv[1]
for i, f in enumerate(sorted(glob.glob(os.path.join(out, 'Shot*.bmp')))):
    Image.open(f).convert('RGB').save(os.path.join(out, 'shot-%d.png' % i)); os.remove(f)
PY
{
  echo "end: $end after $(( $(date +%s) - t0 )) s; args: $ARGS"
  grep -a -o 'TestRun: tick [0-9]* exit rand\[[-0-9]*\]' "$OUT/logcat.txt" | head -1
  grep -a -E 'Fatal signal|FATAL EXCEPTION|Abort message|Signal: SIG|Critical: ' "$OUT/logcat.txt" | head -3
  echo "shots: $(ls "$OUT" | grep -c '^shot-')"
} > "$OUT/summary.txt"
cat "$OUT/summary.txt"
