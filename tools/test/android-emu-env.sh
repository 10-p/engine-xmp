# Sourced by the Android emulator tools (android-emu-start.sh, android-emu-test.sh, android-emu-run.sh,
# android-scenario.py through them), or by a shell that drives the emulator by hand:
#   . tools/test/android-emu-env.sh
# Everything the emulator writes stays in the work folder (<repo>/..): the AVD in .cache/android-avd, the emulator's
# own files in .cache/android-user, its temporary files in .cache/android-tmp. adb talks to this emulator only
# (ANDROID_SERIAL): other emulators and devices on the machine are left alone.
#   U2_EMU_AVD      the AVD's name (u2-x86_64)
#   U2_EMU_PORT     the emulator's console port (5582; adb's serial is emulator-<port>)
#   U2_EMU_DISPLAY  the private X display the emulator draws on (:950)
#   U2_EMU_CORES    the emulator's CPU cores (4)
#   U2_GAME         the game the tools drive: xmp or retail (the root CMakeLists' U2_GAME, as Android/app's default)
_u2_emu_repo="$(cd "$(dirname "${BASH_SOURCE[0]:-$0}")/../.." && pwd)"
U2_WORK="$(cd "$_u2_emu_repo/.." && pwd)"
export U2_WORK
export ANDROID_SDK_ROOT="${ANDROID_SDK_ROOT:-/usr/lib/android-sdk}"
export ANDROID_AVD_HOME="$U2_WORK/.cache/android-avd"
export ANDROID_USER_HOME="$U2_WORK/.cache/android-user"
export ANDROID_EMULATOR_HOME="$ANDROID_USER_HOME"
export ANDROID_TMP="$U2_WORK/.cache/android-tmp"
export TMPDIR="$ANDROID_TMP"
export U2_EMU_AVD="${U2_EMU_AVD:-u2-x86_64}"
export U2_EMU_PORT="${U2_EMU_PORT:-5582}"
export U2_EMU_DISPLAY="${U2_EMU_DISPLAY:-:950}"
export U2_EMU_CORES="${U2_EMU_CORES:-4}"
export ANDROID_SERIAL="emulator-$U2_EMU_PORT"
mkdir -p "$ANDROID_AVD_HOME" "$ANDROID_USER_HOME" "$ANDROID_TMP"
export U2_GAME="${U2_GAME:-$(sed -n 's/^set(U2_GAME "\([a-z]*\)".*/\1/p' "$_u2_emu_repo/CMakeLists.txt")}"
# The game's app (Android/app/build.gradle): its application id, the game's name (its folder and log tag), the inis
# the engine makes on a first start, and the map a test starts on. Both apps' Java classes are com.unreal2.android's.
case "$U2_GAME" in
  xmp)    export U2_EMU_APP=com.unreal2.xmp U2_EMU_NAME=U2XMP U2_EMU_MAP=XMP-Garden
          export U2_EMU_INIS="U2XMP.ini User.ini MyU2XMP.ini MyUser.ini" ;;
  retail) export U2_EMU_APP=com.unreal2.android U2_EMU_NAME=Unreal2 U2_EMU_MAP=TutA
          export U2_EMU_INIS="Unreal2.ini User.ini" ;;
  *)      echo "android-emu-env.sh: U2_GAME is '$U2_GAME' (xmp or retail)" >&2 ;;
esac
export U2_EMU_CLASSES=com.unreal2.android
unset _u2_emu_repo
