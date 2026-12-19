# engine-u2: agent guide

The engine of Unreal II: The Awakening, the retail single-player game (Epic engine build 829 with Legend's changes,
package version 110), built from source: Legend's Unreal II XMP source drop (build 2226, package version 126) made
to follow the retail game. Two builds of the same source: the native CMake build (Linux, Windows, Android) and the
stock-ABI build (`tools/msvcabi/build.py --retail`), whose DLLs stand in for the retail game's own under wine. Game
content is never in git. What the engine changes: [`README.md`](./README.md); how to build it:
[`BUILD.md`](./BUILD.md).

## The work folder (`<repo>/..`)

| Path | What | Rule |
|---|---|---|
| `engine-xmp/` | this repository (`origin`: GitHub `10-p/engine-xmp`, private: `xmp` is XMP's branch, `main` the retail game's engine it follows, from `10-p/engine-unreal2`); worktrees of it sit beside it | commit and push only when asked; source only, the game's content is never tracked (`.gitignore`) |
| `retail/` | the retail game (Steam): `System/`, `Maps/`, `textures/`, ... | read-only; never committed |
| `source-drops/U2XMP_all/depot` | the XMP source drop, the baseline (`tools/dev/import-xmp-sources.py` made the first commit) | read-only |
| `xmp-assets/` | XMP's game: the Community Edition 2.0 RC2 (build 7710) `Game` folder, the XMP whose DLLs XMP's code follows, with the bot package (XMPBots) and RaptorRace over it and its `System/Packages.md5`; the XMP run trees' and the page's game (on the owner's machines a link to the asset image's `xmp` tree) | read-only; never committed |
| `deps/` | local checkouts of the fetched libraries (`U2_DEPS_DIR`, BUILD.md "Fetched libraries") | read-only to the build |
| `analysis/` | the notes of the port: decompiled stock DLLs (`ghidra/`), the retail layout dumps (`layout/`), the retail scripts (`retail-scripts/`), the state notes of each piece of work | kept outside the repository |
| `run/` | run trees (`tools/dev/mkrun-u2.sh`, `tools/msvcabi/retail-swap-test.sh`) and test output | scratch |
| `.cache/` | wine prefixes, Ghidra's settings, the Android build's Gradle home | scratch |

Everything the work writes stays inside the work folder. Other engine ports and Epic's drops outside it are
read-only references: a tool that reads one takes it as an argument or an environment variable, never a default
path, and nothing committed names a path outside the work folder.

## Facts that constrain changes

- **Two switches.** `U2_RETAIL` is the retail game (its data, scripts and behaviour): every build of it defines it.
  `U2_STOCK_ABI` is what lets a DLL stand in for a stock one (the stock layouts by `RETAIL_LAYOUT`/`GLM_LAYOUT` and
  size asserts, MSVC mangled names, `/alternatename` and `/export` pragmas, hand-declared Win32 imports): only
  `build.py --retail` defines it (`Source/Core/Inc/UnBuild.h`). Golem's hybrid DLL (hooks into the stock one) is
  `GLM_HYBRID`, the stock-ABI build's `GlmLib` target only. XMP's code stays in the `#else` branches, and the native
  build compiles it with `U2_GAME=xmp` (the default of this branch): `U2_RETAIL` is then undefined. XMP's code follows
  the Community Edition 2.0 (build 7710), written from its DLLs. `tools/dev/xmp-restore.py` puts XMP's code back where
  the retail work changed it, with a check that the retail view of each file does not change.
- **The stock-ABI build must keep working.** A change to shared code is checked with `build.py --retail` (every
  target links), `tools/msvcabi/exports.py` against the stock DLLs, `build.py --retail --vtables` and `--layout`
  (BUILD.md "The stock-ABI build"); objects that should not change are compared byte for byte.
- **One list of sources.** `tools/msvcabi/build.py` holds every package's file list; CMake reads it
  (`build.py --list <Package>`, `cmake/U2Package.cmake`). A native-only package goes into its `NATIVE` table.
- **Generated headers.** `Source/<Package>/Inc/Retail/<Package>Classes.h` are written by the retail game's own
  exporter (`tools/msvcabi/retail-dump.sh`), XMP's `Source/<Package>/Inc/<Package>Classes.h` by the Community
  Edition's (`tools/msvcabi/xmp-dump.sh`): members are never edited by hand.
- **Karma is linked, never decompiled or rewritten.** The stock-ABI build links the SDK's libraries; the native build
  the recovered portable source (`10-p/metoolkit-karma-decomp`). A fix to the recovered sources goes into that
  repository's generator and passes its gates, and the build pins the revision that has it (`KARMA_DECOMP_GIT_TAG`):
  never a patch carried here, an edit of the fetched source or a workaround in the engine. The same holds for other
  third-party code inside the stock DLLs (the C runtime, zlib, libpng, the FEAST parser library): identify it, do not
  write it again.
- **Nothing is silently stubbed.** A function written from the stock code carries the stock address in a comment; one
  that is not done is marked `RETAIL_NOT_PORTED` (or `!!NOT PORTED`) with its address; an unknown member is
  `RetailUnknown<offset>`.
- **Shared headers** (`Source/Core/Inc`, `Source/Engine/Inc`): the smallest change, inside `#if U2_RETAIL` (or the
  platform's `#if`); a class's layout or virtual function order changes only when that is the work, and both are
  verified against the stock DLLs.
- **Release archives** come from `vendor/release/package.py`, in CI (`.github/workflows/build.yml`) and for a
  versioned release, with both games' data in `release/release.json` (BUILD.md "Release archives"); the two
  files are the same on `native` and `xmp`. The packer is vendored from the frontend's
  `packages/build/engine-release/` by its `packages/build/bin/vendor-release.mjs`: re-vendor, never edit by hand.
- Build trees (`build-*/`, `Android/app/build`, `Android/app/.cxx`) and game content stay out of git; the prebuilt
  libraries under `Thirdparty/` are tracked on purpose. The Android signing key is never in the repository
  (BUILD.md "Android").

## Rules for changes

- **Comments** say what the code does now, in one or two lines: no stage numbers or work ids, no story of a fix, no
  dates, no measurements, no pointers to other comments, no glyphs or capitals for emphasis; a platform note sits
  inside its `#if`. Epic's and Legend's comments stay as they are.
- **Docs** (README.md, BUILD.md, this file, `docs/README.md`, `Engine/Config/README.md`) describe the current state in
  present tense, written from the code; every path, flag and preset they name exists. `docs/porting-record.md` is a
  record kept as history: entries are appended to the section of their area, never rewritten.
- **Names** follow behaviour. CMake options shared with the other ports take the `UE_` prefix (`UE_ALLOW_64BIT`),
  this engine's own switches `U2_` (`U2_RETAIL`, `U2_DEPS_DIR`); ini sections and keys players save keep their names.
- **Default inis:** `Engine/Config/Default.ini` and `DefUser.ini` are the retail game's own with the native devices
  and the options menus' highest settings;
  `Engine/Config/android/` and `Engine/Config/web/` are generated from them (`tools/dev/sync-android-ini.py`,
  `tools/dev/sync-web-ini.py`, `--check`). XMP's set is `Engine/Config/xmp/` (the Community Edition's `U2XMP.ini`
  and `User.ini` with the native devices), its `android/` and `web/` generated with `--game xmp`. All are LF.
- **The web build** (the `wasm` presets) belongs to the frontend's page: `vendor/glue/` is written by the frontend's
  `vendor-engine.mjs`, never edited here; web-only code sits under `__EMSCRIPTEN__`, and Core's web differences are
  macros (`Core/Inc/Core.h`) so that the files using them keep their lines (BUILD.md "The web").
- Shell: zsh; quote globs (`--include='*.h'`). Keep CPU use modest: several builds run at once (`-j4`).
- **Commits** use Conventional Commit subjects naming the feature (`feat:`, `fix:`, `build:`, `refactor:`, `docs:`),
  never a stage number or a date. Docs change in the same commit as the code they describe.

## Build

[`BUILD.md`](./BUILD.md). Short version: `cmake --preset native && cmake --build --preset native -j4`; the
stock-ABI DLLs: `python3 tools/msvcabi/build.py --retail --out build-retail-<name> <Package>...`.
