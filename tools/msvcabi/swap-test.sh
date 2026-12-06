#!/bin/sh
# The DLL swap check of the stock-layout build: the game's own programs run the same job twice, on their own DLLs
# and with the named DLLs replaced by ours, and the two results must be the same bytes. The job: UCC.exe exports a
# map as text (every actor and every property of it).
#   swap-test.sh [--map XMP-Garden] [--tag <name>] <Dll> [<Dll> ...]          e.g. swap-test.sh Core
# The game folder is $U2_XMP_GAME (default: the Community Edition's Game, build 7710; the source drop's is 3239),
# our DLLs come from $U2_XMP_BUILD (default <repo>/build-msvcabi). Trees: <work>/run/xmp-prebuilt[-<tag>] and
# <work>/run/xmp-swap[-<tag>] (a tag of one's own keeps runs of several workers apart). Exit 1 when a run does not
# end cleanly or the exports differ.
set -u
map=XMP-Garden; tag=
while [ $# -gt 0 ]; do
  case $1 in
    --map) map=$2; shift 2 ;;
    --tag) tag=-$2; shift 2 ;;
    *) break ;;
  esac
done
[ $# -gt 0 ] || { sed -n 2,9p "$0"; exit 2; }
repo=$(cd "$(dirname "$0")/../.." && pwd)
run=$(cd "$repo/.." && pwd)/run
"$repo/tools/dev/mkrun-xmp.sh" "xmp-prebuilt$tag" prebuilt >/dev/null || exit 2
"$repo/tools/dev/mkrun-xmp.sh" "xmp-swap$tag" swap "$@" >/dev/null || exit 2
bad=0
for tree in "xmp-prebuilt$tag" "xmp-swap$tag"; do
  rm -f "$run/$tree/out-t3d/myLevel.t3d"
  "$repo/tools/test/xrun.sh" "$run/$tree/System" 600 UCC.exe batchexport "..\\Maps\\$map.unr" level t3d '..\out-t3d'
  code=$?
  echo "$tree: UCC.exe exit code $code"
  [ $code -eq 0 ] || bad=1
done
a=$run/xmp-prebuilt$tag/out-t3d/myLevel.t3d; b=$run/xmp-swap$tag/out-t3d/myLevel.t3d
if [ $bad -eq 0 ] && [ -s "$a" ] && [ -s "$b" ] && cmp -s "$a" "$b"; then
  echo "OK: $map exported the same with $* replaced ($(wc -c < "$b") bytes)"
else
  echo "FAILED: a run did not end cleanly, or the exports differ or are missing ($a, $b)"; exit 1
fi
