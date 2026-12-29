# Building engine-u2

The engine of the retail Unreal II single-player game, built two ways from one source:

- **the native build** (CMake): `unreal2-bin` and `ucc-bin` for Linux (32 and 64 bits), `unreal2.exe` and `ucc.exe`
  for Windows (32 and 64 bits, cross-compiled with MinGW-w64), `libUnreal2.so` for Android through the Gradle project
  in `Android/`, and the web loader `SDLLaunch.{js,wasm,data}` for the frontend's page (Emscripten). Every package is
  a static library linked into one program.
- **the stock-ABI build** (`tools/msvcabi/build.py --retail`): each package as its own DLL in the retail game's
  binary layout (clang as Visual C++ 7, 32 bits), to stand in for the game's stock DLLs under wine.

Game content is never in the tree; a run reads the game folder it starts in (the retail game: `<repo>/../retail` in
the work folder).

## Prerequisites

Package names are Ubuntu's.

```bash
# compilers and tools (CMake >= 3.21; Python 3 runs at configure time: the file lists come from build.py)
sudo apt install gcc g++ cmake make git python3

# the 32-bit presets (native, native-sse): GCC 14 or newer (CORE-MATH, "The native build"), an i386 multiarch sysroot
sudo dpkg --add-architecture i386 && sudo apt update
sudo apt install gcc-multilib g++-multilib
sudo apt install libc6-dev:i386 linux-libc-dev:i386 \
                 libx11-dev:i386 libxext-dev:i386 libxrandr-dev:i386 libxcursor-dev:i386 libxi-dev:i386 \
                 libxinerama-dev:i386 libxss-dev:i386 libxxf86vm-dev:i386 libxkbcommon-dev:i386 \
                 libgl1-mesa-dev:i386 libegl1-mesa-dev:i386 libgles2-mesa-dev:i386 \
                 libasound2-dev:i386 libpulse-dev:i386 libdbus-1-dev:i386 libudev-dev:i386
#   SDL2 and OpenAL Soft are built from source and probe for these; a missing one drops a backend.
#   native64: the same packages without :i386.

# the Windows presets (windows, windows64): MinGW-w64 with the posix thread model, and clang (CORE-MATH's functions
# at 32 bits, "The native build")
sudo apt install g++-mingw-w64-i686-posix g++-mingw-w64-x86-64-posix clang

# the stock-ABI build: LLVM with the x86 target, and wine's Windows headers and i386 import libraries
sudo apt install clang lld llvm libwine-dev

# the checks: wine, a private X display, input and screen capture, picture comparison
sudo apt install wine xvfb xdotool ffmpeg python3-pil

# Android (BUILD.md "Android")
sudo apt install openjdk-17-jdk cmake ninja-build adb google-android-cmdline-tools-19.0-installer \
  google-android-platform-36-installer google-android-build-tools-36.0.0-installer google-android-ndk-r28c-installer
#   the emulator checks: the emulator and an Android 11 x86_64 image (its ARM translation runs both ARM ABIs)
sudo apt install google-android-emulator-installer
sudo sdkmanager --sdk_root=/usr/lib/android-sdk 'system-images;android-30;google_apis;x86_64'
```

`tools/re` needs Ghidra (`$GHIDRA_HOME`, or the flatpak `org.ghidra_sre.Ghidra`). The web build needs the Emscripten SDK
5.0.7 (`EMSDK` in the environment; its cache, `EM_CACHE`, may be any writable folder) and Node.js 20 or newer
(`tools/web/emit-artifact-meta.mjs`); the page tools need a checkout of the frontend beside this repository (BUILD.md
"The web").

## The native build

```bash
cmake --preset native && cmake --build --preset native -j4
#   -> build-native/unreal2-bin, build-native/ucc-bin, build-native/libopenal.so (+ libopenal.so.1)
```

| Preset | Build folder | What |
|---|---|---|
| `native` | `build-native/` | Linux x86, 32-bit (`-m32`), float math on the x87 unit as the retail DLLs: the default |
| `native-sse` | `build-native-sse/` | `native` with SSE2 float math (`UE_FPMATH_SSE`): differs from `native64` only in the pointer width, the control arm of a 32/64 A/B |
| `native64` | `build-native64/` | Linux x86_64 (`UE_ALLOW_64BIT`) |
| `windows` | `build-windows/` | Windows x86, 32-bit (MinGW-w64 i686 cross), float math on the x87 unit: `u2xmp.exe` (`unreal2.exe` for the retail game), `ucc.exe`, `OpenAL32.dll` |
| `windows64` | `build-windows64/` | Windows x86_64 (MinGW-w64 x86_64 cross, `UE_ALLOW_64BIT`; LLP64) |

Every preset is `RelWithDebInfo` with the Unix Makefiles generator; `cmake --list-presets` lists them. The programs
are at the top of the build folder: `unreal2-bin` (the game: SDL2Drv, OpenGLDrv, ALAudio) and `ucc-bin` (the
commandlets, headless). They carry the RUNPATH `.` and nothing else, and find `libopenal.so.1` beside them in
`System/`. On Windows they are `u2xmp.exe` (`unreal2.exe`) and `ucc.exe` with `OpenAL32.dll` beside them
("Windows").

What the build compiles: `U2_RETAIL` for every file and never `U2_STOCK_ABI` (README.md); the packages Feast, GlmLib
(Golem's standalone set), Core, Engine (with `Src/Retail`), Fire, IpDrv, UWeb, Legend, ParticleSystems, UI, U2, U2AI,
U2Dialog, the client SDL2Drv, OpenGLDrv, ALAudio (and GL4ESDrv on Android), with U2Music (`Thirdparty/U2Music`) in
place of DirectMusic. Each package's sources are `tools/msvcabi/build.py --list <Package>` (`cmake/U2Package.cmake`):
the stock-ABI build's list without what only the stock layout needs, plus the native platform files. A change to
build.py or to a project file makes CMake read the lists again. Every package is linked whole
(`-Wl,--whole-archive`) and the program exports its symbols (`-Wl,-export-dynamic`): classes register themselves,
and a package is found by its `GLoaded<Package>` symbol.

### Options

| Option | Default | Effect |
|---|---|---|
| `UE_ALLOW_64BIT` | OFF | x86 builds x86_64 instead of `-m32` (`native64`). `UE_PTR_BYTES` is the width the build produces. |
| `UE_FPMATH_SSE` | OFF | 32-bit x86: `-msse2 -mfpmath=sse` (`native-sse`). |
| `UE_BUNDLED_OPENAL` | ON | Linux: build OpenAL Soft (EAX on) and put `libopenal.so` and `libopenal.so.1` beside the programs; OFF loads the system's. |
| `UE_ANDROID_ARM64_NOSIMD` | OFF | Android arm64-v8a, for the emulator only: `-march=armv8-a+nosimd` for every module (Gradle's `-Parm64NoSimd`, "Android"). |
| `U2_GAME` | `xmp` | the game: `xmp` (Unreal II XMP as the Community Edition 2.0 has it, build 7710: XMP's code, the `#else` branches of `U2_RETAIL`, and the projects' own file lists, `build.py --list --xmp`, with the Vehicles package; the programs are `u2xmp-bin` and `ucc-bin`, which links XMP's whole Editor) or `retail` (the single-player game, `U2_RETAIL`: `unreal2-bin`). |
| `U2_KARMA_TRACE` | OFF | `unreal2-bin` logs every call the engine and Golem make into Karma (`-KARMATRACE=<file>`; `Source/KarmaTrace`, every reference to a traced function linked through `-Wl,--wrap`), and `karma-replay` is built: `tools/test/karma-trace`. The wine build's `Unreal2.exe` has the switch always (it detours the stock DLLs' Karma). |
| `U2_DEPS_DIR` | `<repo>/../deps` | local checkouts of the fetched libraries (below). |
| `KARMA_DECOMP_GIT_REPOSITORY`, `KARMA_DECOMP_GIT_TAG` | `10-p/metoolkit-karma-decomp`, a pinned commit | the recovered Karma (a branch name follows that branch). |
| `OPENALSOFT_GIT_REPOSITORY`, `OPENALSOFT_GIT_TAG` | `10-p/openal-soft-web`, `ufront/web` | OpenAL Soft. |
| `GL4ES_GIT_REPOSITORY`, `GL4ES_GIT_TAG` | `10-p/gl4es`, `ufront` | gl4es. |
| `CORE_MATH_GIT_REPOSITORY`, `CORE_MATH_GIT_TAG` | `gitlab.inria.fr/core-math/core-math`, a pinned commit | CORE-MATH, the program's correctly rounded double-precision functions. |

### Fetched libraries

SDL2 (`libsdl-org/SDL`, `release-2.32.x`; static on Linux, `libSDL2.so` on Android), OpenAL Soft (shared, loaded by
ALAudio at run time, never linked), gl4es (static; linked only by GL4ESDrv, so only on Android), the recovered
Karma (`metoolkit_decomp::all`) and CORE-MATH (below) are FetchContent'd into `build-*/_deps/`. A library with a
checkout in `U2_DEPS_DIR` (folders `SDL2`, `openal-soft-web`, `gl4es`, `metoolkit-karma-decomp`, `core-math`, and
gl4es's own `astc-encoder`, `etcpak`) is taken from there, so a configure needs no network when the folder is
complete; `-DFETCHCONTENT_SOURCE_DIR_<NAME>=<dir>` names one checkout explicitly.

CORE-MATH (`gitlab.inria.fr/core-math/core-math`, MIT) gives the program its double-precision `sin`, `cos`, `sincos`,
`tan`, `asin`, `acos`, `atan`, `atan2`, `exp`, `log` and `pow`, correctly rounded: the object library `u2_libm` (each
function's own `src/binary64/<function>/<function>.c` and `Source/Libm/Src/Libm.c`, which defines the C library's names
on them, hidden) is linked into every program, so Core's `appSin` and the others, Golem and the recovered Karma compute
the same numbers on Linux, Windows, Android and the web. The stock game computes these on the x87, whose results round
to the correctly rounded ones but for rare double roundings; glibc, bionic and musl each round some of them otherwise.
The functions compute with a 128-bit integer, which GCC has at 32 bits from version 14 on, and MinGW-w64's is 13: the
`windows` preset compiles them with clang for the same target (`u2_libm` is a static library there), and `Libm.c` gives
MinGW-w64's C runtime the C23 `roundeven` they call and a `sincosf` of its own (MinGW-w64's shares an object with its
`sincos`).

### Karma

The retail game's physics (Golem's ragdolls, the engine's Karma actors) is MathEngine's Karma 1.2. The native build
links the recovered portable C (`10-p/metoolkit-karma-decomp`), with `WITH_KARMA=1` and `ME_FORCE_CDECL=1` for every
module and the fetched repository's `metoolkit/include` as the SDK headers; the recovered C is compiled at `-O0`
natively (GCC's `-O2` miscompiles two of its matrix loops). Engine and Golem share one copy. Golem's ragdoll joints are
the recovered Karma's `MdtSkeletalGlm` (`GLM_KARMA_SKELETAL_GLM`, root `CMakeLists.txt`): GlmLib.dll links its own
revision of Karma's skeletal joint, which keeps the sine and cosine of each half limit angle where the SDK's keeps
the cosine, and that repository carries it beside the SDK's. The stock-ABI build links the SDK's Visual C++
libraries from `Thirdparty/metoolkit`, which have the SDK's revision only.

The recovered sources are generated: a defect in them is fixed in that repository's generator and passes its gates,
and this build pins the revision that has the fix (`KARMA_DECOMP_GIT_TAG`); the fetched source is built as it is. The
pinned revision is on that repository's `xmp-vehicles` (its `main` with the convex hull XMP's meshes need and the
vehicle gates) and carries the generator repairs for the Karma code Unreal II runs and UT2004 does not (McdSpace's axis-sort broadphase, `MdtWorldStep`'s partitioning, Karma's own contact group handler,
and the calls through untyped function pointers that a wasm build checks).

### Audio and music

ALAudio plays through OpenAL Soft (`10-p/openal-soft-web`): on Linux `libopenal.so.1` beside the program, on Android
`libopenal.so` in the APK (OpenSL ES), on Windows `OpenAL32.dll` beside the program, OpenAL Soft's official build of
the release the fork is based on (`cmake/OpenALMingw.cmake`), whatever the inis' `UseDefaultDriver` says (the games'
own `DefOpenAL32.dll` is OpenAL 1.0). It is loaded when the audio device starts, after the engine's allocator
exists. `[ALAudio.ALAudioSubsystem] UseHRTF` (off when absent) asks OpenAL Soft for HRTF, or for none, when ALAudio
makes its context; the log says what was asked and what the library did (`ALAudio: HRTF is ACTIVE`). The game's DirectMusic music (`Music/*.con`) plays through U2Music (`Thirdparty/U2Music`), a portable player
of the containers' scripts, segments and waves, fed to ALAudio as a stream (`U2_PORTABLE_MUSIC=1` on Engine).

### Render devices

| Device | Built | What |
|---|---|---|
| `OpenGLDrv.OpenGLRenderDevice` | Linux, Windows | OpenGL 1.3 fixed function plus extensions, on the retail render interface (Golem meshes drawn as the stock D3DDrv draws them) |
| `GL4ESDrv.GL4ESRenderDevice` | Android, web | the same renderer on OpenGL ES 2.0 through gl4es: a subclass of OpenGLDrv's device that binds only the context and the entry points (`Source/GL4ESDrv`); on the web the viewport's WebGL 2 context (gl4es's OpenGL ES 3 back end) |
| `OpenGL4Drv.OpenGL4RenderDevice` | every target | OpenGL 4.1 core, OpenGL ES 3.0 (Android, or `UseOpenGLES=True` on the desktop) and WebGL 2 without gl4es: every pass is a GLSL program made from the material's stages, the general one of the mode until the driver has built the pass's own in the background (`Source/OpenGL4Drv/Inc/OpenGL4Programs.h`). `UseGeneralShader=True` in the device's ini section draws with the general one only; `-UFRONTLOG` logs what is built. DXT textures go to the GPU as they are where it has S3TC, else transcoded to ASTC 4x4 or ETC2 as gl4es does (`Source/OpenGL4Drv/Src/GL4Transcode.cpp`, with the encoders of gl4es's `texencoders` library), else decompressed. Terrain layers are blended in one pass: `ATerrainInfo::GenerateMergedPasses` groups the triangles by the layers they show and `SetTerrainLayers` blends up to four bitmap layers in one program; triangles whose layers few others share have a pass for each layer, as the other devices give every triangle |

### The launcher

`unreal2-bin` (`Source/SDLLaunch`) reads `Unreal2.ini` and `User.ini` and writes `Unreal2.log` in its folder, as
`Unreal2.exe` does. With the game's own inis it replaces the Windows devices they name: `WinDrv.*` by
`SDL2Drv.SDL2Client`, a `D3DDrv.*` render device by `OpenGLDrv.OpenGLRenderDevice`, and writes that back to
`Unreal2.ini` (`-NoReplaceViewport`, `-NoReplaceRenderDevice` keep the ini's). `-ini:<File>:[<Section>]:<Key>=<Value>`
sets a config value at start (`[Engine.Engine] Language` too: the log's `Language:` line names the one in use); `-FLUSHLOG` writes every log line at once; `-UFRONTLOG` adds the diagnostic lines (the render device's information at every change of resolution, its gamma path, AutoFOV's `[AutoFOV]` lines); `-OPENGLRENDERER` (Linux, Windows) `-GL4ESRENDERER`
(Android, web) or `-OPENGL4RENDERER` selects that render device for the run. Its console commands (`Src/SDLLaunchCommands.cpp`, the
frontend engines' set): `WHEREAMI`, `TELEPORT <x> <y> <z> [<yaw> [<pitch>]]` (the local player of a standalone game)
and `FPSLOG [<seconds>]` (`[Engine.GameEngine] FpsLogSeconds`: the frame rate in the log), and on the web `FLUSHCONFIG` (the inis written out now), from the page or typed on the game's console (Tab, or `~`; SDL2Drv's viewport asks the launcher first, `GSDL2ProgramExec`): `WHEREAMI` prints the position and view that `TELEPORT` takes back. The test run of `Source/Engine/Inc/UnLaunchTest.h`
(`-TESTRUN` with `-TESTSHOTS=`, `-TESTEXEC=`, `-TESTEXIT=`, `-TESTCAMERA`, `-TESTPAWN=`, `-TESTPROBE=`, `-TESTTRACE=`,
`-TESTRANDCHECK`, `-TESTRANDTICKS=`, `-TESTRANDTRACE=`; the header describes each) runs the same in both launchers
(`-TESTREALTIME`, natively only, keeps the fixed ticks to the wall clock's pace for a network game). The default inis the engine starts from are in `Engine/Config`
([Engine/Config/README.md](Engine/Config/README.md)); a `User.ini` without the game pad's bindings gets the `Joy` keys
of `DefUser.ini`'s `[Engine.Input]` it lacks at the start.

### Game pads

SDL2Drv reads game pads through SDL's game controllers on every target (`Source/SDL2Drv/Src/SDL2Viewport.cpp`): one
pad, the first connected, opened and closed as pads come and go; `[SDL2Drv.SDL2Client] UseGamepad` (on by default,
read every tick) turns pads off. In play the pad gives keys of the game's `EInputKey` (XMP's `JoyX` and `JoyY` are
0xF0 and 0xF1, the retail game's 0xE0 and 0xE1), which the default user ini's `[Engine.Input]` binds
(`Engine/Config/DefUser.ini`; XMP's `Engine/Config/xmp/DefUser.ini`):

| Control | Key | `DefUser.ini` | XMP's `xmp/DefUser.ini` |
|---|---|---|---|
| left stick | `JoyX` (right), `JoyY` (forward) | `Axis aStrafe`, `Axis aBaseY`, `SpeedBase=300`: full tilt is the movement keys' speed | the same axes, `SpeedBase=24000`: the movement keys' axis (their `Speed=1200` held, times 20), so full tilt is their speed |
| right stick | `JoyU` (right), `JoyV` (up) | `Axis aTurn`, `Axis aLookUp`, `SpeedBase=300`: 253 degrees a second at full tilt | the same axes, `SpeedBase=1500`: 250 degrees a second at full tilt (the default field of view) |
| RT, LT | `Joy1`, `Joy3` | Fire, AltFire | the same |
| A, B, X, Y | `Joy2`, `Joy4`, `Joy5`, `Joy6` | Jump, Duck, Use, Reload | the same |
| Back, L3, R3 | `Joy7`, `Joy8`, `Joy9` | the objectives (`SendEvent ToggleObjectives`), Walking, CenterView | the scores (`SendEvent ToggleScores`), Sprint, `ToggleBehindView \| ToggleVehicleView` |
| LB, RB | `Joy11`, `Joy12` | `PrevWeapon \| ZoomIn`, `NextWeapon \| ZoomOut` | the same |
| Start | Escape | the menus (`SendEvent ShowMenus`); it skips a cut-scene | the menus; it skips the intro |
| D-pad up, right, down, left | 1, 2, 3, 4 | the keyboard's weapons (`SwitchWeapon`), and a conversation's numbered choices | the keyboard's weapons (`SwitchWeapon 1` to `4`) |

The sticks are read from the pad's state every tick. The retail game's are sent as rates (the tick's `DeltaSeconds`
times the stick); XMP's are positions (`UInput::DirectAxis`, as XMP's WinDrv gives a joystick's), which XMP's `Axis`
command makes `SpeedBase` times the stick for the tick (`Source/Engine/Src/UnIn.cpp`). The move stick has a radial
dead zone of 0.12 and gives its direction at full length out of it, so the player sets off at once; with
`PadTiltSpeed` (True) the tilt past the dead zone is that share of the pawn's full speed (`APawn::calcVelocity`,
`GMoveStickPawn`), and without it a tilt less than `PadWalkTilt` (0.5) walks; the look stick is rescaled from
each axis's dead zone. While a menu is up (the console draws no world, or the
level is paused) the left stick moves the menu's cursor (across the screen in `PadCursorSeconds`, 2), A and RT click,
LT is the right mouse button and B is Escape. On the web the press that made the browser list the pad is given to the
game as a tap. Natively, `VIRTUALPAD ATTACH | DETACH | BUTTON <name> <0|1> | AXIS <name> <value>` drives an SDL
virtual pad (SDL's button and axis names; axes -32768 to 32767, triggers 0 to 32767), so a test run checks the pad
with `-TESTEXEC=`. A user ini keeps the `Joy` keys it has (the launcher adds only those it lacks): the Community
Edition's own `User.ini` has every one of them, bound for DirectInput's joystick (`JoyY` inverted, `JoyV` turning,
`JoyU` empty), which the pad's sticks do not follow: native run trees (`tools/dev/mkrun-xmp.sh`) take XMP's
`DefUser.ini` as their `User.ini`, and the web and Android make `User.ini` from it.

### Run trees

XMP (`U2_GAME=xmp`):

```bash
tools/dev/mkrun-xmp.sh xmpce-native native        # <repo>/../run/xmpce-native, from the game folder $U2_XMP_GAME
cd ../run/xmpce-native/System && ./u2xmp-bin XMP-Garden -windowed
./ucc-bin verifyclasses
```

`mkrun-xmp.sh <name> native [<build dir>] [--link]` links the game folder's content folders and `System` files
(`<work>/xmp-assets`: the Community Edition's `Game`, build 7710, which XMP's code follows, with the bot package and
RaptorRace over it, unless `$U2_XMP_GAME` names another), copies its
inis with the native renderer and the windowed start (the programs put the SDL2 client in the Windows client's
place when they start, with that section's settings), copies the build's programs and `libopenal.so.1` beside them,
and, when the game folder has no `Packages.md5` (the packages' checksums the engine reads at start, which the
Community Edition's installer writes), writes one with `ucc-bin mastermd5 -c '*.u'` (the tree's own `ucc-bin`, else
`$U2_XMP_UCC` or the first native build's: every kind of tree gets one); `msvcabi`, `prebuilt`
and `swap <Dll>...` make trees of the stock-layout build, of the game's own binaries, and of the game's binaries with
some of ours (its header). `$U2_XMP_ADDONS` names folders laid out as a game folder whose files go over the game's,
such as a mod (their script packages are offered to clients as `ServerPackages`). A run tree is for tests: its
servers do not announce themselves to the internet master servers (`DoUplink=False`; `$U2_XMP_UPLINK=1` keeps the
game's own setting), and the game's first-run prompt (update the list of master servers), which no scripted input
answers, is answered in the tree's own settings (`MyU2XMP.ini`: `[Intro.MegaMonkey] RunOnce=True`).

The retail game (`U2_GAME=retail`):

```bash
tools/dev/mkrun-u2.sh build-native native         # <repo>/../run/native: content and System linked, inis copied, programs beside it
cd ../run/native/System && ./unreal2-bin TutA -windowed
./ucc-bin verifyclasses
```

`mkrun-u2.sh <build dir> <name> [--link]` links the retail game's content folders (`<repo>/../retail`, or
`$U2_RETAIL_GAME`) and the files of its `System/`, copies its inis (`Unreal2.ini` and `User.ini` made from `Default.ini`
and `DefUser.ini` when the game folder has none, as the engine makes them) and puts the build's programs and
`libopenal.so.1` beside them (`--link` links them instead). Its header says which ini values it changes for comparable
pictures.

### Windows

```bash
cmake --preset windows && cmake --build --preset windows -j4       # build-windows/u2xmp.exe, ucc.exe, OpenAL32.dll
cmake --preset windows64 && cmake --build --preset windows64 -j4   # build-windows64/
```

The MinGW-w64 cross build uses `cmake/toolchain-mingw-w64.cmake` (the presets select it with the `posix` thread
model, which the engine's threads need); it is the native build with Windows' arms: no `LINUX`, `UnUnix.cpp` as the
platform layer (its `_WIN32` parts: LoadLibrary and GetProcAddress, the crash report), SDL2 static with its
Windows backends, and the C++ runtime and winpthread linked statically. Golem takes its platform layer
(`GlmPlatform.cpp`) as on Linux: the stock GlmLib.dll's Win32 calls (plug-in DLLs, message boxes, the module list)
are the stock-ABI build's alone. The programs import system DLLs only:
`OpenAL32.dll`, OpenAL Soft's official prebuilt DLL (fetched by `cmake/OpenALMingw.cmake`), is loaded when the audio
device starts. The client (`u2xmp.exe`, or `unreal2.exe` for the retail game) is a Windows-subsystem program (no
console window); it reads its inis and writes its log as on Linux (`U2XMP.ini`, `U2XMP.log`), and sets the x87 to
53-bit precision as the stock game ran (MinGW-w64's start-up code leaves 64).
`ucc.exe` is a console program; it exports its names (`-Wl,--export-all-symbols`: `verifyclasses` looks a class's
C++ up by name) and has no `nativedump`; XMP's Editor in it has no expat (MinGW-w64 has none):
`Thirdparty/expat/expat_none.c` stands in, and the shader XML import logs a parse error. `ucc.exe server XMP-Garden`
runs the dedicated server, and Ctrl-C (a SIGINT to the wine process) ends it cleanly. To run a build, copy the three
files into the game's `System/` (or extract a release archive, "Release archives").

## The stock-ABI build

```bash
python3 tools/msvcabi/build.py --retail --out build-retail-<name> Core Engine Fire Legend ParticleSystems UI U2 U2AI U2Dialog UCC Launch GlmLibSA
#   -> build-retail-<name>/<Package>.dll, UCC.exe, Unreal2.exe
```

clang compiles as Visual C++ 7 (the Microsoft C++ ABI, UNICODE, 4-byte packing, x87 math), lld links against import
libraries made from the retail game's own DLLs and the source drop's Visual C++ libraries (Karma, ...), each package
a DLL with the stock DLL's exported names. `--retail` defines `U2_RETAIL` and `U2_STOCK_ABI`. Golem is built twice:
`GlmLib` (a hybrid that forwards every export to the stock DLL and jumps from the stock address of each function
written to ours, `GLM_HYBRID`) and `GlmLibSA` (standalone). `U2_PORTABLE_MUSIC=1` in the environment links U2Music into
Engine.dll in place of DirectMusic. Always give `--out` a folder of your own.

| Command | What |
|---|---|
| `build.py --retail --out <dir> --files 'A.cpp,B*.cpp' <Package>` | compile only those sources, link nothing |
| `build.py --list <Package>` | the native build's sources and include folders of one package (what CMake reads) |
| `build.py --retail --vtables <header> <stock dll> <Package>` | the virtual tables and signatures our headers give, against the stock DLL (`--namespace GLM` for Golem) |
| `build.py --retail --layout <header> <layout dump> <Package>` | the data layouts against the running retail game's dump (`ucc layoutdump`) |
| `build.py --retail --record <header> <Class> <Package>` | where the headers put one class's members |
| `tools/msvcabi/exports.py <ours.dll> <stock.dll> [--list]` | stock exports ours lacks |
| `tools/msvcabi/objexports.py <obj dir> <stock.dll> [--match RE]` | the same before a DLL can link |
| `tools/msvcabi/vtables.py`, `accessors.py`, `layout.py`, `disasm.py` | virtual tables read from a DLL; member offsets from exported accessors; layout dumps compared; a stock function disassembled with its calls named |
| `tools/msvcabi/retail-dump.sh` | the retail game's own exporter writes `Source/<Package>/Inc/Retail/<Package>Classes.h`, the layout dump and the script source |
| `tools/msvcabi/retail-swap-test.sh <part>...` | our parts in a copy of the game: UCC exports a level as text, byte for byte the stock game's |
| `tools/re/ghidra.sh`, `decomp.sh <dll> <name\|re:regex\|str:text\|0xaddr>` | Ghidra's headless analysis of a stock binary; its functions as C |
| `tools/re/slots.py <dll> <Class>`, `facts.py`, `natives.py`, `libnames.py` | a stock class's virtual table with signatures; stock vs our functions compared; script natives named; Karma's functions named inside a stock DLL |
| `tools/dist/package-windows.sh [<commit>]` | the retail game with our DLLs, for Windows |

## Checks

| Check | What |
|---|---|
| `tools/test/retail-goals.sh <part>...` (`--reference` once) | the five goals (attract mode, main menu, first level, dialogue choice, control) on the retail game with our parts under wine, every picture against the reference run (`goals-compare.py`, limit 8 %) |
| `tools/test/scenario.py <System> <program> <out> tools/test/scenarios/u2-goals.scn -- <args>` | the same scenario on any run tree; natively `unreal2-bin` with `-windowed -nosound -FLUSHLOG` |
| `tools/test/ab.py <out> <map> --a <System>:<program> --b <System>:<program>` | two builds in the same test run, pictures and the final random number compared |
| `tools/test/map-ab.sh <Map>...`, `save-ab.sh`, `maps-export.sh` | stock DLLs against ours: maps at fixed ticks, saving and loading, every map exported |
| `tools/test/pkg-diff.py <a> <b>` | two packages (save games) compared table by table |
| `ucc-bin verifyclasses [DUMP=<file>]` | the C++ layouts of the native classes against the game's script packages; `DUMP=` writes the script layouts, which `tools/dev/layout-check.py` compares with the program's DWARF (`tools/dev/dwarf-layouts.py`) |
| `tools/dev/sync-android-ini.py --check` | `Engine/Config/android/` is the native set with its Android differences |

The private displays (`tools/test/private-display.sh`) draw on the GPU: a rootful Xwayland on the desktop where a
Wayland session runs (`U2_DISPLAY=gpu`); else a nested KWin with a virtual framebuffer, whose Xwayland listens on the
display the caller names (`U2_DISPLAY=kwin`, `tools/test/kwin-display.py`), for a machine whose desktop has no output
to pace frames by (there a rootful Xwayland presents about one frame a second). `U2_DISPLAY=egl` runs a native program
with no X display at all, drawing through EGL's device platform (SDL's offscreen driver; not for wine);
`U2_DISPLAY=soft` is Xvfb with software GL.

`tools/test/xrun.sh <System> <seconds> <program> [args]` runs anything on a private Xvfb display (a `.exe` under
wine, `WINEPREFIX` default `<repo>/../.cache/wine`).

## Android

`Android/` is a Gradle/NDK project (Android Gradle plugin 9.4.0, Gradle 9.6.0 through the wrapper) whose
`externalNativeBuild` is this repository's root `CMakeLists.txt` (`targets SDLLaunch u2_android_bridge OpenAL`), built
for `armeabi-v7a`, `arm64-v8a` and `x86_64` in one APK. The APK holds the engine (`libUnreal2.so`, `SDL_main` in
`Source/SDLLaunch/Src/SDLLaunchAndroid.cpp`), `libSDL2.so`, `libopenal.so`, the process set-up bridge
(`libu2_android_bridge.so`), `libc++_shared.so` and the Android inis; the game folder stays on the device's storage.
It needs platform 36 (`compileSdk`; `targetSdk` 34, `minSdk` 24), build-tools 36.0.0, NDK 28.2.13676358 and CMake
4.1.2 or newer; Ubuntu's packages (Prerequisites) install the SDK parts into `/usr/lib/android-sdk`, and
`local.properties` names it and the distribution's CMake:

```bash
printf 'sdk.dir=/usr/lib/android-sdk\ncmake.dir=/usr\n' > Android/local.properties
cd Android
./gradlew :app:assembleRelease     # -> app/build/outputs/apk/release/app-release.apk (assembleDebug: debuggable)
#   -PabiOnly=<abi>[,<abi>]  only those ABIs (each ABI's native build is the whole engine)
#   -Px86abi                 also 32-bit x86 (a pointer-width control on an x86_64 emulator image; not for shipping)
#   -Parm64NoSimd            arm64-v8a without AdvSIMD (UE_ANDROID_ARM64_NOSIMD): for the emulator only
#   -PnativeJobs=<n>         at most n compiles at a time in each ABI's native build (a Ninja job pool)
#   -PnativeDebug            the engine at the Gradle variant's own build type (-O0 for debug)
#   -Psdl2Dir=<dir>          a local SDL2 checkout (or SDL2_SOURCE_DIR)
#   -PkarmaDir=<dir>         a local metoolkit-karma-decomp checkout (or KARMA_DECOMP_DIR)
#   -Pgl4esDir=<dir>         a local gl4es checkout (or GL4ES_SOURCE_DIR)
#   -Pu2Game=<xmp|retail>    the game (default: the root CMakeLists' U2_GAME, xmp on this branch)
```

- The game: the root CMakeLists' `U2_GAME`, passed to it, with its own app: application id (`com.unreal2.xmp` for XMP,
  `com.unreal2.android` for the retail game, so both install side by side; the Java classes keep the namespace
  `com.unreal2.android`), name, game folder and log tag (`U2XMP`, `Unreal2`: `U2_GAME_NAME`, `Source/Core/Inc/UnBuild.h`,
  `BuildConfig.GAME_NAME`), the settings "Copy settings and saves" writes back (XMP: `System/U2XMP.ini`,
  `System/User.ini`, `System/MyU2XMP.ini`, `System/MyUser.ini`; retail: `System/Unreal2.ini`, `System/User.ini`,
  `Save/`) and its Android inis (`Engine/Config/xmp/android/`, `Engine/Config/android/`). Below, `<game>` is the game's
  name and `<id>` its application id.

- Signing: every variant is signed with the key the Gradle property `ueAndroidSigning` names, a properties file kept
  outside the repository (`storeFile`, `storePassword`, `keyAlias`, `keyPassword`), set in the Gradle home's
  `gradle.properties` or as `UE_ANDROID_SIGNING`. One key signs every release of the owner's ports, so each APK
  installs over the last; without the property the build uses the debug key.
- The Gradle daemon runs on an installed JDK 17 (`gradle/gradle-daemon-jvm.properties`). `GRADLE_USER_HOME` and
  `ANDROID_USER_HOME` say where Gradle and the Android plugin keep their files; the work folder keeps them in
  `<repo>/../.cache/gradle` and `.cache/android-user`, so the build writes nothing outside it. The SDK in
  `/usr/lib/android-sdk` is read-only: a part the plugin would download fails the build with its name.
- SDL2: one checkout for SDL's C library (handed to the root CMakeLists as `FETCHCONTENT_SOURCE_DIR_SDL2`) and SDL's
  Java classes (`SDLActivity`, compiled from its `android-project` sources), so the two always match: `-Psdl2Dir`, else
  `U2_DEPS_DIR`'s `SDL2` (`<repo>/../deps/SDL2`), else `release-2.32.x` cloned once into `Android/build/SDL2`.
- The engine is built `RelWithDebInfo` in every variant, with the NDK's clang and engine-ut2004's leniency
  (`-fdelayed-template-parsing -Wno-writable-strings -Wno-reserved-user-defined-literal
  -Wno-incompatible-pointer-types`). No `ucc-bin`. clang refuses a cast of a pointer to a smaller integer, which
  GCC's `-fpermissive` only warns about: arm64-v8a and x86_64 build once the LP64 work has removed the engine's
  pointer-to-integer truncations and Engine's declarations of Golem's functions (`Engine/Inc/Retail/GlmLib.h`) take
  Golem's 32-bit integer type (`docs/porting-record.md`, "64-bit"); armeabi-v7a builds as it is.
- arm64-v8a is the NDK's `armv8-a` with AdvSIMD, as a device runs it. The emulator is the exception: its ARM
  translation (`libndk_translation`) has no AdvSIMD scalar float-to-integer conversion (`fcvtzs Sd, Sn`), which clang
  emits for float round trips, so a device build stops there (SIGILL). `-Parm64NoSimd` builds arm64-v8a for the
  emulator with `-march=armv8-a+nosimd` (`UE_ANDROID_ARM64_NOSIMD`; astc-encoder and pffft take their scalar code) and
  marks the APK's version name `-arm64nosimd`; `tools/test/android-emu-test.sh` runs arm64-v8a only from such an APK.
  The check of an emulator build: every `.so` of the APK has none,
  `llvm-objdump -d <so> | grep -cE 'fcvt[zmnpa][su]\s+[sd][0-9]+, [sd][0-9]+'` is 0. armeabi-v7a and x86_64 need
  nothing.
- The game's Android inis (generated by `tools/dev/sync-android-ini.py`, `--game xmp` for XMP's) are in the APK
  (task `u2SystemOverlay`) and installed into the game folder's `System/` before every start, each only where it
  differs.
- The game folder is a folder `<game>`: XMP's `U2XMP` holds XMP's game folder (`System/`, `Maps/`, `Textures/`, ...:
  the Community Edition's, with the bot package's and RaptorRace's files over it), the retail game's `Unreal2` its tree (`System/`, `Maps/`,
  `textures/`, `Sounds/`, `Music/`, `Voice/`, ...; `directx9c/` is not needed). The engine reads it in place: the JNI bridge
  (`Android/app/src/main/cpp/android_bridge.cpp`) sets `U2_ANDROID_BASEDIR` to its `System/` and changes directory
  there, and `appBaseDir()` (`Source/Core/Src/UnUnix.cpp`) reads it. The launcher (`MainActivity`) offers the app's
  internal copy (`/data/data/<id>/files/<game>`, made from a folder chosen with Android's folder picker) or the
  folder in place (`Android/data/<id>/files/<game>` without permission, `/sdcard/<game>` or an SD card's `<game>` with
  All files access). "Copy settings and saves" writes the game's settings (above) back to the chosen folder. Its renderer selection, "The game's choice" or GL4ES, adds
  `-ini:System:[Engine.Engine]:RenderDevice=GL4ESDrv.GL4ESRenderDevice` for the second. `GameActivity` runs in the
  process `:game`, landscape, and passes `-CPUSPEED=3000` (ARM has no time-stamp counter; the leading `-` keeps it
  from being taken for the travel URL, so a start without a map opens the default one). The engine starts once per
  process: when the game ends (its Quit, the console's `quit`), `GameActivity.onDestroy` ends `:game` too, so the next
  start runs in a fresh process.
- The log goes to logcat (tag `<game>`; stdout and stderr as `<game>-stdio`, the bridge as `<game>Bridge`) and to
  `System/<game>.log`: `adb logcat -s U2XMP U2XMP-stdio U2XMPBridge SDL`. `adb shell setprop debug.unreal2.nofault 1`
  (both games) leaves hardware faults to Android's crash reporter (a tombstone, `adb logcat -s DEBUG`).
- An engine command line from adb goes to the launcher (`GameActivity` is not exported), whose countdown then starts
  the game:

  ```bash
  adb shell am start -n com.unreal2.xmp/com.unreal2.android.MainActivity --es com.unreal2.android.ARGS 'XMP-Garden -FLUSHLOG'
  adb shell am start -n com.unreal2.android/.MainActivity --es com.unreal2.android.ARGS 'TutA -FLUSHLOG'
  ```

- The emulator checks, all on the work folder's emulator (`tools/test/android-emu-env.sh`, sourced by each, keeps its
  AVD and files in `<repo>/../.cache` and points adb at it alone: serial `emulator-5582`; `U2_EMU_PORT` and
  `U2_EMU_DISPLAY` give another), for the game `U2_GAME` names (default the root CMakeLists', as the Gradle build's:
  its app, game folder, log tag and first map, `XMP-Garden` or `TutA`):

  ```bash
  tools/test/android-emu-start.sh                     # creates the AVD u2-x86_64 if missing, starts it, waits for the boot
  U2_GAME=retail tools/test/android-emu-test.sh ../retail arm64-v8a 240  # install as one ABI, push the game once, TutA
  U2_GAME=xmp APK=Android/app/build/outputs/apk/debug/app-debug.apk tools/test/android-emu-test.sh ../web-assets/xmp x86_64 120
  U2_GAME=retail tools/test/android-emu-run.sh m01a-x86_64 600 m01a.un2 -nosound -TESTRUN -TESTEXIT=1805 -TESTSHOTS=150,450,900,1800
  U2_GAME=retail tools/test/android-scenario.py ../run/android-emu/goals tools/test/scenarios/u2-goals-android.scn -- -nosound
  tools/test/android-emu-start.sh stop                # adb emu kill, then its display
  ```

  `android-emu-start.sh` makes the AVD from the SDK's `system-images;android-30;google_apis;x86_64` (a Pixel 5, 4 GB,
  4 cores, no SD card image, a hardware keyboard, cold boots) and runs it on a private rootful Xwayland
  (`private-display.sh`, the GPU: `-gpu host`). The image's ARM translation (`libndk_translation`) runs the armeabi-v7a
  and arm64-v8a libraries several times slower than x86_64. `android-emu-test.sh <game folder> <abi> [seconds] [map]
  [switches]` installs the APK as one ABI, pushes the game folder once to `/sdcard/Unreal2`, starts a map and judges
  the log (its header says how). `android-emu-run.sh <name> <max seconds> <engine args>` runs the installed APK until
  the engine's fixed-tick test run (`-TESTRUN`) ends and pulls the log and its `-TESTSHOTS` pictures into
  `<work>/run/android-emu/<name>/`. `android-scenario.py` plays a scenario file (`tools/test/scenario.py`'s steps
  plus touches: `tap`, `swipe`) through adb: `scenarios/u2-goals-android.scn` (the five goals),
  `scenarios/u2-touch-android.scn` (the overlay in m01a); `WAIT_SCALE` stretches its waits for an ARM library.

The touch overlay (`GameActivity.java`) and the gyro aiming (`GyroAim.java`) are engine-ut2004's: a move stick on the
left half, drag-look on the right, FIRE, ALTFIRE, JUMP, CROUCH, NEXTWEAPON and MENU; a touch in a menu is a mouse
click. They talk to the engine through SDL2Drv's natives (`nativeIsMenuVisible`, `nativeTouchAxis`, `nativeTouchLook`,
`nativeTouchButton`, `nativeGyroLook`, `Source/SDL2Drv/Src/SDL2Viewport.cpp`), applied once a tick: the stick as the
strafe and move keys held at its tilt, the drag as the mouse, the buttons as the keys the game's `DefUser.ini` binds
(left and right mouse, Space, C, `]` for the next weapon, Escape), the gyro as the player's turn. The overlay stands
aside while the level is paused, as the menus pause it. A game pad works as on Linux ("Game pads"). A game folder whose `Unreal2.ini` names `D3DDrv` or
`OpenGLDrv` gets `GL4ESDrv.GL4ESRenderDevice` from the launcher's device replacement.

## The web

The game in a browser, hosted by the frontend's page (`unreal-frontend-arch-private`, target `unreal2`): the engine
runs on a pthread and draws on the canvas the page transfers to it (WebGL through gl4es), reads the game's files from
the page's file system (WasmFS with the frontend's backend: each file fetched whole on first use and kept), and plays
through openal-soft's web backend. The page, its file lists and its tests are the frontend's; this repository builds
the engine artifact and keeps the tools that assemble a page from it.

```bash
export EMSDK=<emsdk>            # Emscripten 5.0.7 (EM_CACHE: a writable cache folder)
cmake --preset wasm-perf && cmake --build --preset wasm-perf -j4     # the shipping build
cmake --preset wasm && cmake --build --preset wasm -j4               # -O2 with DWARF: the page's -debug engine
#   -> build-<preset>/Source/SDLLaunch/SDLLaunch.js, .wasm, .data, meta.json (wasm-perf: SDLLaunch.js.symbols)
tools/web/page-assemble.sh      # the frontend's served root, serve-web-unreal2, from these and the retail game
tools/web/page-serve.sh         # serves it: http://localhost:24781/
```

| Preset | Build folder | What |
|---|---|---|
| `wasm` | `build-wasm/` | `-O2` with DWARF and assertions: the everyday build and the page's `-debug` engine |
| `wasm-debug` | `build-wasm-debug/` | `-O0` (gl4es at `-O2`): for a suspected optimiser problem, never shipped |
| `wasm-perf` | `build-wasm-perf/` | `-O3`, no assertions or debug information, a side symbol map: the shipping build |

- **The artifact.** `SDLLaunch.js` is a bare loader (no page: the frontend's host page defines `Module` and injects
  its glue); `SDLLaunch.data` holds the web inis, preloaded as `/System/Default.ini` and `DefUser.ini`;
  `meta.json` (`tools/web/emit-artifact-meta.mjs`) says what the frontend validates: target `unreal2`, the ABI
  version of `vendor/glue/ue_abi.h`, the loader style, the checksums and the fetched libraries
  (`cmake/ArtifactDeps.cmake`). `vendor/glue/` is the frontend's, written byte for byte by its
  `packages/glue/bin/vendor-engine.mjs` (never edited here).
- **The web inis.** `Engine/Config/web/` (`tools/dev/sync-web-ini.py`, `--check`): the native set with the GL4ES
  render devices and the game started in the canvas, not fullscreen; XMP's build preloads `Engine/Config/xmp/web/`
  (`--game xmp`), from which XMP makes `U2XMP.ini` and `User.ini`, and its `meta.json` names the target `xmp`.
- **The link** (`Source/SDLLaunch/CMakeLists.txt`): WasmFS, `-pthread -sPROXY_TO_PTHREAD` with the canvas transferred
  to the engine's thread, Asyncify (the main loop yields once a frame: `ufront_wait_frame`; `-sASYNCIFY_ONLY` names
  the functions from the thread's start to `main`, the only ones instrumented), WebGL 2 only, memory growth from 256
  MB, a 2 MB stack, the export `ue_exec_command` (console commands from the page). Exceptions are caught only in the
  files that catch as part of their work (root `CMakeLists.txt`, `_u2_web_eh`: the package loader and linker, the map
  load, the sound table, FEAST, Golem's agent compiler, the renderer's draw guard); the rest of the engine has no
  landing pads.
- **Multiplayer (XMP).** XMP's web build links `Source/WebRTCDrv` (engine-ut2004's driver; `build.py` `NATIVE`):
  `WebRTCDrv.WebRTCNetDriver` carries the game's packets over the page's WebRTC data channels through the
  `ue_net_*` imports of `vendor/glue/ue_abi.h`. XMP's web `Default.ini` names it, and the launcher switches an ini
  that names `IpDrv.TcpNetDriver` to it (`SDLLaunch.cpp` `ReplaceNetworkDevice`). A listen server
  (`<map>?listen?room=<room>`) registers `xmp-<room>_<slug of its ServerName>-srv` with the page's signalling server;
  a guest's startup URL `<room>_<slug>?connect` is browsed as a network URL with that host (`UnGame.cpp` `Browse`).
  The master server's uplink is skipped on the web (`MasterServerUplink.cpp`). The menus' server browser lists the
  room's listen servers: on the web the Online tab's query and the LAN tab's broadcast take the driver's discovery
  rows and a ping to a row is answered from it (`MasterServerClient.cpp`); a join from a row travels to its synthetic
  address (`10.199.x.y`), which the driver turns back into the room (`WebRTCDiscovery.cpp`). A UDP link has no socket
  on the web (`InternetLink.cpp`).
- **One thread reads files.** The page's file layer serves the engine thread alone (one read at a time), so the web
  runs no file streaming thread: ALAudio's `Update` reads the chunks of streamed music and speech
  (`appServiceFileStreams`, `Core/Src/UnUnix.cpp`), and no other thread opens a file.
- **The page tools** (`tools/web/`, run from this repository with the frontend checked out beside it):
  `page-assemble.sh [stage|assemble|auto]` stages the retail game as links in `<repo>/../web-assets/unreal2`, makes
  the frontend's file and dependency manifests, its bundles and app, and assembles `serve-web-unreal2` in the
  frontend (`U2_RETAIL_GAME`, `U2_FRONTEND`, `U2_ARTIFACT`, `U2_DEBUG_ARTIFACT` name other folders); with
  `U2_TARGET=xmp` it does the same for XMP (target `xmp`: XMP's game folder `<work>/xmp-assets` or `$U2_XMP_GAME`, the
  folders of `$U2_XMP_ADDONS` over it, and a `Packages.md5` made by a native `ucc-bin`, `U2_XMP_UCC`, when it has
  none);
  `page-serve.sh [port] [--tls]` serves it; `page-boot.cjs` boots it in headless Chromium on the GPU, presses Start
  and runs scripted steps (keys, the mouse, console commands, pictures), its header lists them. The frontend's own
  E2E (`packages/e2e/unreal2-wasm-*.spec.js`) is the check of a build.

## Release archives

`vendor/release/package.py` makes the release archives, the same way in CI and for a versioned release. It is
vendored from the frontend (`packages/build/engine-release/package.py`, written and checked by its
`packages/build/bin/vendor-release.mjs`): re-vendor it, never edit it here. Its data is `release/release.json`, one
file for both games: a checkout's game is the root `CMakeLists.txt`'s `U2_GAME` (`unreal2` where it is not set,
`xmp` where it is `xmp`), and for each game the files of its platforms in their build trees, the default inis the
archives ship and the text of their `README.txt`.

```bash
python3 vendor/release/package.py check                     # this checkout's game names files that exist
python3 vendor/release/package.py game                      # unreal2 or xmp
python3 vendor/release/package.py version                   # 1.2.0 at a release tag, else git describe
python3 vendor/release/package.py archive linux-x86_64 --version 1.2.0 --out <dir> --kind release
python3 vendor/release/package.py notes --version 1.2.0 --kind release   # the release text's install part
```

`archive <platform>` writes `<game>-<version>-<platform>.tar.gz`: `linux-x86` from `build-native`, `linux-x86_64`
from `build-native64`. Each holds `System/` with the client (`unreal2-bin` or `u2xmp-bin`), `ucc-bin`,
`libopenal.so.1` and the game's default inis as `Default.ini` and `DefUser.ini` (`Engine/Config/`, XMP's
`Engine/Config/xmp/`), and a `README.txt` for its platform. `windows-x86` (from `build-windows`) and `windows-x86_64`
(from `build-windows64`) are `.zip` archives of the same with the Windows files: the client (`unreal2.exe` or
`u2xmp.exe`), `ucc.exe` and `OpenAL32.dll`. `archive android` copies the APK Gradle's `assembleRelease` wrote as
`<game>-<version>-android-test.apk`, or `-android-release.apk` with `--kind release`.

Unreal II also has an extra archive, `patched-files` (`unreal2-<version>-patched-files.zip`: the game files its patch
sets change, from the cook of engine-unreal2's `native`, with `release/patched-files-README.txt` as
`README-patched-files.txt`, as `release/patched-files.txt` lists them); the notes and each archive's README.txt
describe it, and with `--absent patched-files` they say the build has none. XMP has no extra archive.

## CI

`.github/workflows/build.yml`, the same file for both games, runs on every push and pull request, and on demand. It
checks the generated inis (each `tools/dev/sync-*ini.py --check`, and `--game xmp --check` where the script takes
`--game`) and `release/release.json`; builds `native` and `native64` (in an `ubuntu:24.04` container, GCC 14),
`windows` and `windows64` (MinGW-w64 and clang on the runner), `wasm-perf` and the Android APK; asserts each Linux
program's width and its RUNPATH `.`, each Windows program's width and that it imports system DLLs only, the web
descriptor's ABI version and game, and that the APK packages all three ABIs and is signed with the key the job made;
and uploads each Linux and Windows release archive and the APK (`<game>-<version>-android-test.apk`, `assembleRelease`
signed with that throwaway key: it cannot update an installed release) for 7 days. It makes no extra archive (the cook
needs the retail game): the archives and the notes take `--absent` for each. The web build has no cooked patch sets
(`U2_COOKED` is unset) and uploads nothing. The version is `package.py version`'s. A push to `native` or `xmp` also
replaces that branch's rolling `latest-<branch>` release with the archives, the APK and the packer's notes. CI does not
run the game, and it makes no versioned release.

## Layout

| Dir | What |
|---|---|
| `Source/` | the engine C++: the source drop's packages, the retail parts written from the stock DLLs (U2AI, U2Dialog, `GlmLib` = Golem, `Feast`), the native client (SDL2Drv, OpenGLDrv, GL4ESDrv, ALAudio), XMP's web network driver (WebRTCDrv), the launchers (`SDLLaunch`, `UCC`, the Windows `Launch`), `MsvcRt` (what the stock-ABI build brings of Visual C++'s runtime), `Libm` (the native and web builds' math functions on CORE-MATH); XMP's Windows client, editor and game packages are kept, not built |
| `Thirdparty/` | zlib, Vorbis, the OpenAL headers, U2Music, FEAST's headers, and the source drop's SDKs and Visual C++ libraries the stock-ABI build links (`metoolkit`, `RoQ`, `IFC`, `nvTriStrip`, `nvDXT`, `DirectX8`, `expat`) |
| `Engine/Config/` | the default inis: the native set, `android/` and `web/` ([Engine/Config/README.md](Engine/Config/README.md)) |
| `Engine/UIScripts/` | the source drop's UI scripts |
| `Android/` | the Gradle/NDK project |
| `cmake/` | `U2Package.cmake` (packages from build.py's lists), `TargetArch.cmake`, `ArtifactDeps.cmake` (the web artifact's fetched libraries), `toolchain-mingw-w64.cmake` (the windows presets' toolchain), `OpenALMingw.cmake` (their `OpenAL32.dll`); `U2Win32Resources.cmake` compiles the resources of the Win32 packages, which no preset builds |
| `tools/msvcabi/` | the stock-ABI build and its checks |
| `tools/re/` | Ghidra and the stock binaries |
| `tools/test/` | the run checks and scenarios |
| `tools/dev/` | run trees (`mkrun-u2.sh`), `sync-android-ini.py`, `sync-web-ini.py`, the source-fixing scripts of the import and merges; each header says what it does |
| `tools/web/` | the web artifact's `meta.json` writer and the page tools (`page-assemble.sh`, `page-serve.sh`, `page-boot.cjs`) |
| `vendor/glue/` | the frontend's thin shims and ABI header, baked into the web loader (written by the frontend's `vendor-engine.mjs`) |
| `vendor/release/` | the release packer `package.py` (written by the frontend's `vendor-release.mjs`) |
| `release/` | `release.json`, the release archives' data for both games (BUILD.md "Release archives") |
| `.github/workflows/` | `build.yml`, the CI (BUILD.md "CI") |
| `docs/` | the index and the porting record ([docs/README.md](docs/README.md)) |
