#!/usr/bin/env bash
# Installs the APK on the running Android emulator as one ABI, starts a map and judges the engine's log.
#
#   tools/test/android-emu-test.sh <game folder> <abi> [seconds] [map] [switches]
#   tools/test/android-emu-test.sh ../retail x86_64 120
#   tools/test/android-emu-test.sh ../retail armeabi-v7a 240 TutA
#   tools/test/android-emu-test.sh ../retail arm64-v8a 240 '' -NULLRENDERER     # the default map, other switches
#   U2_GAME=xmp tools/test/android-emu-test.sh ../web-assets/xmp x86_64 120      # XMP: XMP-Garden
#
# The game (android-emu-env.sh's U2_GAME) is the one the APK was built for; <game folder> is its folder (the retail
# game's retail/, or XMP's game folder with its System/Packages.md5). The emulator (an x86_64 image with ARM
# translation, so both ARM ABIs run) must be running: tools/test/android-emu-start.sh starts the work folder's, and
# adb talks to it alone (android-emu-env.sh's ANDROID_SERIAL); one emulator at a time. The APK is
# Android/app/build/outputs/apk/release/app-release.apk (./gradlew :app:assembleRelease; for arm64-v8a with
# -Parm64NoSimd, the emulator's build), or APK=<file>; `adb install --abi` after an uninstall picks which of its
# libraries the app runs. The game folder is pushed once to
# /sdcard/<game> (the shared-storage place the launcher plays in place; Unreal2, U2XMP) without directx9c/ (the DirectX
# installer) and without the inis the engine makes from the APK's Android Default.ini and DefUser.ini (U2_EMU_INIS);
# the app gets All files access with appops, as a player's Allow would. The launcher is started with the
# map and switches as its ARGS extra; its countdown starts the game.
# PASS = "Bringing Level <map>" in the log (logcat tag <game>), no fatal signal, Java exception, abort or critical
# error, and the game process still alive after <seconds>. The log and a screenshot go to <work>/run/android-emu/.
set -uo pipefail
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
WORK="$(cd "$REPO/.." && pwd)"
. "$REPO/tools/test/android-emu-env.sh"
SRC=${1:?game folder}; ABI=${2:?abi}; SECS=${3:-120}; MAP=${4:-}; SWITCHES=${5:-}
SRC="$(cd "$SRC" && pwd)" || { echo "FAIL: no game folder $1"; exit 2; }
[ -f "$SRC/System/Core.u" ] || { echo "FAIL: $SRC is not the game folder (no System/Core.u)"; exit 2; }
PKG=$U2_EMU_APP
FOLDER=$U2_EMU_NAME
TAG=$U2_EMU_NAME
MAP=${MAP:-$U2_EMU_MAP}
# The launcher's ARGS extra: the map, then any engine switches (not part of the level check).
ARGS=$(echo "$MAP $SWITCHES" | sed 's/^ *//; s/ *$//')
APK=${APK:-$REPO/Android/app/build/outputs/apk/release/app-release.apk}
OUT="$WORK/run/android-emu"; mkdir -p "$OUT"
TAGSUF=$( [ -n "$SWITCHES" ] && echo "-$(echo "$SWITCHES" | tr -dc 'A-Za-z0-9' | tr 'A-Z' 'a-z')" )
LOG="$OUT/$MAP-$ABI$TAGSUF.log"
[ -f "$APK" ] || { echo "FAIL $ABI: no APK at $APK"; exit 1; }
adb get-state >/dev/null 2>&1 || { echo "FAIL $ABI: no device $ANDROID_SERIAL (tools/test/android-emu-start.sh)"; exit 1; }

# A replacing install keeps the ABI the app was first installed with, so the old one goes first.
adb uninstall "$PKG" >/dev/null 2>&1
adb install --abi "$ABI" "$APK" >/dev/null || { echo "FAIL $ABI: install"; exit 1; }
got=$(adb shell pm dump "$PKG" | sed -n 's/.*primaryCpuAbi=\([^ ]*\).*/\1/p' | head -1 | tr -d '\r')
[ "$got" = "$ABI" ] || { echo "FAIL $ABI: installed as $got"; exit 1; }
# The emulator's ARM translation runs arm64-v8a only without AdvSIMD: the APK built with -Parm64NoSimd, whose version
# name says so. A device build stops at its first SIMD float conversion (SIGILL).
if [ "$ABI" = arm64-v8a ]; then
  ver=$(adb shell dumpsys package "$PKG" | sed -n 's/.*versionName=\([^ ]*\).*/\1/p' | head -1 | tr -d '\r')
  case "$ver" in
    *-arm64nosimd) ;;
    *) echo "FAIL $ABI: the APK ($ver) is a device build; the emulator needs ./gradlew :app:assembleRelease -Parm64NoSimd"
       exit 1 ;;
  esac
fi

if ! adb shell test -f "/sdcard/$FOLDER/System/Core.u"; then
  # The emulator's storage is shared with other games: check the room first.
  need=0
  for e in "$SRC"/*; do
    [ "$(basename "$e")" = directx9c ] && continue
    need=$(( need + $(du -skL "$e" | cut -f1) ))
  done
  free=$(adb shell df -k /sdcard | tail -1 | awk '{print $4}' | tr -d '\r')
  if [ -n "$free" ] && [ "$free" -lt $(( need + 512 * 1024 )) ]; then
    echo "FAIL $ABI: /sdcard has ${free} KB free, the game needs ${need} KB and room to spare"; exit 1
  fi
  echo "pushing $SRC to /sdcard/$FOLDER (once, $(( need / 1024 )) MB)"
  adb shell mkdir -p "/sdcard/$FOLDER"
  # One tar of the folder with its links followed (adb push makes a folder's links links, which shared storage
  # refuses: a game folder of links, as the web's stage is, goes over as files).
  tar -chf - --exclude=./directx9c -C "$SRC" . | adb exec-in "tar -xf - -C /sdcard/$FOLDER" \
    || { echo "FAIL $ABI: push of $SRC"; exit 1; }
  for i in $U2_EMU_INIS; do adb shell rm -f "/sdcard/$FOLDER/System/$i"; done
fi
adb shell appops set --uid "$PKG" MANAGE_EXTERNAL_STORAGE allow

adb shell am force-stop "$PKG"
adb logcat -c 2>/dev/null
# adb hands the command to the device's shell: the arguments are quoted again for it.
adb shell am start -n "$PKG/$U2_EMU_CLASSES.MainActivity" --es "$U2_EMU_CLASSES.ARGS" "'$ARGS'" >/dev/null
sleep "$SECS"
adb logcat -d > "$LOG" 2>/dev/null
adb exec-out screencap -p > "${LOG%.log}.png"
alive=$(adb shell pidof "$PKG:game" 2>/dev/null | tr -d '\r')
adb shell am force-stop "$PKG"

# (The engine's own signal handler prints "Signal: SIG..." to stdout and leaves cleanly.)
fatal=$(grep -E "Fatal signal|FATAL EXCEPTION|Abort message|Critical: |Signal: SIG" "$LOG" | head -1)
# Map names are matched as fixed strings.
level=$(grep -E " $TAG *: " "$LOG" | grep -F "Bringing Level $MAP" | head -1)
if [ -z "$fatal" ] && [ -n "$level" ] && [ -n "$alive" ]; then
  lv=${level#*Bringing Level }; echo "PASS $ABI: ${lv%% *} up (still running after ${SECS}s; log $LOG)"
else
  echo "FAIL $ABI: level='${level##*: }' alive='${alive}' fatal='${fatal:0:160}' (log $LOG)"
  exit 1
fi
