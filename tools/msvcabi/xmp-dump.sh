#!/bin/sh
# What XMP's Community Edition (build 7710) says about itself, taken with our UCC.exe (build-msvcabi, the stock
# layout) running inside a copy of the game (<work>/run/xmpce-swap, made here from $U2_XMP_CE or <work>/
# xmp_community_edition_2_0_rc2/extracted/Game):
#   <work>/analysis/layout/layout-ce.txt   size and variable offsets of every class and struct (ucc layoutdump)
#   <work>/analysis/ce-scripts/<Package>/  the script source the packages carry (ucc scriptdump)
#   Source/<Package>/Inc/<Package>Classes.h
#                                          the C++ headers of the native classes, written by the game's own Editor
#                                          DLL as "ucc make" would (ucc headerdump), with GCC_PACK(4) on narrow
#                                          first members (retail-gccpack.py) and PTRINT for the ints that hold
#                                          pointers (retail-ptrint.py --xmp). A class gets its '#include
#                                          "AActor.h"' when Source/<Package>/Inc has that file.
#   xmp-dump.sh [layout] [scripts] [headers]      (all three when none is named)
set -u
repo=$(cd "$(dirname "$0")/../.." && pwd)
work=$(cd "$repo/.." && pwd)
game=$(cd "${U2_XMP_CE:-$work/xmp_community_edition_2_0_rc2/extracted/Game}" && pwd)
tree=$work/run/xmpce-swap
U2_XMP_GAME=$game "$repo/tools/dev/mkrun-xmp.sh" xmpce-swap prebuilt >/dev/null || exit 2
cp --remove-destination "$repo/build-msvcabi/UCC.exe" "$tree/System/UCC.exe" || exit 2
[ $# -gt 0 ] || set -- layout scripts headers
# (wine's Z: drive is /: absolute paths, so no output lands outside the work folder.)
z() { echo "Z:$1" | tr '/' '\\'; }
pkgs="Core Engine Editor Fire IpDrv UWeb Legend ParticleSystems UI U2 Vehicles Weapons Deployables Pawns"
extra="BSEMapVote_0_66 Loader U2WebAdmin XMPSummoner"
native="Core Engine Editor Fire IpDrv UWeb Legend ParticleSystems UI U2 Vehicles WinDrv Window"
run() {
  "$repo/tools/test/xrun.sh" "$tree/System" 900 UCC.exe "$@" || { echo "FAILED: ucc $1"; tail -5 "$tree/System/xrun.out"; exit 1; }
  grep -a "written\|FAILED" "$tree/System/xrun.out" | tail -3
}
for what in "$@"; do
  case $what in
    layout)
      mkdir -p "$work/analysis/layout"
      run layoutdump "$(z "$work/analysis/layout/layout-ce.txt")" $pkgs $extra ;;
    scripts)
      mkdir -p "$work/analysis/ce-scripts"
      run scriptdump "$(z "$work/analysis/ce-scripts")" $pkgs $extra ;;
    headers)
      # The exporter's ..\<Package>\Inc: the class files of Source/<Package>/Inc, which the header includes.
      for p in $native; do
        mkdir -p "$tree/$p/Inc"
        find "$tree/$p/Inc" -maxdepth 1 -type l -delete
        for f in "$repo/Source/$p/Inc"/*.h; do
          [ -f "$f" ] && ln -sf "$f" "$tree/$p/Inc/$(basename "$f")"
        done
      done
      mkdir -p "$tree/headers"
      find "$tree/headers" -maxdepth 1 -name '*Classes.h' -delete
      run headerdump "$(z "$tree/headers")" $native
      for h in "$tree"/headers/*Classes.h; do
        p=$(basename "$h" Classes.h)
        mkdir -p "$repo/Source/$p/Inc"
        # (LF line endings, as every text file of the tree.)
        tr -d '\r' < "$h" > "$repo/Source/$p/Inc/${p}Classes.h"
        # The script structs the exporter leaves out (it does not see the native flag of a loaded struct), declared
        # from the layout; then GCC_PACK on narrow first members.
        [ -f "$work/analysis/layout/layout-ce.txt" ] && python3 "$repo/tools/msvcabi/retail-structs.py" --xmp "$work/analysis/layout/layout-ce.txt" "$repo/Source/$p/Inc/${p}Classes.h" "$repo/Source"
        python3 "$repo/tools/msvcabi/retail-gccpack.py" "$repo/Source/$p/Inc/${p}Classes.h"
        python3 "$repo/tools/msvcabi/retail-ptrint.py" --xmp "$repo/Source/$p/Inc/${p}Classes.h"
      done ;;
    *) echo "unknown: $what"; exit 2 ;;
  esac
done
