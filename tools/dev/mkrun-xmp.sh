#!/bin/sh
# Makes a run tree of an XMP game folder: <work>/run/<name> with the game's content folders linked, the files of its
# System folder linked and its inis copied (the game writes there only its inis, logs and pictures), and the
# programs of one build beside them.
#   mkrun-xmp.sh <name> native [<build dir>] [--link]
#   mkrun-xmp.sh <name> msvcabi|prebuilt
#   mkrun-xmp.sh <name> swap <Dll>...
# The game folder is $U2_XMP_GAME, by default the Community Edition's (build 7710, the one XMP's code follows:
# <work>/xmp_community_edition_2_0_rc2/extracted/Game); the source drop's own game is build 3239.
# native:   u2xmp-bin, ucc-bin and libopenal.so.1 of a native build (default <repo>/build-native), copied (--link
#           links them); U2XMP.ini names the OpenGL renderer (the programs put the SDL2 client in the Windows
#           client's place at start, with its section's settings), with the renderer's options as the
#           shipped ini sets D3DDrv's (the driver's own defaults are antialiasing, 16x anisotropy and cubic lightmap
#           filtering), and StartupFullscreen=False: the game opens its window; User.ini is XMP's DefUser.ini (the
#           game pad's bindings)
# msvcabi:  U2XMP.exe, UCC.exe and the fourteen DLLs of the stock-layout build (<repo>/build-msvcabi), with the
#           libraries the game folder has that have no source (OpenAL, expat, the force feedback runtime)
# prebuilt: the game folder's own Windows binaries, the reference to compare against
# swap <Dll>...: the game folder's binaries, with the named DLLs (Core Engine ...; a name ending .exe is that
#           program) of the stock-layout build ($U2_XMP_BUILD, default <repo>/build-msvcabi; msvcabi too)
# $U2_XMP_ADDONS: folders laid out as a game folder (System, Maps, ...) whose files go over the game's, such as the
# bot package (<work>/XMPBots-Beta3-2/XMPBots-Beta3-2, which needs the Community Edition); their script packages
# are offered to clients ([Engine.GameEngine] ServerPackages).
set -eu
[ $# -ge 2 ] || { sed -n 2,23p "$0"; exit 2; }
name=$1; kind=$2; shift 2
repo=$(cd "$(dirname "$0")/../.." && pwd)
work=$(cd "$repo/.." && pwd)
game=$(cd "${U2_XMP_GAME:-$work/xmp_community_edition_2_0_rc2/extracted/Game}" && pwd)
tree=$work/run/$name
# The stock-layout build the msvcabi and swap trees take their binaries from.
abi=${U2_XMP_BUILD:-$repo/build-msvcabi}
mkdir -p "$tree/System"
addons=
for a in $(echo "${U2_XMP_ADDONS:-}" | tr ':' ' '); do addons="$addons $(cd "$a" && pwd)"; done
# Every content folder of the game (whatever its case: the engine finds files case-insensitively); a folder an
# add-on has too is a folder of links, the add-on's files over the game's.
for d in "$game"/*/; do
  d=$(basename "$d")
  case $d in System|Src|Source|Cache|Save|Saves|Logs) continue ;; esac
  rm -rf "$tree/$d"
  merged=
  for a in $addons; do [ -d "$a/$d" ] && merged=1; done
  if [ -z "$merged" ]; then ln -sfn "$game/$d" "$tree/$d"; continue; fi
  mkdir -p "$tree/$d"
  for f in "$game/$d"/* $(for a in $addons; do [ -d "$a/$d" ] && echo "$a/$d"/*; done); do ln -sfn "$f" "$tree/$d/"; done
done
for a in $addons; do
  for d in "$a"/*/; do
    d=$(basename "$d")
    [ "$d" = System ] || [ -e "$tree/$d" ] || ln -sfn "$a/$d" "$tree/$d"
  done
done
rm -f "$tree"/System/*.log "$tree"/System/Shot*.bmp "$tree"/System/Shot*.png "$tree"/System/Running.ini
cd "$tree/System"
if [ "$kind" = prebuilt ] || [ "$kind" = swap ]; then
  cp -rs --remove-destination "$game/System/." .
else
  for f in "$game"/System/*.u "$game"/System/*.int "$game"/System/*.md5 "$game"/System/*.raw "$game"/System/EditorRes; do
    [ -e "$f" ] && ln -sfn "$f" .
  done
fi
# The inis copied fresh (the game rewrites them), without a player's own.
find "$game/System/" -maxdepth 1 -iname '*.ini' ! -iname 'My*.ini' ! -iname 'Running.ini' -exec cp --remove-destination {} . \;
for a in $addons; do
  for f in "$a"/System/*; do
    case $f in *.ini|*.INI) cp --remove-destination "$f" . ;; *.bat|*.BAT) ;; *) ln -sfn "$f" . ;; esac
  done
  for f in "$a"/System/*.u; do
    [ -e "$f" ] || continue
    p=$(basename "$f" .u)
    grep -qi "^ServerPackages=$p\s*$" U2XMP.ini || sed -i "/^\[Engine.GameEngine\]/a ServerPackages=$p" U2XMP.ini
  done
done
chmod u+w ./*.ini
# A run tree is for tests: its servers do not announce themselves to the internet master servers
# ($U2_XMP_UPLINK=1 keeps the game's own setting).
if [ "${U2_XMP_UPLINK:-0}" != 1 ]; then
  sed -i -e 's/^DoUplink=True/DoUplink=False/' -e 's/^UplinkToGamespy=True/UplinkToGamespy=False/' U2XMP.ini
fi
# The game's first-run prompt (update the list of master servers) waits for an answer a test run cannot give: a new
# tree's own settings (MyU2XMP.ini, which the game keeps beside U2XMP.ini) have it answered (the menus' RunOnce).
[ -e MyU2XMP.ini ] || printf '[Intro.MegaMonkey]\r\nRunOnce=True\r\n' > MyU2XMP.ini
case $kind in
  native)
    build=$repo/build-native; mode=copy
    for a in "$@"; do
      case $a in --link) mode=link ;; *) build=$(cd "$a" && pwd) ;; esac
    done
    [ -e "$build/u2xmp-bin" ] || { echo "no u2xmp-bin in $build" >&2; exit 2; }
    # The portable renderer in place of the Win32 ones, and the game in its window. The ini keeps naming the Windows
    # client: the programs replace it with SDL2Drv.SDL2Client and copy [WinDrv.WindowsClient]'s settings over.
    sed -i -e 's/^\(Game\|Windowed\|\)RenderDevice=\(D3DDrv\.D3DRenderDevice\|PixoDrv\.PixoRenderDevice\)/\1RenderDevice=OpenGLDrv.OpenGLRenderDevice/' \
           -e 's/^StartupFullscreen=True/StartupFullscreen=False/' U2XMP.ini
    cat >> U2XMP.ini <<'INI'

[OpenGLDrv.OpenGLRenderDevice]
DetailTextures=True
HighDetailActors=True
SuperHighDetailActors=True
UseTrilinear=True
UseCompressedLightmaps=True
UseVSync=False
LevelOfAnisotropy=1
DetailTexMipBias=0.800000
NumAASamples=0
UseBicubicLightmaps=False
INI
    # The player's settings as XMP's defaults have them: the Community Edition's User.ini with the game pad's
    # bindings in place of its DirectInput joystick's (Engine/Config/xmp/DefUser.ini).
    cp --remove-destination "$repo/Engine/Config/xmp/DefUser.ini" User.ini
    for f in u2xmp-bin ucc-bin libopenal.so libopenal.so.1; do
      rm -f "$f"
      [ -e "$build/$f" ] || continue
      if [ "$mode" = link ]; then ln -s "$build/$f" "$f"; else cp -L "$build/$f" "$f"; fi
    done
    # `ucc-bin make` reads <tree>/<Package>/Classes.
    for p in Core Engine Fire Editor UI ParticleSystems UnrealEd IpDrv UWeb Legend U2 Vehicles Weapons Deployables Pawns; do
      ln -sfn "$repo/Source/$p" "$tree/$p"
    done
    ;;
  prebuilt) ;;
  msvcabi)
    # Every program and DLL from the stock-layout build; from the game only the libraries that have no source
    # (OpenAL, expat, the force feedback runtime).
    for f in "$abi"/*.dll "$abi"/*.exe; do cp --remove-destination "$f" .; done
    for f in DefOpenAL32.dll libexpat.dll IFC23.dll MSVCR70.dll ogg.dll vorbis.dll vorbisfile.dll; do
      [ -e "$game/System/$f" ] && cp --remove-destination "$game/System/$f" .
    done ;;
  swap)
    # The game's binaries with the DLLs of the stock-layout build in their place.
    for dll in "$@"; do
      case $dll in *.exe) f=$dll ;; *) f=$dll.dll ;; esac
      rm -f "$f"; cp "$abi/$f" "$f"
    done ;;
  *) echo "unknown kind: $kind" >&2; exit 2 ;;
esac
# The engine reads the packages' checksums (Packages.md5) at start. A game folder without them (the Community
# Edition's installer writes them at install) gets them over the tree's packages from a native ucc-bin: the
# tree's own, else $U2_XMP_UCC (default: the first of <repo>/build-native64-xmp, build-native, build-census).
if [ ! -e "$game/System/Packages.md5" ]; then
  ucc=./ucc-bin
  if [ ! -x "$ucc" ]; then
    ucc=${U2_XMP_UCC:-}
    for b in build-native64-xmp build-native build-census; do
      [ -z "$ucc" ] && [ -x "$repo/$b/ucc-bin" ] && ucc=$repo/$b/ucc-bin
    done
  fi
  [ -n "$ucc" ] && [ -x "$ucc" ] || { echo "no native ucc-bin for Packages.md5: set U2_XMP_UCC" >&2; exit 2; }
  rm -f Packages.md5
  "$ucc" mastermd5 -c '*.u' >/dev/null || { echo "ucc-bin mastermd5 failed" >&2; exit 2; }
fi
echo "run tree: $tree"
