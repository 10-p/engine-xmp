#!/bin/bash
# Assembles a game's page from the engine's web artifacts (build-wasm-perf, and build-wasm as the debug engine the page
# loads with ?debug=1) and the frontend working copy beside this repository (target data in targets/<target>), with the
# frontend's own tools and no yarn. The game's files are staged in <work>/web-assets/<target> as links to the game
# folder (read-only): every copy onto the stage replaces a link, never writes through it.
#   tools/web/page-assemble.sh            the file and dependency manifests, the glue bundles, the Vite app, then the
#                                         served root <frontend>/serve-web-<target>
#   tools/web/page-assemble.sh stage      stage the game's files again first
#   tools/web/page-assemble.sh assemble   only the served root again (a new engine artifact, nothing else changed)
#   tools/web/page-assemble.sh auto       what a build needs: stage again, then the manifests when a file changed, else
#                                         only the served root (run it after the web builds)
# U2_TARGET: unreal2 (the retail game, <work>/retail) or xmp (the Community Edition, <work>/xmp_community_edition_2_0_rc2/
# extracted/Game, with the folders of $U2_XMP_ADDONS, colon-separated and laid out as a game folder, over it: the bot
# package). U2_RETAIL_GAME (U2_XMP_GAME for xmp), U2_STAGE, U2_FRONTEND, U2_BOOT_ROOT, U2_ARTIFACT and U2_DEBUG_ARTIFACT
# name other folders.
set -eu
REPO=$(cd "$(dirname "$0")/../.." && pwd)
W=$(cd "$REPO/.." && pwd)
T=${U2_TARGET:-unreal2}
if [ "$T" = xmp ]; then
  GAME=$(readlink -f "${U2_XMP_GAME:-$W/xmp_community_edition_2_0_rc2/extracted/Game}")
  ADDONS=${U2_XMP_ADDONS:-}
else
  GAME=$(readlink -f "${U2_RETAIL_GAME:-$W/retail}")
  ADDONS=
fi
STAGE=${U2_STAGE:-$W/web-assets/$T}
FE=${U2_FRONTEND:-$W/unreal-frontend-arch-private}
OUT=${U2_BOOT_ROOT:-$FE/serve-web-$T}
ARTIFACT=${U2_ARTIFACT:-$REPO/build-wasm-perf/Source/SDLLaunch}
DEBUG_ARTIFACT=${U2_DEBUG_ARTIFACT:-$REPO/build-wasm/Source/SDLLaunch}
MODE=${1:-}

stage() {
  rm -rf "$STAGE"; mkdir -p "$STAGE"
  # Links to every file of the game, then of each add-on over it; the target's manifestExclude leaves out what the
  # page does not serve.
  cp -rs "$GAME"/. "$STAGE"/
  for a in $(echo "$ADDONS" | tr ':' ' '); do cp -rs --remove-destination "$(readlink -f "$a")"/. "$STAGE"/; done
  # XMP reads its packages' checksums (System/Packages.md5) at start, which the Community Edition's installer writes:
  # a stage without them gets them from a native ucc-bin ($U2_XMP_UCC) over the staged packages, in a folder of links.
  if [ "$T" = xmp ] && [ ! -e "$STAGE/System/Packages.md5" ]; then
    UCC=${U2_XMP_UCC:-$REPO/build-native64-xmp/ucc-bin}
    [ -x "$UCC" ] || { echo "page-assemble: no System/Packages.md5 and no ucc-bin at $UCC: set U2_XMP_UCC" >&2; exit 2; }
    TMP=$(mktemp -d)
    mkdir "$TMP/System"
    for f in "$STAGE"/System/*; do [ -f "$f" ] && ln -s "$f" "$TMP/System/"; done
    ( cd "$TMP/System" && "$UCC" mastermd5 -c '*.u' >/dev/null ) || { echo "page-assemble: ucc-bin mastermd5 failed" >&2; exit 2; }
    cp "$TMP/System/Packages.md5" "$STAGE/System/Packages.md5"
    rm -rf "$TMP"
  fi
}
listing() { [ -d "$STAGE" ] && ( cd "$STAGE" && find -L . -type f -printf '%P %s %T@\n' | sort | sha256sum ); }
if [ "$MODE" = auto ]; then
  BEFORE=$(listing || true)
  stage
  if [ "$BEFORE" = "$(listing)" ]; then MODE=assemble; else MODE=manifest; fi
  echo "page-assemble: $MODE"
elif [ "$MODE" = stage ] || [ ! -d "$STAGE" ]; then
  stage
fi
[ -d "$DEBUG_ARTIFACT" ] && [ -f "$DEBUG_ARTIFACT/meta.json" ] && DEBUG_ARGS=(--debug-engine-artifact "$DEBUG_ARTIFACT") || DEBUG_ARGS=()

cd "$FE"
if [ "$MODE" != assemble ]; then
  node packages/glue/bin/generate-manifest.cjs "$STAGE" targets/$T/file-manifest.json --exclude-from targets/$T/target.json
  node packages/glue/bin/generate-deps.cjs "$STAGE" targets/$T/file-manifest.json targets/$T/dependency-manifest.json \
    --rules-from targets/$T/target.json --quiet
  ( cd packages/glue
    E=../../node_modules/esbuild/bin/esbuild
    node $E src/index.js --bundle --format=iife --global-name=ufrontGlue --outfile=dist/ufront-glue.js
    node $E src/cache-worker-entry.js --bundle --format=iife --outfile=dist/ufront-cache-worker.js
    node $E src/telemetry/inline-entry.js --bundle --format=iife --minify --outfile=dist/ufront-telemetry-inline.js
    node $E src/offline/service-worker.js --bundle --format=iife --outfile=dist/ufront-service-worker.js
    node $E src/portal-inline-entry.js --bundle --format=iife --minify --outfile=dist/ufront-portal-inline.js )
  ( cd packages/frontend && UFRONT_TARGET=$T node ../../node_modules/vite/bin/vite.js build && printf %s "$T" > .ufront-dist-target )
fi
node packages/build/bin/ufront-build.mjs --target "$T" --assets "$STAGE" --engine-artifact "$ARTIFACT" "${DEBUG_ARGS[@]}" --skip-build --out "$OUT"
