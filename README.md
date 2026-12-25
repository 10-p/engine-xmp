# engine-u2

## What?

The engine of Unreal II: The Awakening, the retail single-player game (Epic engine build 829 with Legend's changes,
package version 110, licensee version 20), built from source. The source is Legend's Unreal II XMP source drop (UE2
build 2226, package version 126), made to follow the retail game, plus the parts the retail game ships without
source, written again from its stock binaries. Requires the retail game's files (the Steam release). Every preset,
option and check: [BUILD.md](BUILD.md).

The baseline is the drop in `<repo>/../source-drops/U2XMP_all/depot` (`tools/dev/import-xmp-sources.py` made the
first commit from it: text files only, LF line endings). The GCC port of the shared Epic code was merged from
engine-uc2, a port of the same engine generation (`tools/dev/merge-port.py`); the native client's drivers
(`SDL2Drv`, `OpenGLDrv`) come from the UT2004 port.

## Changes from the source drop

* **The retail game.** Everything the retail game does differently from XMP is under `#if U2_RETAIL` and says how it
  was found (stock addresses, the retail scripts, the running game's layout dumps); XMP's code stays in the `#else`.
  The class headers of the retail packages are written by the retail game's own exporter
  (`Source/<Package>/Inc/Retail/<Package>Classes.h`).
* **The parts without source**, written from the stock DLLs: `U2AI` (the AI scripts), `U2Dialog` (dialogue), Golem
  (`Source/GlmLib`: the mesh and animation library of every character, creature and weapon), the FEAST expression
  parser (`Source/Feast`), and the retail D3DDrv's Golem mesh drawing in OpenGLDrv.
* **Two builds.** The native CMake build (Linux and Windows, 32 and 64 bits, Android) and the stock-ABI build
  (`tools/msvcabi/build.py --retail`), whose DLLs replace the retail game's one by one under wine. `U2_STOCK_ABI`
  holds what only the second needs (the stock layouts, MSVC mangled names, Win32 imports).
* **Native client**: SDL2 for the window, input and GL context (`SDL2Drv`, with the retail WinDrv's settings and
  input, and game pads through SDL's game controllers on every target), OpenGL rendering on the retail render
  interface (`OpenGLDrv`; Golem meshes drawn as the stock D3DDrv draws them), OpenGL ES through gl4es on Android
  (`GL4ESDrv`), a native OpenGL 4.1 core / OpenGL ES 3.0 / WebGL 2 renderer for every target (`OpenGL4Drv`,
  `-OPENGL4RENDERER`), OpenAL Soft audio (`ALAudio`, the retail subsystem).
* **Music**: the retail game's DirectMusic scripts (`Music/*.con`) play through U2Music (`Thirdparty/U2Music`), a
  portable player written for them, natively and, on request, in the stock-ABI build.
* **Karma** natively from the recovered portable sources ([10-p/metoolkit-karma-decomp](https://github.com/10-p/metoolkit-karma-decomp));
  the stock-ABI build links the SDK's libraries.
* **Math functions**: the native and web builds compute `sin`, `cos`, `tan`, their inverses, `atan2`, `exp`, `log` and
  `pow` with [CORE-MATH](https://core-math.gitlabpages.inria.fr/)'s correctly rounded functions (`Source/Libm`), the
  same results on every target and the x87's but for rare double roundings.
* **The web**: the `wasm` presets build the engine for the frontend's page (`unreal-frontend-arch-private`, target
  `unreal2`): WebGL through gl4es, openal-soft's web backend, the game's files from the page's file system, the engine
  on a pthread; `tools/web/` assembles and serves a page (BUILD.md "The web"). XMP's web build plays online between
  browsers: engine-ut2004's WebRTC network driver (`Source/WebRTCDrv`) over the page's data channels, and the menus'
  server browser lists the games of the page's room.
* **Network**: `[IpDrv.TcpNetDriver] MaxConnPerIPPerMinute` limits the new connections from one address (5; below 0 no
  limit); status queries are answered 8 at once and then one a second for an address, 100 a second for the server. On
  a server's level, scripts cannot start programs (`RELAUNCH`, addresses other than http and https) or run
  commandlets, choose the folder of a file they write, or change the System's settings and the interface's `Filename`:
  those are set in the ini file. A key or an alias does not run `RELAUNCH`. `[ufront.Servers]
  OriginalServerScripts=True` in the ini file gives a server's scripts, keys and `RELAUNCH` what the original game
  lets them; `OriginalServerSaves=True` lets an online game be saved. Both are read at the start and cannot be changed
  from the game.
* **Android**: a Gradle/NDK project (`Android/`, from engine-ut2004's) for Android 7.0 and later, armeabi-v7a, arm64-v8a
  and x86_64, with engine-ut2004's touch controls and launcher; the game folder is read in place or copied into the
  app's storage.
* **GCC/clang portability**: builds with current GCC (native), MinGW-w64's GCC (Windows, cross-compiled) and clang
  (the stock-ABI build as Visual C++ 7, the NDK; the NDK's 64-bit ABIs wait for the LP64 work, BUILD.md "Android").
* The launchers' test run (`Source/Engine/Inc/UnLaunchTest.h`): fixed ticks and random seed, screenshots and console
  commands at given ticks, the final random number, for A/B runs of two builds.
* **AutoFOV**: a viewport wider than 4:3 is drawn with its horizontal field of view widened, so it shows the height a
  4:3 view shows (Hor+): the world, the first-person weapon and its effects, and what `Canvas.Project` and
  `Canvas.DeProject` place on the HUD, alike; script keeps the player's own FOV. A 4:3 view is drawn as the stock game
  draws it. `[ufront.AutoFOV]` (Engine/Config/README.md). XMP's HUD keeps its shape too: a scale container centred on
  the screen takes one scale for both axes and lays out on the viewport's size, its edges on the viewport's edges.
* **Conversations and speech in the game's language**: in a language other than `int` (`[Engine.Engine] Language`)
  a dialog folder is read from `Dialog/<language>/<folder>` when that holds dialog files, and each voice line from
  `Voice/<language>/<path>` when that file is there, else the English one (`Source/U2Dialog/Src/ImportDialog.cpp`,
  `Source/ALAudio/Src/ALAudioRetail.cpp`). In `int` the engine reads the English files alone, as the stock game.

## Building

```bash
cmake --preset native && cmake --build --preset native -j4          # build-native/unreal2-bin, ucc-bin
cmake --preset windows && cmake --build --preset windows -j4        # build-windows/unreal2.exe, ucc.exe (MinGW-w64)
python3 tools/msvcabi/build.py --retail --out build-retail-<name> Core Engine ...   # the stock-ABI DLLs
cd Android && ./gradlew :app:assembleRelease                         # the APK
cmake --preset wasm-perf && cmake --build --preset wasm-perf -j4    # the web engine (Emscripten), for the frontend's page
```

Prerequisites, presets, options and the Android details: [BUILD.md](BUILD.md).

## The stock-ABI build and the retail layout

The retail game is an older version of the source's engine: its DLLs keep their classes' functions and data in other
places than the XMP DLLs. `tools/msvcabi/build.py --retail` compiles with clang as Visual C++ 7 (the Microsoft C++
ABI, UNICODE, `wchar_t` as `unsigned short`, 4-byte packing, x87 math as the retail DLLs) against wine's Windows
headers and import libraries made from the retail game's own DLLs; lld links, with the source drop's Visual C++
libraries where the game has no source (Karma, RoQ, nvTriStrip, nvDXT, IFC). `Source/MsvcRt` is the part of Visual
C++'s runtime library the build brings itself. Every DLL the single-player game needs is built: `Unreal2.exe`,
`UCC.exe`, `Core`, `Engine`, `Fire`, `Legend`, `ParticleSystems`, `UI`, `U2`, `U2AI`, `U2Dialog` and Golem (`GlmLib`,
a hybrid over the stock DLL, and `GlmLibSA`, standalone).

```bash
tools/msvcabi/retail-swap-test.sh UCC.exe Core   # the level TutA exported with our parts, byte for byte as the untouched game exports it
tools/test/retail-goals.sh --reference           # once: the reference run (stock DLLs under our launcher)
tools/test/retail-goals.sh Core Fire U2AI        # the game with our parts: from start to control of the character, against the reference
```

`retail-goals.sh` drives the game with `tools/test/scenario.py` through `tools/test/scenarios/u2-goals.scn`
(attract mode, main menu, first level, dialogue choice, control) and compares every picture with the reference's
(`tools/test/goals-compare.py`). The scenario runs in real time, so a picture counts as the same scene below a limit
(8 % mean difference), not at zero. It runs our launcher with `-FLUSHLOG`: the scenario waits for log lines.

Where the truth about the retail layout comes from:

- Exported names (`tools/msvcabi/exports.py`) and virtual function tables (`vtables.py`, `tools/re/slots.py`) of the
  retail DLLs.
- `accessors.py`: the offsets of the members behind exported one-instruction accessors.
- `ucc layoutdump <out> <packages>` (ours, run inside the retail game): size and variable offsets of every class and
  struct as the running retail DLLs hold them (`analysis/layout/layout-retail.txt` in the work folder);
  `layout.py --compare` lists what differs from the XMP layout.
- Ghidra, headless: `tools/re/ghidra.sh import <dll>` analyses a stock binary once, `tools/re/decomp.sh <dll>
  <name | re:pattern | str:text | 0xaddress>...` prints functions as C. All of Ghidra's files stay inside the work
  folder.
- `build.py --retail --vtables <header> <stock dll> <package>` and `--layout <header> <layout dump> <package>`: the
  function tables (with signatures) and the data layouts our headers give, against the stock DLL and the running game,
  without linking anything.
- `ucc nativedump` with `tools/re/natives.py`: which function the running DLLs have behind every number of the script
  machine.

What clang needed where it is not Visual C++ (each is commented where it is): Microsoft-style assembly blocks with
reference parameters take their C paths (`ASM_REFS`); variable arguments are read in place (`GET_VARARGS`);
`-fno-lifetime-dse`, `-fno-delete-null-pointer-checks` and `-fasync-exceptions`; static variables of inline
functions exported under Visual C++ 7's block numbers; an `FString` passed through variable arguments gets its `*`
(`tools/dev/fix-fstring-varargs.py`); FEAST's node specializations name their id by line number.

## Checks

Both launchers take the test run (`Source/Engine/Inc/UnLaunchTest.h`): `-TESTRUN` fixes every tick at 1/30 s and the
random seed, `-TESTSHOTS=<ticks>` takes screenshots, `-TESTEXEC=<tick>:<command>` runs a console command,
`-TESTEXIT=<tick>` ends the run and logs the generator's next number. `tools/test/ab.py` gives two builds the same
test run on private Xvfb displays (`tools/test/xrun.sh`; a `.exe` under wine) and fails when a shot differs by more
than a threshold or when the two runs end on different random numbers; `tools/test/map-ab.sh` and `save-ab.sh` do the
same for retail maps and save games, stock DLLs against ours. When two runs that should match do not,
`-TESTRANDTRACE=<file>` writes the callers of every random number, and the first line where two traces differ names
the code that ran differently. BUILD.md "Checks" lists them all.

## What differs from the stock game natively

- **TCHAR is ANSI** (the retail DLLs are UNICODE; the package format reads both).
- **Random numbers** are the Microsoft C runtime's sequence on every target (`Source/Core/Src/UnAnsi.cpp`); Golem
  draws from the engine's generator, as the stock Core and GlmLib shared MSVCR70's.
- **Floating point**: the 32-bit presets compute on the x87 unit as the retail DLLs; `native-sse`, `native64` and
  Android compute with SSE2 or the ARM floating-point unit, so results differ in the last places.
- **Music** is U2Music's mix (44.1 kHz) of the DirectMusic containers, not DirectMusic's synthesizer.
- **No editor**: the native build does not build the Editor package.
- **64 bits**: the retail packages were compiled for 32-bit pointers; script ints that hold C++ pointers and Golem's
  data files need the LP64 work recorded in `docs/porting-record.md`.

## Tools

| Tool | Purpose |
|---|---|
| `tools/msvcabi/build.py` | the stock-ABI build; `--list` gives the native build its file lists |
| `tools/msvcabi/exports.py`, `objexports.py`, `vtables.py`, `accessors.py`, `layout.py`, `disasm.py` | the stock-ABI checks and readers |
| `tools/msvcabi/retail-dump.sh`, `retail-cpptext.py`, `retail-structs.py` | the retail class headers, layout dump and scripts, taken from the running game |
| `tools/msvcabi/retail-swap-test.sh`, `swap-test.sh` | our DLLs in a copy of the game: a level exported byte for byte (retail; XMP) |
| `tools/re/ghidra.sh`, `decomp.sh`, `slots.py`, `facts.py`, `natives.py`, `libnames.py` | the stock binaries read with Ghidra and compared with ours |
| `tools/test/retail-goals.sh`, `scenario.py`, `goals-compare.py`, `ab.py`, `map-ab.sh`, `map-ab-log.py`, `save-ab.sh`, `maps-export.sh`, `pkg-diff.py`, `xrun.sh` | the run checks |
| `tools/test/android-emu-start.sh`, `android-emu-env.sh` | the work folder's Android emulator: its AVD made, started on the GPU, stopped |
| `tools/test/android-emu-test.sh` | the APK on the Android emulator, one ABI: PASS when a map comes up |
| `tools/test/android-emu-run.sh`, `android-scenario.py` | a fixed-tick run on the emulator with its pictures; a scenario file played through adb (touches, keys) |
| `tools/dev/mkrun-u2.sh` | a native run tree of the retail game |
| `tools/dev/sync-android-ini.py` | `Engine/Config/android/` from the native inis (`--check`) |
| `tools/dev/merge-port.py`, `fix-bitfield-pack.py`, `tail-padding.py`, `wide-literals.py`, `fix-includes.py`, `fix-token-paste.py`, `fix-rc-paths.py`, `fix-fstring-varargs.py`, `xmp-virtual.py` | the source fixes of the import and the merges, repeatable |
| `tools/dev/d3d-parity.py` | where this engine's D3DDrv differs from UT2004's |
| `tools/dev/mkrun-xmp.sh`, `wine-shot.sh`, `tools/test/all.sh` | the XMP drop's run trees and checks |
| `tools/dist/package-windows.sh` | the retail game with our DLLs, for Windows |

## Status

The stock-ABI build replaces every DLL of the single-player game, and the game reaches all five goals on them under
wine. The native build compiles and links `unreal2-bin` and `ucc-bin` at 32 bits; the native runs, the 64-bit work
and the Android runs are in progress (`docs/porting-record.md`).

The web build runs the single-player game in the frontend's page on the GPU (WebGL through gl4es), with its music
and sounds; the frontend's E2E (`packages/e2e/unreal2-wasm-*.spec.js`) checks it, including fixed-tick runs against
the native game's random numbers (m01a, M08A2 and a combat with a Golem ragdoll end on the native numbers; TutA
parts from them, `docs/porting-record.md`, "Web").
