# Porting record: what it took to make Unreal II run natively

A record kept as history, for porting XMP (and any other Unreal Engine 2 game of Legend's) the same way later:
every change the single-player game needed to build and run outside the stock Windows binary layout, by area.
Each entry says what was changed, why, where (files), and whether XMP will need the same. Workers append to the
section of their area as they go; the newest entry of a section goes last.

## Build system (CMake, presets, toolchains)

- S0: GCC needs `-ftemplate-depth=8192` for UI and U2Dialog: FEAST's registration walks its 513 node ids by template
  recursion (`FeastExpressions.h`), past GCC's default 900. build.py already passes it (clang). XMP: the same for its UI.
- S0: GCC keeps `-fpermissive` (as engine-ut2004/engine-uc2): `Sort<INT>` (`UnTemplate.h`) finds UnTerrain.cpp's
  `Compare(INT&,INT&)` only at instantiation. GCC turns that warning into an error only when the file has another
  error. XMP: the same.
- S1: the CMake build is the retail single-player game's only: `U2_RETAIL=1` for every file, `U2_STOCK_ABI` never
  (`CMakeLists.txt`). Dropped from CMake: XMP's package set, the Editor (and expat, its only user), the MinGW client
  (Window, WinDrv, D3DDrv, the XMP launcher; their per-package CMakeLists stay, unused) and the `windows` preset; a
  WIN32 configure stops with a message. The MinGW presets (`windows`, `windows64`) come later. XMP: its own package
  set and no `U2_RETAIL` when it is ported again (its build broke when the tree started following retail).
- S1: one source of truth for the file lists: `tools/msvcabi/build.py` (the wine build's lists) answers
  `build.py --list <Package>` without any tool: `src`, `inc`, `dep`, `glob` lines of the native set, which is the
  retail set minus `native_exclude` (file name patterns) plus `native_src` (globs), from the module function
  `package_sources()` that `Build.sources()` now calls too (the wine lists are unchanged: checked by dumping every
  package's list with the old and the new build.py). `NATIVE` holds the native-only packages (SDL2Drv, OpenGLDrv,
  SDLLaunch). `cmake/U2Package.cmake`: `u2_sources()` runs it at configure time (Python 3 needed), `u2_package()`
  makes the static library (sources, build.py's include folders as private ones, `Source/<Pkg>/Inc` public,
  `GPackage`/`ThisPackage`, an empty `<PKG>_API`); build.py, each `.vcproj` and each globbed folder make CMake
  configure again. Natively: Core takes `UnUnix.cpp` + `UnGUID.cpp` instead of `UnVcWin32.cpp`; Golem (`GlmLibSA`) is
  without `GlmHook.cpp`, `GlmForward.cpp`, `GlmToolStubs*.cpp`; ALAudio takes `Src/*.cpp`; IpDrv's retail set
  (`retail_exclude`) is without XMP's GameSpy `MasterServerClient.cpp`/`MasterServerUplink.cpp` (the wine build never
  builds IpDrv). XMP: the same mechanism over build.py's XMP lists (a `--list` mode without `--retail`).
- S1: packages (all static): Feast (`Source/Feast`), GlmLib (`GlmLibSA`'s native set, `GLM_HYBRID=0`), Core, Engine
  (+`Src/Retail`), Fire, IpDrv, UWeb (the retail game ships UWeb.u with the native WebRequest/WebResponse), Legend,
  ParticleSystems, UI, U2, U2AI, U2Dialog, U2Music (`Thirdparty/U2Music`'s own CMakeLists, target `u2music`, linked
  into Engine with `U2_PORTABLE_MUSIC=1`), the client SDL2Drv, OpenGLDrv, ALAudio; programs `unreal2-bin`
  (`Source/SDLLaunch`) and `ucc-bin` (`Source/UCC`, SDL2Drv included) at the top of the build folder. Registration as
  the XMP Linux build had it: every package `-Wl,--whole-archive` (Golem too, as its DLL kept every object: classes
  a `.gem` names are found by name, not referenced), `-Wl,-export-dynamic` (appGetDllHandle's `GLoaded<Package>` lookup), `-Wl,-rpath,.`; FEAST, Karma,
  U2Music, roq (stub), zlib, ogg, vorbis plain. XMP: the same registration.
- S1: fetched libraries exactly as engine-ut2004 (FetchContent, same remotes and refs): SDL2 `release-2.32.x`
  (static, X11 forced at 32 bits, the 64-bit libsamplerate shim), OpenAL Soft `10-p/openal-soft-web` `ufront/web`
  (shared, EAX, copied beside `unreal2-bin` as `libopenal.so` and `libopenal.so.1`, the name ALAudio's `AL_DLL`
  asks for; loaded at run time, never linked), gl4es `10-p/gl4es` `ufront` (fetched and aliased `gl4es::GL`, but
  out of `all` until the GL4ES binding links it: S7), metoolkit-karma-decomp `main`. Offline: `U2_DEPS_DIR` (default
  `<repo>/../deps`) sets `FETCHCONTENT_SOURCE_DIR_<NAME>` for every library with a checkout there (also gl4es's own
  fetches, `etcpak` and `astcenc`); `/home/ion/WorkUnreal2/deps/{SDL2,openal-soft-web,gl4es,metoolkit-karma-decomp,
  astc-encoder,etcpak}` are copies of engine-ut2004's `build-native/_deps` checkouts. XMP: the same.
- S1: Karma: `WITH_KARMA=1` and `ME_FORCE_CDECL=1` global, the recovered C at `-O0` (GCC -O2's value-range bug in
  MdtKea, engine-ut2004), `metoolkit_decomp::all` linked by Engine and Golem (one copy for both, STUDY C.5). Natively
  the Karma headers are the fetched repository's `metoolkit/include` (global), not the source drop's
  `Thirdparty/metoolkit/include` (u2_sources drops it from build.py's include lists): the two differ in `MeCall.h`
  (the `ME_FORCE_CDECL` guard), `MePrecision.h` (`MeUintPtr` = `uintptr_t` on Linux), `MeMath.h`, `MeStream.h`,
  `MeViewerTypes.h` and RCS keywords. XMP: the same when it links Karma.
- S1: presets `native` (32-bit, x87 math as the retail DLLs), `native-sse` (`UE_FPMATH_SSE`: `-msse2 -mfpmath=sse`,
  the control arm), `native64` (`UE_ALLOW_64BIT`); engine-ut2004's `UE_PTR_BYTES` computation with its Android and
  Emscripten arms; `-ftemplate-depth=8192` global (S0). XMP: the same.
- S1: openal-soft at 32 bits uses SSE intrinsics outside its SSE mixers (`common/alnumeric.h` `fastf2i`,
  `alc/effects/convolution.cpp`): GCC refuses to inline them without `-msse` ("target specific option mismatch").
  engine-ut2004 compiles every module with `-march=pentium -msse -mmmx`; here only openal-soft's directory gets
  `-msse` (CMAKE_C/CXX_FLAGS around its MakeAvailable), so the engine stays x87-only as the retail DLLs (with
  `-msse` GCC may vectorise float loops into SSE single precision). XMP: the same.
- S7: repository laid out like engine-ut2004 and engine-uc2: `CLAUDE.md` (the agent guide: the work folder, the two
  switches, the stock-ABI build's checks, rules for comments, docs, names, commits), `AGENTS.md` (points at it),
  `BUILD.md` (prerequisites with the i386, stock-ABI, checks and Android apt lines; presets; options; fetched
  libraries; Karma; audio; render devices; the launcher; run trees; the stock-ABI build and its tools; checks;
  Android; layout), `README.md` rewritten for the retail game (it described XMP's CMake and MinGW builds, which are
  gone), `docs/README.md` (index; this record), `Engine/Config/README.md`. Why: the owner's goal 4 (a repository
  like the other ports). XMP: the same files, with its own build when it is ported again.
- S7: default inis tracked (the owner's choice), as both references do: `Engine/Config/Default.ini` and `DefUser.ini`
  are the retail game's own `System/` files, LF, with the native devices (`[Engine.Engine]` render devices
  `OpenGLDrv.OpenGLRenderDevice`, `ViewportManager=SDL2Drv.SDL2Client`; `[WinDrv.WindowsClient]` renamed
  `[SDL2Drv.SDL2Client]` without the six DirectInput joystick keys SDL2Drv lacks; `[D3DDrv.D3DRenderDevice]` dropped,
  so OpenGLDrv runs on its compiled defaults); `Engine/Config/android/` is generated by the new
  `tools/dev/sync-android-ini.py` (engine-ut2004's, with DELTAS for `RenderDevice`, `GameRenderDevice`,
  `WindowedRenderDevice` = `GL4ESDrv.GL4ESRenderDevice`; `--check`). The XMP files already in `Engine/Config`
  (U2XMP.ini, the .int files) are untouched. XMP: its own Default.ini set from U2XMP.ini.
- S7: Android arms of the root `CMakeLists.txt` (engine-ut2004's): option `UE_ANDROID_ARM64_NOSIMD` (below, "ARM");
  the NDK clang leniency `-fdelayed-template-parsing -Wno-writable-strings -Wno-reserved-user-defined-literal
  -Wno-incompatible-pointer-types -Wno-register` in `CMAKE_CXX_FLAGS` (openal-soft's block already strips the first);
  `GL4ESDrv` built and linked (first in `U2_CLIENT_PACKAGES`) on Android only; no `ucc-bin` on Android; the target
  `u2_android_bridge` (SHARED, from `Android/app/src/main/cpp/android_bridge.cpp`, links `android log`). The existing
  arms already fitted: `UE_PTR_BYTES` per ABI, no `-m32`, SDL2 shared, OpenAL Soft shared with OpenSL ES, no module
  build, no RTKit. `Source/SDLLaunch/CMakeLists.txt`: on Android `SDLLaunch` is a SHARED library `libUnreal2.so`
  linked whole with `SDL2 GLESv2 EGL log android dl m` (bionic has no libpthread) and `-Wl,-export-dynamic`; the
  Linux part is unchanged. `tools/msvcabi/build.py`: `NATIVE['GL4ESDrv']` (its sources and include folders, read by
  CMake). XMP: the same arms when it gets an APK.
- S7: clang (the NDK's) rejects what GCC's `-fpermissive` only warns about: an extra `Class::` qualification on a
  member declaration (`Core/Inc/FTimerManager.h` `RemoveTimer`, `Engine/Inc/AUtil.h` `TraceRecursive` and `RSLC`,
  `Engine/Inc/UnStatGraph.h` `RemoveStat`: removed, the same declarations) and, at 64 bits, a class `operator new`
  taking `unsigned int` (`Engine/Inc/Retail/GlmLib.h`, four classes: now `size_t`, which is `unsigned int` in the
  stock-ABI build, so the MSVC names stay `...@SAPAXI@Z`). No code changes in either build. XMP: the extra
  qualifications yes (same headers).
- S7: `Engine/Src/Retail/UnLegendMeshRender.cpp` `LegendDatStringPrintf` (stock 0x1039b490) hands Golem's `STR_Va` the
  place of `Format` on the stack, where 32-bit x86 has the arguments behind it; elsewhere `va_list` is a structure
  (ARM: the cast does not compile; x86_64: it read whatever lay before the va_list), so off 32-bit x86 it formats with
  `vsnprintf` (`#if defined(__i386__) || defined(_M_IX86)` keeps the stock path for the wine and native32 builds; no
  `check()` after it in the file, so no line number in the stock-ABI object moves). XMP: no (Golem is retail).
- S7: `IpDrv/Inc/UnSocket.h`: the BSD sockets' length argument is cast to `SOCKLEN*` (`socklen_t`), not `DWORD*`:
  bionic's 32-bit `socklen_t` is `int`, so armeabi-v7a found no `recvfrom`/`getsockopt` (glibc's is `unsigned int`,
  the same as before). Native only (the stock-ABI build takes the WinSock branch). XMP: yes (its IpDrv).
- S3: `Source/UCC/CMakeLists.txt` runs `tools/dev/verify-lists.py` at build time (custom command, depends on the
  generated class headers of Engine, IpDrv, Legend, ParticleSystems, UI, U2, U2AI, U2Dialog) into
  `<build>/Source/UCC/UCCVerifyRetail.h`, which `verifyclasses` includes. XMP: no (its headers carry the lists).
- S3: a native Editor package of what the level export needs, linked into `ucc-bin` only (`unreal2-bin` has no
  Editor): build.py `NATIVE['EditorExport']` (Editor.cpp, UBatchExportCommandlet.cpp, UnEdExp.cpp, UnEdTran.cpp,
  UBrushBuilder.cpp, UnEdFact.cpp, UnParams.cpp, UnPrefab.cpp, UnEdCnst.cpp and the new UnEditorExport.cpp), root
  CMakeLists `u2_package(Editor LIST EditorExport DEPS Engine DEFINES U2_EDITOR_EXPORT=1)`. Loading Editor.u needs
  the C++-only class `Editor.TransBuffer` (UnEdTran.cpp) and the natives of BrushBuilder and MaterialFactory. Source
  changes (the wine build builds no Editor): `EditorPrivate.h` and `UnEdFact.cpp`: the texture and font factories
  (and TrueType's declaration) `#if !U2_RETAIL`, since the retail game has them in Engine
  (`Retail/UnRetailClasses.cpp`); `UnEdExp.cpp`: the retail `UProperty::ExportCpp` takes four arguments (a macro maps
  XMP's five-argument calls); `UnEdFact.cpp`: no `UClass::DependentOn` in retail; under `U2_EDITOR_EXPORT` the T3D
  level import stops with `!!NOT PORTED` (its `ImportProperties` is in UnEditor.cpp, not built); `UnEditorExport.cpp`
  defines `GEditor` (NULL: no editor engine, as in a stock commandlet run). The rest of the Editor (UnEditor.cpp,
  UnEdSrv.cpp, the script compiler, mesh tools: about 130 errors under GCC, hardware shaders, `UAnimNotifyProps`,
  skeletal LOD, `GStats`) is not built natively. XMP: no (its Editor is its own).
- S3: `Editor/Inc/UnPrefab.h`: `UPrefab` registers in Editor (the stock's `Editor.Prefab`), not Engine (the static link
  takes the package from `DECLARE_CLASS`). XMP: yes.
- XMP: the native build compiles XMP again (`U2_GAME=xmp`, the default of the `xmp` branch; `retail` builds the
  single-player game from the same tree). `U2_RETAIL` is left undefined, so every `#if U2_RETAIL` takes its `#else`;
  the file lists are the projects' own (`build.py --list --xmp`: no `retail_exclude`/`retail_src`, the new
  `xmp_exclude` takes out the retail files the retail work added to a project, ParticleSystems' breaking glass and
  particle sprayer); the packages are Core, Engine, Fire, IpDrv, UWeb, Legend, ParticleSystems, UI, U2, Feast and the
  client (no Golem, U2AI, U2Dialog or U2Music); `u2xmp-bin` and `ucc-bin`, which links XMP's whole Editor but
  `TTFontImport.cpp` (GDI), with the system's i386 expat. The retail work had changed shared code without a guard in
  178 files since the last XMP build (`b17b500`): XMP's class headers, interfaces and code turned retail (UMeshInstance's
  interface in retail order, `RF_PerObjectLocalized` given away, `UProperty::SerializeItem` without `MaxReadBytes`, the
  Karma farfield emptied, ULevel::PostLoad without the loop that sets each actor's `XLevel`, ...).
  `tools/dev/xmp-restore.py` puts `b17b500`'s code back as the `#else` of each region whose XMP view differs (comments
  and white space aside) and checks two things before a file is written: its XMP view is `b17b500`'s code, its retail
  view is unchanged line for line (so the retail build compiles what it compiled). Core keeps the shared fixes made
  since (64-bit pointer words and placeholders, the web's garbage collector worklist and throw echo, the Visual C++
  `qsort` and random range, `appStrcpy` by `memmove`, the `\` path separators); `UnRenderResource.h` gives XMP
  `INDEXDATA` as `void` (its index buffers take any memory), SDL2Drv's `TypeKey` (the game pad's Escape) goes through
  XMP's `UEngine::Key` with the character, UCC's retail verifier is retail only. The retail lines of the wrapped files
  move, so a byte comparison of retail objects across the `xmp` branch sees other `__LINE__`s. Checked: the retail
  native build still compiles and links from the tree; `ucc-bin verifyclasses` on the 3239 packages: all native
  class layouts match; `u2xmp-bin XMP-Garden` runs 310 fixed ticks to the deploy screen on the GPU and ends on random
  number 32348, twice. XMP: this is XMP.
- XMP: XMP's C++ follows the Community Edition 2.0 RC2 (build 7710), the XMP that is played and the one the bot
  package needs (it imports 214 objects only CE's packages have). Every changed or new function is written from CE's
  own DLLs, its address in a comment; the class headers are CE's own exporter's (`tools/msvcabi/xmp-dump.sh`: `ucc
  headerdump` inside a copy of CE, then `retail-structs.py --xmp`, which now counts as declared only what the package
  and its dependencies declare, and `retail-gccpack.py`); the work lists compare every export of 3239's DLLs with
  CE's, and a diff of each whole code section found changes no export shows. Engine: 37 new exports (natives
  `ConvertRelativeLocation`, `KSleep`, `PauseAudio`, `RadarAddActor`, `GetURLProtocol`, ..., `ULevel::PostRender`,
  UInput's bound keys, the CD key functions, `FColor::StaticColors`), AAmmo/AAmmunition and AVehicle's own functions
  gone, 55 functions rewritten, 52 more checked equal but for offsets; `EngineStructs.h` declares the structs CE's
  Engine exports and its header leaves out. UI: CE's new components and .ui keys, its expression grammar
  (`Parent<Name>`, the property names as tokens; CE's FEAST library is the drop's, function for function), colour
  codes (`COLORCODE_INDEX`: a one-byte TCHAR holds the index, not the character). U2: mantling, the jump jet, deploy
  points, the browser and score natives. The new Vehicles package: CE's `ASCar`. Core, IpDrv (GameSpy name and key,
  HTTP download, master server), ParticleSystems, ALAudio (pause, one music stream), SDL2Drv (WinDrv's `SETRES ...
  FULLSCREEN=`, `TEMPSETRES`, `GETCOLORDEPTH`). Not ported yet: Editor's 8 changed functions (font, texture and class
  factories, `Exec_Poly`, `MakeScripts`, `movementCompress`) and its 3 new commandlets (`ChecksumPackage`, `Master`,
  `UpdateUMod`); Windows only: Window's crash dialog `OnBugReport`, D3DDrv's `UnSetRes`, WinDrv's viewport `Exec`
  (SDL2Drv has its changes). The engine reads `Packages.md5` at start, which CE's installer writes and its folder
  lacks: native run trees get one from `ucc-bin mastermd5 -c '*.u'`. Retail unchanged: every file the retail build
  compiles has the same retail view, and the retail native build compiles and links. Checked: GCC census of every
  package 0 errors; stock-layout build of the 15 DLLs and both programs: exports complete but Visual C++ 7's
  static-local guards, `--vtables` 0 classes differ (Engine 284, UI 96, ...), and the 15 DLLs swapped into CE together
  export XMP-Garden byte for byte (7,022,114 bytes); `ucc-bin verifyclasses` on CE's packages: all native class
  layouts match; `u2xmp-bin XMP-Garden` on CE's content: 310 fixed ticks on the GPU to the deploy screen, no warning
  but the old `Editor.TransBuffer`; the bot package's XMP-Garden runs natively, as a dedicated server (23 bots join,
  deploy, path and fight; the same spawn failures as CE's own server) and as a game of 3,600 fixed ticks that ends
  cleanly. Found by that game under AddressSanitizer: `STATS_Particle_RadiatorTick` is never registered (CE's
  neither), so its index stays -1 and every radiator tick wrote before the stats array, which glibc's heap does not
  survive (an abort at a later free, a hang in the crash handler); an unregistered stat is now neither clocked nor
  drawn. Still open there: at process exit the static Loki small-object allocator writes into memory already freed.
  XMP: this is XMP.
- Windows: the presets `windows` (i686) and `windows64` (x86_64), the MinGW-w64 cross build as engine-ut2004's: no
  `LINUX`, `UnUnix.cpp`'s `_WIN32` arms as the platform layer, SDL2 static, `-static` (no MinGW DLL beside the
  programs), OpenAL Soft's official 1.25.2 DLL as `OpenAL32.dll` (`cmake/OpenALMingw.cmake`), `u2xmp.exe` (and
  `unreal2.exe` with `U2_GAME=retail`) and `ucc.exe` console programs. The same changes as the retail game's on
  `native` (CORE-MATH by clang at 32 bits, `roundeven` and `sincosf` in `Libm.c`, Golem's and the font factory's
  Win32 calls as the stock-ABI build's, Engine's view of `RObject`, `GlmStandaloneClasses.cpp` out of the native
  list, `verifyclasses` by exported names, no `nativedump`, ALAudio's `UseDefaultDriver` on `OpenAL32.dll`, the
  x87 at 53 bits), and XMP's own: Epic's Karma name conversions (`KSkeletal.cpp`, `KUtils.cpp`) took `wcstombs`
  under `WIN32`, for a UNICODE TCHAR; MinGW's is ANSI, so they take `appToAnsi` there (`#if WIN32 && UNICODE`).
  XMP's Editor (in `ucc.exe`) has no expat on MinGW-w64: `Thirdparty/expat/expat_none.c` stands in (the shader XML
  import logs a parse error). MinGW-w64's C runtime defines `sincos` in the object of its `sincosf`, which XMP's
  Karma debug drawing and vehicles call (GCC pairs a `sinf` and a `cosf`): `Libm.c` defines `sincosf` on Windows
  (compiled with `-fno-builtin` there). XMP: this is XMP.

## IpDrv (the retail set)

- S1: the retail IpDrv was never built from our source (the wine build uses the stock IpDrv.dll); natively it is
  XMP's minus the GameSpy master server files (Build system above) with four `#if U2_RETAIL` changes:
  `InternetLink.cpp`: the retail native is `Validate(ValidationString, GameName)` (`execValidate`, stock 0x10704650),
  not XMP's `GameSpyGameName`/`GameSpyValidate`: written as **not ported** (logs once, returns ""); the two
  `ArMaxSerializeSize` assignments are XMP's (the retail FArchive has no such member). `HTTPDownload.cpp`: the retail
  FPackageInfo has no `DownloadSize`: the Content-Length is only checked against FileSize, in a local (UT2003's
  IpDrv does the same; not compared with the stock code). `UCompressCommandlet.cpp`: the retail `FFileManager::Copy`
  has no compression argument; `ucc compress`/`decompress` stop with "not ported" (how the stock compresses is not
  read). Retail native classes without any source: `IpDrv.UpdateServerCommandlet`, `IpDrv.MasterServerCommandlet`
  (both commandlets). XMP: no (its IpDrv is its own).
- S3, found and left (`ucc layoutdump` against the retail dump): the native IpDrv's C++-only classes are XMP's:
  `UTcpNetDriver` registers four config properties the retail one has not (AllowPlayerPortUnreach, LogPortUnreach,
  MaxConnPerIPPerMinute, LogMaxConnPerIPPerMin; 188 bytes against the stock 172) and `UTcpipConnection` is 8 bytes
  larger; making them the retail ones means porting the stock IpDrv.dll (no decompile exists). Single player does not
  use them. XMP: no.
- Host resolution (`UnIpDrv.h`, `FResolveInfo`): the POSIX resolve thread is created detached, and `Resolved()`
  joined it every time it was polled after the thread finished, which is invalid (AddressSanitizer aborts there at a
  dedicated server's first master-server lookup; bionic aborts too). `Resolved()` only reads the completion flag now,
  as engine-ut2004's does. XMP: yes; retail: the same code.
- XMP's CD key: the game server only stores each client's hash (`AUTH HASH=`, `ULevel::NotifyReceivedText`) and
  uses it as the salt of the package checksums it sends; nothing compares two clients' hashes. Only the internet
  master server (GameSpy's, gone) approved keys. Natively and on the web there is no registry key, so every client
  sends the empty key's hash: two native clients with the same blank key and name join a native dedicated server
  and stay (four minutes, no kick). XMP: this is XMP.

## Core: compiler portability (GCC/clang outside MSVC)

- S1: `Src/UnUnix.cpp` (the respawn-after-exit path) called XMP's `appToAnsi(Str, Buffer)`; the retail `appToAnsi`
  takes no buffer, so it copies the result (`strcpy`). The S0 census never compiled UnUnix.cpp (build.py's Core list
  has UnVcWin32.cpp). XMP: no (its appToAnsi has the buffer).
- S3: `Src/UnUnix.cpp` `stricmp`/`strnicmp` returned the difference of the original characters, so `appStricmp` matched
  case-insensitively but ordered case-sensitively (every `Sort` with an `appStricmp` compare: `ucc u2sdump` listed
  "AWeapon" before "Acheron\..."). Now the difference of the lowered characters as unsigned values, the order of
  Windows' `_stricmp`/`_wcsicmp`. XMP: yes.
- S3: `Src/UnAnsi.cpp` `appStrcpy` (the ANSI branch, native only; line count kept): `memmove` instead of `strcpy`.
  Stock code copies a string over itself to the left (`AUtil::StripSpaces`, used by U2AI's script reader), which
  MSVC's forward copy survives and glibc's `strcpy` does not ("sendevent compon" read as "senevent componn" from
  M09D\GeoSci1.u2s). XMP: yes.
- S3: `Src/UnUnix.cpp` `USystem`: the retail Core registers the config property `LicenseeMode` first (stock
  0x1015a620) and the Linux `USystem` had neither the property nor a constructor value, so natively it stayed 0
  (the ini says 3) and `ULinker::SetFileVersions` would save packages without the licensee version (saved games).
  Now the property and the value 1 of `UnVcWin32.cpp`, `#if U2_RETAIL`. (The wine build's `UnVcWin32.cpp` lacks the
  property too and keeps 1: only `==0` and `>0` are tested, so nothing differs there.) XMP: no.
- S3: the package a class registers in under the static link is the last argument of `DECLARE_CLASS` (the DLL builds
  take the DLL's and ignore it). Three named another package than the stock DLLs register them in:
  `Core/Inc/UExporter.h` `UObjectExporterT3D` (Editor → Core: it is never registered natively otherwise, since no
  Editor package loads), `ParticleSystems/Inc/UnGeneratorPrimitive.h` (Engine → ParticleSystems),
  `IpDrv/Inc/HTTPDownload.h` (Engine → IpDrv: the ini's `DownloadManagers=IpDrv.HTTPDownload`). XMP: yes.
- S3, found and left (both our builds, so not native-only): Core's Props=0 link of C++-declared properties
  (`UStruct::Link`) restores each bool's `BitMask`, the stock Core (0x1011e3d0) does not, so in the stock game the
  config bools of `URenderDevice` (DetailTextures 0x10, UseCompressedLightmaps 0x8, UseStencil 0x4, Use16bit 0x2),
  `UStaticMesh` (UseSimpleLineCollision 0x4, UseSimpleBoxCollision 0x2) and `UTrueTypeFontFactory` (Italic 0x2) carry
  shifted masks over whole-word members (reading works, exporting a C++-set 1 says False); ours give 0x1. Our Core
  also keeps XMP's `ULinker::QuickMD5Digest` (ULinker 16 bytes over the stock 164) and registers `UDelegateProperty`
  with script tokens 67-69 (the stock has neither). C++-only classes whose size differs by nature: `UClass` and
  `UFunction` +4 (an Itanium member-function pointer is 8 bytes, MSVC's 4), `UDownload`/`UChannelDownload`/
  `UFileChannel`/`UHTTPDownload` -512 (ANSI `TCHAR` buffers natively). XMP: the Link question applies to it too.
- S3: `Src/UnObj.cpp` `GetPackageLinker` names a package after its file by cutting at `PATH_SEPARATOR`, `/` and `:`;
  natively the separator is `/`, so `..\Maps\TutA.un2` (the Windows spelling the game and its tools use) became a
  package "Package0" and every reference into the map was exported as `Package0.<Object>`. Now `\` too, `#if
  !_MSC_VER`, with the block's line count kept (the wine object is unchanged). XMP: yes.
- S3: `Inc/FFileManagerUnix.h` `MakeDirectory`: the tree mode (`FFileManagerGeneric`) splits at `/` only, so a
  Windows path (`..\out`, `..\Save`) made no folder: backslashes are turned into `/` first. XMP: yes.
- S3, not done: the C runtime prints floats differently. Visual C++ 7's prints a NaN as `-1.#IND00` (glibc `-nan`) and
  rounds a value exactly halfway between two printed ones up (glibc: to even; `41757.1640625` with `%f` is
  `.164063` there, `.164062` here). Every text the engine writes with `%f` differs so (T3D exports, `SaveConfig`
  floats, logs): see Validation (level exports). Doing it as the stock: Core's `appGetVarArgs` natively formatting
  `%e/%f/%g` itself in Visual C++'s way. XMP: yes (its Linux build has the same difference).
- S5a: done. Natively every formatted text of the engine (`VSNPRINTF` and the `GET_VARARGS*` macros of
  `Core/Inc/UnGnuG.h`: `appSprintf`, `FString::Printf`, `Logf`, the T3D and property exporters) goes through
  `appFormatMsvc` (`Core/Src/UnUnix.cpp`): the C library's `vsnprintf`, but `%e %E %f %F %g %G` print as Visual C++ 7's
  runtime (msvcr70) of the stock game does: from the value's exact decimal digits, rounded half up at the precision
  (glibc rounds ties to even); infinities and NaNs are the digit strings `1#INF`, `1#IND` (the negative quiet NaN of
  invalid operations), `1#QNAN`, `1#SNAN`, rounded and padded as digits are (`-1.#IND00`; `%.2f` gives `-1.#J`;
  `%013.6f` gives `-00001.#IND00`); exponents have three digits (`1e+006`); `%g` drops trailing zeros as msvcr70 does.
  Exact digits, not 17 and zeros: the stock export prints `1e24f` as `1000000013848427855085568.000000` (PA_Acheron,
  PA_Hell, PD_Hell). Written from the runtime's observed behaviour, not from its code; the exact digits come from glibc's
  correctly rounded `%.Ne`, asked for more digits than the value has, or for 24 more than needed, or for all 800 where
  a carry may have reached the needed ones. A format without a float conversion goes to `vsnprintf` whole. The
  stock-ABI build keeps msvcr70's own. XMP: yes (its Linux build prints floats the glibc way too).
- BRIGHT: `qsort` as the Visual C++ runtime sorts. Every stock module (Core, Engine, GlmLib, U2Dialog, UI) calls
  msvcr70's `qsort`, which is not stable: elements that compare equal come out in an order of its own, and the game's
  behaviour follows that order (Golem sorts a script thread's items by their start frame, `GlmScripts.cpp`; the line
  check sorts its hits by time, `UnLevAct.cpp`; the recovered Karma's `MdtLOD` sorts too). glibc's and bionic's `qsort`
  order ties otherwise. Natively `Core/Src/UnAnsi.cpp` defines `qsort` itself (next to the Visual C++ `rand`): a
  quicksort on the median of the first, middle and last elements, the two-sided partition that skips the middle
  element, the elements equal to it gathered, the smaller part done first and the larger one stacked, a selection sort
  (largest to the end, the first of equals) for 8 elements or fewer. The algorithm is the one the runtime's published
  `qsort.c` has; checked step by step against msvcr70.dll's `qsort` (0x7c00317f). Defined under the C library's name,
  every statically linked caller binds to it (the 16 call sites of `unreal2-bin`, Karma's included; none goes through
  the PLT). The stock-ABI build keeps msvcr70's (the definition is in the `!_MSC_VER` branch). XMP: no.
- DETERMINISM: the random functions natively and on the web take the generator's range, not the C library's. The
  Visual C++ forms of `appFDecision` and `appRandRange` (`1/RAND_MAX`) are `U2_RETAIL` code for every build, but only
  the stock-ABI build has Visual C++'s `RAND_MAX` (0x7fff): glibc's and musl's is 2147483647, while `appRand` is the
  Visual C++ generator (15 bits) everywhere, so natively `RandRange` gave its minimum and `FDecision` was true for every
  number but 0. Native and web agreed and both left the stock: m01a's fixed-tick run 1167 draws more (27827 against
  the stock's 27828, a coincidence of the 15-bit output). `APP_RAND_MAX` (0x7fff, `UnAnsi.cpp`) in both, the stock-ABI
  build's constant unchanged; `appFrand` natively is the stock's too (`rand()` times the float `1/RAND_MAX`, the exact
  product rounded once). XMP: no.
- DETERMINISM: CORE-MATH's correctly rounded `sin`, `cos`, `sincos`, `tan`, `asin`, `acos`, `atan`, `atan2`, `exp`, `log`
  and `pow` are the program's (`Source/Libm`, the `u2_libm` object library; BUILD.md "Fetched libraries"), so the native
  and web builds compute the same results, the x87's. On 200,000 random arguments each, the x87 instructions the stock
  code runs (`fsin`, `fcos`, `fptan`, `fpatan`, `fyl2x`), rounded to double, differ from CORE-MATH in 0.02-0.05 % of
  the results, from glibc in 0.08-0.2 % and from musl in 3-18 % (`atan2` the most); CORE-MATH gives the same bits on
  x86_64, i386 with SSE2 and wasm32. GCC turns a `sin` and a `cos` of one argument into `sincos`, which `u2_libm`
  defines too. Golem's blueprint origin rotation (`GlmAxisRotation`) took the C library's `sinf`/`cosf` natively (GCC
  made them glibc's `sincosf`); the stock code has `fsin`/`fcos` of the float there: the double functions rounded to
  float (`GlmFsin`, `GlmFcos`). XMP: no.
- DETERMINISM: Core's maths as the stock Core computes it, where the stock modules call Core. The retail game runs
  the x87 at 53 bits and the stock code rounds to float only where it stores; `appStoredFloat` (`UnMath.h`) is such a
  store and read back, and the transcribed functions compute in `DOUBLE` with it at the stock's stores, so every
  build, x87 or SSE, 32 or 64 bits, gets the stock's floats. Every stock module calls Core's `FMatrix::operator*`
  (0x10107410: row 0 summed over k = 1, 0, 3, 2, the other rows over 3, 2, 0, 1), `FMatrix::Inverse` and
  `Determinant` (0x10107de0, 0x10107d20: the determinant and its reciprocal unrounded, nine of the 2x2 terms and every
  element stored) and `FRange::GetRand`/`GetSRand` (0x10104a50, 0x10104a70: the number drawn first, (A - B) * R + B
  returned unrounded); ours were XMP's inline float code, which clang kept in registers or spilled where it chose
  (and scheduled the next `appFrand` before this one's arithmetic). They are Core's now from the other modules too
  (`RETAIL_CORE_CALL`, `__declspec(noinline)` under `U2_STOCK_ABI`). `TransformFPlane`'s C path (clang gets no
  assembly) computes at 53 bits and stores once, as the stock's assembly. `FVector::Size` and `Size2D` (0x101037d0,
  0x10108b80) return the x87 root unrounded, Visual C++ 7's float return in ST0, and their callers compare that value:
  a falling pawn's 2D speed of sqrt(62499.9968) compared equal to a `GroundSpeed` of 250 in ours and less in the
  stock, so `physFalling` took another air control (M08A1); under `U2_STOCK_ABI` they are naked x87 functions
  (`UnMath.cpp`), the other builds keep the inline bodies. Script natives (`UnCorSc.cpp`): `Dot`, `VSize` and
  `VSizeSq` sum Z, Y, X, the vector divisions multiply each part by the unrounded reciprocal, `MirrorVectorByNormal`
  sums and stores as 0x1012f360; native 190 `Atan` (0x1012b620) reads one parameter, as the retail Core: ours read a
  second (XMP's change to two), which met `EX_EndFunctionParms`, so `Atan(x)` was `atan2(x, 0)` in every build and
  UtilGame's trajectories (`GetInverseTrajectory`: leaps, lobbed projectiles) went wrong. XMP: no (its `Atan` takes
  two parameters).
- Loki's small-object pool (`Core/Loki/SmallObj`) keeps its `FixedAllocator`s in a `TArray`, which moves them
  bitwise when an insertion grows it. Each allocator's copy-sharing ring (`prev_`/`next_`, the allocator itself when
  nothing shares it) then pointed at its old address, and at exit the destructor took the shared branch and wrote
  into freed memory: AddressSanitizer on XMP's bot game. After an insertion the pool now re-anchors every ring
  (`FixedAllocator::Rehome`; no allocator is ever copied, so each ring is the allocator alone) and the destructor
  releases the chunks. Checked: AddressSanitizer through the bot game and process exit, no report; stock-ABI Core
  exports complete against the retail `Core.dll` and CE's, the retail native build links. XMP: yes; retail: the same
  code.

## The stock binary ABI switch (`U2_STOCK_ABI`) vs the retail game (`U2_RETAIL`)

- S0: `tools/msvcabi/build.py --retail` defines `U2_STOCK_ABI=1` beside `U2_RETAIL=1`; `Core/Inc/UnBuild.h` documents
  it and refuses it without `U2_RETAIL`. `U2_RETAIL` = the retail game's data, scripts, behaviour (native builds want it);
  `U2_STOCK_ABI` = only what makes our DLL stand in for a stock one. Native builds define `U2_RETAIL` alone. XMP: a
  similar switch if its DLL build keeps exported-name parity (build.py without --retail defines neither).
- S0: under `U2_STOCK_ABI`: `RETAIL_LAYOUT` (now defined in UnBuild.h, empty otherwise; the generated
  `Retail/*Classes.h` keep their own fallback, unused) and Golem's `GLM_LAYOUT` (`GlmCore.h`); the plain stock-size
  `static_assert`s (`Retail/UnStats.h`, `UnRenderIterator.h`, `UnSkeletalMesh.h`/`.cpp`, `UnAnim.h`, `KTypes.h`,
  `KarmaSupport.h`, `U2Structs.h`, `U2DialogStructs.h`, `DialogCondition.h`, Legend `ULineRI.cpp`/`UActorRotatorRI.cpp`);
  the hand-declared Win32 `IsBadReadPtr` (`UnLegendMesh.cpp`); the `/alternatename` pragma (`ABreakableGlass.cpp`).
  XMP: no (retail-only checks).
- S0: Windows API that is behaviour, not ABI, is under `_WIN32` instead: `Retail/UnRetailClasses.cpp`'s GDI TrueType
  import (natively `UTrueTypeFontFactory::FactoryCreateNew` logs an error; an editor importer only). XMP: its
  `TTFontImport.cpp` is the Editor's and already left out of the Linux build.

## Engine

- S0: `Engine.h`: `ADDMYMARKER_RESULT` was defined only under `_MSC_VER`, so `AWarpZoneInfo.h`, `ALadderVolume.h`,
  `Retail/APickup.h` failed in every GCC file; now for all compilers. XMP: yes (same header).
- S0: `Engine.h`: `WITH_KARMA` for `_MSC_VER || U2_RETAIL` (the retail game needs Karma: Golem ragdolls; natively the
  portable source). XMP: define `WITH_KARMA` from the build once it links portable Karma.
- S0: `UnObj.h`: the opaque `enum EMeshNodeRelType;` removed (GCC wants a fixed type; every use follows its definition
  in the generated `Retail/EngineClasses.h`, which is not hand-edited). XMP: no (retail-only).
- S0: `Retail/UnLegendMesh.cpp` satellite check: natively `UObject::GetIndexedObject(ActorIndex)==Actor` (does not read
  the pointer) instead of Win32 `IsBadReadPtr`. XMP: no (Golem meshes are retail).
- S0: `KarmaSupport.h`'s `GlmEntityCall` (Golem virtuals by byte offset/4 through `__thiscall` pointers: MSVC table
  layout) removed; `KarmaSupport.cpp`, `KScript.cpp` call the virtuals `Retail/GlmLib.h` declares (`EntityGetProperty`,
  `EntityGetChannelCount`, `EntitySetChannelProcess`, `IEntProperty::PropertyGetObject`, `ProcessDestroy`). XMP: no.
- S0: left: `Retail/UnMusicScript.cpp` (DirectMusic) still includes `windows.h`: the music work replaces it.
- S2: `Retail/GlmLib.h` declares `GLM::LIB_SetRandom` natively (not under `U2_STOCK_ABI`) and `GLM_SET_ENGINE_RANDOM()`,
  which `ULegendMesh::StaticInit` (`Retail/UnLegendMesh.cpp`) calls after `TIME_Init` on the same line (no line moves:
  `check()` texts keep their numbers): natively Golem then draws from `appRand`, as stock Golem and Core shared
  MSVCR70's `rand`. Empty in the wine build. XMP: no.
- S2, not done (the STUDY gives it to S1/S2): Engine still declares Golem's classes itself (`Retail/GlmLib.h`), which
  in one native binary is a second declaration of the same classes. Measured: of Engine's 48 classes, 3 are not
  Golem's (`FTreeLink`, `TDatTreeLink`, `VMat3`); 17 virtual names differ (`AnimGetFrameCount/Name/Props/Rate`,
  `FactoryCreateEntity`, `LogTargetOpen/Close/Write`, `MaterialGetBlendMode`, `MemAlloc`, `PropFind`,
  `PropGetFloat/Int/Object/String`, `DeletingDestructor`, ...: Golem's are `EntScriptGet*`, `EntityFactoryNew`,
  `LogOpen/Close/Write`, `MaterialGetFlags`, the `IGemAttrTable` names), interfaces have other names (`IEntFactory`
  = `IEntEntityFactory`, `IEntAnim` = `IEntScript`, `IEntProps` = `IGemAttrTable`), `ELogLevel`'s `LOGLEVEL_2` is
  `LOGLEVEL_Log`, `DWORD` (`unsigned int`) stands where Golem has `unsigned long` (other Itanium names), and
  placeholder slots (`RetailSlotNN`) where Golem has a virtual destructor (two Itanium slots). The switch: Engine
  includes `Source/GlmLib/Inc/GlmLib.h`, its uses take Golem's names (`UnLegendMesh*.cpp`, `KarmaSupport.cpp`,
  `KScript.cpp`, OpenGLDrv's `OpenGLGolem.cpp`: `GOLEM_MATERIAL_FLAGS` becomes `MaterialGetFlags()`), the offset cast
  `(BYTE*)Blueprint + 0x90` a `static_cast`, and the wine Engine.dll's imports from GlmLib are checked to be the same
  names.
- S4 check (first native run): until that switch, Engine's own declaration of Golem's interfaces must have Golem's
  slots under the Itanium C++ ABI, where a virtual destructor fills two slots (complete, deleting) and Visual C++'s
  one. Golem's `RObject` has its destructor at slot 2, so `Retail/GlmLib.h` declares natively (`#if !U2_STOCK_ABI`)
  one slot more after slot 2 in the interfaces that are RObjects in the library: `REntNode`, `REntAttachment`,
  `REntMaterial`, `REntEntity` (`CompleteDestructor` before `DeletingDestructor`: the Itanium deleting destructor takes
  no flags, the one `ULegendMeshInstance::SetEntity` passes is ignored) and `RClass`. Without it every Golem call past
  slot 2 (the entity's model, nodes, materials, the render device's material reads) reached the next function.
  Checked: every other Golem interface Engine calls (`IEntModel*`, `IEntMaterialStage`, `IGemAttrTable`, `IEntScript`,
  `IEntScriptProcess`, `IEntAgent*`, `IEntProperty`, `ILibApp`, `ILogTarget`, `IFile*`, `IEntEntityFactory`,
  `IEntKarmaEvent`, `IMemAlloc`) has no destructor and no overloads in Golem's headers (slots in declaration order on
  both ABIs); the Golem classes Engine derives from (`RObject`, `RGemTreeItem`, `RGemWorkspaceFolder`,
  `RGemBoneHierarchyNode`, `REntPropertyObject`, `RKarmaSetupProp`, `RKarmaImpulseProp`) declare their destructors in
  Engine's view too; their sizes natively (GCC, 32 bits) are the stock ones Engine's view assumes (0x14, 0xd4, 0xbc,
  0x14, 0x74, 0x24), and `IEntEntityFactory` sits at +0x90 of `RGemBlueprintBase` as with MSVC. XMP: no.
- S4 check: GCC (any Itanium-ABI compiler) puts a class's first data member inside the unused tail bytes of its base
  class when the member is narrower than 4 bytes in alignment; Visual C++ and the script linker start it at the base's
  size. The retail game's exporter tags `GCC_PACK(4)` only on members after a bool or a byte, so ten native classes had
  every member one to three bytes early natively (`ABrush.CsgOper`, `AFluidSurfaceInfo.FluidGridType`,
  `AGameInfo.Difficulty`, `AInternetLink.LinkMode`, `AInventory.InventoryGroup`, `ALight.InitialBrightness`,
  `ATrigger.TriggerType`, `AWeaponAttachment.FlashCount`, `UScriptControllerBase.ArgsByte`,
  `UTextComponentBase.FontSize`; `tools/dev/tail-padding.py` on the binary), and every class below them (volumes,
  movers, projectors...): the first native run crashed loading CS_Intro in `AFluidSurfaceInfo::Init`. New post-pass
  of the generated headers `tools/msvcabi/retail-gccpack.py` (run by `retail-dump.sh` after `retail-structs.py`, and
  once on the current headers: 27 first members tagged in `Retail/EngineClasses.h`, `Retail/IpDrvClasses.h`,
  `Retail/ParticleSystemsClasses.h`, `U2AI/Inc/U2AIClasses.h`); the two hand-written headers by hand
  (`Engine/Inc/UnFluidSurface.h`, `UI/Inc/UIComponents.h`). `GCC_PACK` is empty under Visual C++: the stock-ABI build
  compiles the same. XMP: its exporter tags them (engine-ut2004's rule).
- S5c: `Retail/GlmLib.h` declares the library's `unsigned long` as Golem does (`GlmUnsignedLong`: `unsigned int`
  where `long` is 64 bits) in its 10 declarations that had `unsigned long` (`LOG_Init`, `LOG_AddTarget`,
  `MEM_CreateMemoryFile`, `RClass::AddInterface`, `NodeSetIndex`/`NodeGetIndex`, `GemItemGetImageListIndex`,
  `GemWorkspaceFlush`): at 64 bits Golem's functions have `unsigned int` there, another Itanium name, and the link
  stopped on them. The same type as before at 32 bits and under `U2_STOCK_ABI`. XMP: no.
- S5b: Engine's view of Golem's classes (`Retail/GlmLib.h`) has Golem's layouts at every width. It wrote the 32-bit
  stock layouts as byte blocks (`BYTE mRefPtrOwner[0x10]`, `mUnknown14[0xbc-0x14]`, ...), so at 64 bits every class
  the engine allocates, derives from or reads into was too small or read at the wrong offsets (`RObject` 0x18 against
  Golem's 0x28; the workspace 0xf8 against 0x168, with `mTime` at 0xf0 against 0x160; the ragdoll's `KarmaSetup`
  members 0x10 early). Now the members are declared with Golem's types: `RObject`'s and `REntNode`'s reference list as
  four pointers, `CGemRefString` a 32-bit index (Golem's; was `void*`), `RGemFolder`'s, `RGemWorkspaceFolder`'s and
  `RGemBoneHierarchyNode`'s members as `Inc/GlmGem.h`/`GlmGemNode.h` have them, `RKarmaImpulseProp::mImpulses`.
  Checked by a probe that prints `sizeof`/`offsetof` of every member the engine uses from Golem's own headers and from
  the engine's view, at 32 and 64 bits (all equal; Validation, S5b). Same layouts at 32 bits, so the stock-ABI objects
  are unchanged. XMP: no (Golem is retail).
- S5b: three reads at Visual C++ offsets into Golem objects (S5c's list): `(BYTE*)Blueprint + 0x90` (a blueprint as
  its maker of entities) and `Model + 0x6c` (a model's attributes) in `Retail/UnLegendMesh.cpp` are
  `GLM_BLUEPRINT_FACTORY`/`GLM_MODEL_PROPS` (`Retail/GlmLib.h`): the offsets under `U2_STOCK_ABI`, natively the two
  accessors `GLM::GemBlueprintGetFactory`/`GemModelGetAttributes`, which Golem defines with its own declarations
  (`GlmNative.cpp`: a `static_cast` and `mAttributes`); `ImpulseProp + 0x14` (`KScript.cpp`) is the declared
  `RKarmaImpulseProp::mImpulses`. XMP: no.
- S5b: the engine walks a workspace folder's children (5 loops, 7 tests: `Retail/UnLegendMesh.cpp`,
  `UnLegendMeshRender.cpp`) until a link without an owner, which is the ring's head, `mChildren`, whose third word
  Golem leaves 0. That word is 32 bits (`mRetailUnknown18`) followed by padding at 64 bits, so the 64-bit read of the
  "owner" was not reliably 0: `GLM_TREE_CHILD( Link, Item )` stops at the head by its address natively, by the owner
  under `U2_STOCK_ABI` (the stock test, the same tokens). XMP: no.
- S5b: script ints that carry C++ pointers returned by natives and taken back: at 64 bits a pointer does not fit. New
  `Inc/UnPointerWords.h` (included by `Engine.h`) and `Src/Retail/UnPointerWords.cpp`: `ScriptIntFromPointer`,
  `ScriptIntToPointer`, `ScriptIntForget`; casts where pointers are 32 bits (the stock values; the wine objects are
  unchanged), at 64 bits a number from 1 on per pointer, the same for the same pointer, never reused (a forgotten
  one maps to NULL), 0 for NULL; a number no pointer has (a 32-bit build's saved pointer) gives NULL. Used for the
  mesh-node handles `HMeshNode` (`MeshGetNodeNamed`, `MeshGetNodeIndexed`, the seven `MeshNode*` natives:
  `Retail/UnLegendMeshNatives.cpp`, `UnScript.cpp`; the scripts keep them in ints, e.g. U2Weapons'
  `weaponInvGrenadeLauncher.SpoolNode`), the UI's key listeners and the spring's stiffness (UI and game packages).
  XMP: yes, for its own pointer-carrying natives (the same Actor natives).
- S5b: pointer-to-integer casts the 64-bit build warned about (Validation, S5b: the census), through `PTRINT`:
  `UnActor.cpp` (`LightingTag`/`ActorTag` freed), `UnAudio.cpp` (a RIFF chunk's end), `UnIn.cpp` (a member offset),
  `UnSkeletalMesh.cpp` (two 16-byte alignments), `KPhysic.cpp`/`KConstraint.cpp` (`KarmaData`, `KAng3`,
  `KConstraintData`), `AStatLog.cpp` (`Context`, `LogAr`). The script members among them are 8 bytes at 64 bits by
  Core's placeholder table and `PTRINT` in the generated headers (S5a); `PTRINT` is `INT` under `U2_STOCK_ABI`, so the
  stock-ABI code is the same. XMP: yes (the same files).
- S5b: loading a saved game natively. `UGameEngine::Browse` makes the URL of `?load=<n>` as `SavePath + PATH_SEPARATOR
  + "Save<n>.usa?load"`; natively the separator is `/`, which a URL takes for the start of its portal, so
  `..\Save/Save0.usa` became the map `..\Save` with the portal `Save0.usa` ("LoadMap: ..\Save?load#Save0.usa"), the
  load failed and the game went on to its intro map: no saved game could be loaded natively. The URL now has a
  backslash (`UnGame.cpp`, `?load=` and the hub's `?pop`; the file manager turns it into `/`). The same string as
  before under Visual C++ (the wine object is unchanged). Saving was not affected. XMP: yes (its Linux build).
- S5b: `UInput::StaticInitInput` (`UnIn.cpp`) describes the key aliases (`FAlias`: an FName and an FString) to the
  config loader as a struct of `sizeof(FName) + sizeof(FString)` bytes with the command at `sizeof(FName)`: 16 and 4
  at 32 bits, which is `FAlias`; at 64 bits FAlias is 24 with the command at 8 (the FString is 8-aligned), so the ini's
  aliases were written 4 bytes early and 4 bytes short each, into the FStrings' pointers: the 64-bit game's aliases
  were broken and its exit aborted in `UInput::~UInput` (`free` of a bad pointer). Now `sizeof(FAlias)` and
  `STRUCT_OFFSET(FAlias,Command)`: the same constants at 32 bits (the wine object is unchanged). XMP: yes (same code).
- MAPS A/B: the engine code the retail maps' fixed-tick runs parted on, transcribed from the stock with its sum
  orders and stores (`DOUBLE` and `appStoredFloat`, Core's DETERMINISM entry), each function carrying its stock
  address. Collision: the BSP line and box traces (`UnTrace.cpp`: `::LineCheck`, `ClipTo`, `BoxLineCheck`,
  `UModel::LineCheck` and its box-hit truncation), the cylinder check `UPrimitive::LineCheck` (`UnPrim.cpp`, whole),
  the static mesh line and swept-box checks and their triangle clips (`UnStaticMeshCollision.cpp`), the terrain's
  `LineCheckWithQuad` (`UnTerrain.cpp`: every vector step stored, Core's `FPlane(A,B,C)`, an out-of-line
  `FLinePlaneIntersection`). Movement: `AController::ApplyBasicTacticalMoves`, `APawn::moveToward`, `physWalking`'s
  floor constant ((1.9 + 2.4) * 0.5 at 53 bits; ours folded it as floats), `AActor::LocalToWorld`'s closed form.
  `AActor::GetNetBuoyancy` is the stock's, not XMP's: outside water it line-checks down through the brush of every
  touched physics volume and takes half the most immersed part with that volume's fluid friction (M03B4's lift).
  `APawn::stepUp` leaves its step vector unset for a walking pawn other than the player that runs into an actor
  blocking navigation or stepping (Legend's test); the stock then reads its stack slot, where the `ULevel::MoveActor`
  called just before at the same depth kept a vector of its own frame (traced under winedbg's gdb proxy): MoveActor
  leaves that vector in `GRetailMoveActorFrame` as the stock writes it and stepUp starts from it (`UnLevAct.cpp`,
  `UnPhysic.cpp`). Rendering, which decides what ticks (an emitter whose `IdleTime` stops it ticks only while drawn):
  `FConvexVolume::SphereCheck`/`BoxCheck` take the stock's Visual C++ SSE path (four planes at a time in single
  precision, the planes left over only while the volume is inside all the first ones; ours had it under
  `__HAS_SSE__`, Visual C++ only), emulated with floats rounded one by one on every platform; `ExtrudePolygon`'s
  sums; the view frustum's far plane is the view zone's own `DistanceFogEnd` (XMP's `Max` with the controller's is
  not in the stock); the camera's projection is the stock's `FPerspectiveMatrix(FOV, Width, Height, MinZ, MaxZ)`
  form. Cinematics: `FBezier::Evaluate` for matinee paths (`UnEmitter.cpp`) and `ASceneManager`'s `GetLocation`,
  `GetRotation` and `Tick` (`UnSceneManager.cpp`). Particles (`ParticleSystems/Src/UnForces.cpp` and the
  salamander's emission): the forces step with the stock's stores and time step. Golem channels
  (`CLegendMeshTicker::Tick`, `Retail/UnLegendMeshAnim.cpp`) advance their frames, blends and last frame at 53 bits
  and store once; the native builds rounded the step before the sum. Results: "Validation", MAPS A/B. XMP: no (the
  retail engine's code; XMP's own builds are another set of DLLs).
- AUTOFOV: a viewport wider than 4:3 is drawn Hor+ (`[ufront.AutoFOV]`, Engine/Config/README.md; `UnRender.cpp`
  `ufrontEffectiveFov`, `ufrontActorFov`), engine-ut2004's and engine-uc2's AutoFOV on this engine's paths. The FOV is
  widened where each projection is made: the view's scene node (`UGameEngine::Draw`, the precache's too); an actor
  with its own FOV (Legend's `ActorFOV`) in `FDynamicActor::Render`, and the view's FOV put back after it widened in
  the same way (U2Weapon's effects that need the world's depth buffer are drawn there with the weapon's FOV);
  `Canvas.DrawActor`, through which U2Weapon draws the weapon and its other first-person effects with the weapon's
  `ActorFOV` (`DrawWeapon`, `DrawDecos`); `Canvas.Project` and `DeProject` (the rocket launcher's marks). The UI's own
  projections (`UPlayerID`), particles, coronas and sprites take the scene node's matrices. Unlike those ports the
  player's `FovAngle` is not changed for the frame: the HUD's script reads it inside the frame (`HandleTargetDetails`:
  the sniper scope's rings and zoom bars, the rocket launcher's look-at cone), so script (the weapon's placement,
  `Pawn.CalcDrawOffset` from `U2Weapon.Tick`, included), the mesh LOD and the projectors' visibility radius keep the
  player's FOV and only the projections widen. Every FOV drawn takes the same factor in tangent: U2Weapon's effects
  with `bWorldFOV` are mounted on the first-person mesh and drawn with the world's FOV, so they sit on the barrel only
  while the weapon's and the world's FOV keep the stock's proportion (engine-ut2004's `WeaponScale` blend, tried,
  left the muzzle flash where it was while the gun grew). A view of the reference aspect, to 1e-4, keeps its FOV
  exactly. The UI's scale containers (the sniper scope, the menus' backgrounds) stretch to the viewport as in the
  stock. A wider view draws more of the level and what is drawn ticks (emitters), so a fixed-tick run at 2:1 parts
  from the 4:3 run, as a wider FOV at 4:3 would; the stock's own 2:1 view (AutoFOV=0) runs as 4:3 does. Results
  (native 64-bit, fixed ticks in m01a): at 1024x768 the four runs end on their numbers (27828, 9509, 9310, the fight
  22582 with its checkpoints) and the shots are AutoFOV=0's but for the ~70 pixels two identical runs differ by; at
  1536x768 the middle 1024 columns are the 4:3 shot's (the world, the Skaarj, the gun, the crosshair) but for the
  snow and the HUD's corners, and in a burst the muzzle flash leaves the barrel at both; the world 90 is drawn at
  112.62, the weapon's 60 at 81.79. The web's AutoFOV tests (4:3 kept, a live resize to 24:9 widened, the off
  switch) pass. XMP: could (the same paths).
- XMP: `ULevel::ServerTickClients` filled its replication priority list with `PriorityActors[ConsiderCount] =
  PriorityList + ConsiderCount++;`. Since C++17 the right side of an assignment is evaluated first, so GCC stored
  each pointer one slot later than Visual C++ 7 did, the first slot stayed unset and the priority `Sort` read it:
  a native dedicated server crashed at the first tick a client was in. The increment is its own statement now (as
  the retail branch has it); a syntax-only GCC pass with `-Wsequence-point` over every source finds no other such
  expression. Checked: two native clients join a native server and stay. XMP: this is XMP.
- XMP: AutoFOV on XMP's paths (the AUTOFOV entry above). The implementation and `[ufront.AutoFOV]` are shared; XMP's
  own projections widen alike: the view's scene node and the two precache passes' (`UGameEngine::Draw`),
  `Canvas.DrawActor`, through which XMP draws the first-person weapon with the weapon's `DisplayFOV` (XMP has no
  `ActorFOV`), and `Canvas.Project` and `DeProject`. `UPlayerID` (the player tags), particles and coronas take the
  scene node's matrices; the mesh LOD, the shadow projectors and the visibility radius keep the player's FOV, as in
  the retail game. XMP's `Default.ini` carries the section as the retail one does. Results (native 64-bit,
  XMP-Garden, fixed ticks, the pawn deployed): at 1024x768 the base 85 is drawn at 85 and the weapon's 60 at 60; at
  1440x540 at 122.76 and 98.21, the weapon in its 4:3 place relative to the view's centre; both runs end on random
  number 22563 at tick 905.
- XMP: the HUD keeps its shape on any viewport. The Community Edition's HUD scaling (`[Intro.UltraMonkey] HUDScale`,
  720P by default) lays the HUD out on 1280x720 (1600x900, 1066x600) in scale containers that the UI scales by
  `SizeX/W` and `SizeY/H` apart (CE UI.dll 0x100afb40, as ours): exact at 16:9, squeezed to 0.75 at 4:3 and
  stretched 1.5 times at 24:9 (the radar and the crosshair ovals). A scale container centred on the screen
  (`Align=HardCenter,HardCenter`: the HUD's panels, the radar, the crosshairs, the player tags; no retail container is)
  now takes one scale for both axes, the smaller of the two (`UScaleContainer::LayoutScale`), and lays out on the
  viewport's size at that scale (`GetBoundsI`), so what its edges anchor stays on the viewport's edges; the renderer
  scales about the viewport's centre, where the container is centred, so nothing else changes. Content placed by
  hard alignments (against the root: the crosshair, the sniper scope's stretched container inside it) sits where it
  did. Not in the stock-ABI build. `-UFRONTLOG` logs `[AutoFOVUI] viewport=WxH aspect=A hudScale xF`, F the scale
  against the stock's horizontal one. Check, native64 XMP-Garden deployed: at 1280x720 the stock's scale (x1);
  at 1440x540 x0.6667, the panels on the edges with their 16:9 shapes, the radar and the crosshair round; at 1024x768
  x1 horizontally, the radar round where the stock squeezed it; the menus and the title screen as before.

## Golem (GlmLib) and FEAST

- S0: `GlmCore.h`: `GLM_LAYOUT` (the stock Golem layouts, 32-bit MSVC) is empty without `U2_STOCK_ABI`. The rest of
  Golem's portability is S2's.
- S0: FEAST node headers (`Thirdparty/Feast/Inc/StandardFeastNodes.h`, `UI/Inc/UIFeastNodes.h`,
  `U2Dialog/Inc/DialogFeastNodes.h`): the `T` macro (a node's own id, `__LINE__-2`) for every compiler but MSVC proper
  (was clang only). XMP: yes, for its UI's nodes.
- S0: `FeastExpressions.h`: the iterators specialized a member template inside its class (`template<> struct
  NodeType<0>`), which GCC rejects; off MSVC they are partial specializations through a dummy parameter
  (`FEAST_NODETYPE`, `FEAST_NODETYPE_OF`; the MSVC form is unchanged). XMP: yes.
- S0: `UI/Src/ActionEvents.cpp`: `WITH_FEAST` for `_MSC_VER || U2_RETAIL` (our `Source/Feast` is portable), so the native
  UI evaluates `Exp(...)` as the game does instead of leaving values unchanged. XMP: yes once it links `Source/Feast`.
- S2: Golem compiles and runs natively (g++ -m32), the wine DLLs unchanged. The native set is build.py's `GlmLibSA`
  with `native_exclude` (`GlmHook.cpp`, `GlmForward.cpp`, `GlmToolStubs*.cpp`): no hooks, forwarders, or stubs bound
  by MSVC linker pragmas. XMP: no for all S2 entries (XMP has no Golem), unless said.
- S2: `Inc/GlmPlatform.h` (new, included first by `GlmLib.h`): off `_WIN32` the MSVC calling-convention keywords
  (`__cdecl`, `__stdcall`, `__thiscall`, `__fastcall`) are empty, `_stricmp` is `strcasecmp`, `_finite` is
  `__builtin_isfinite`, and the `PLAT_` functions of `Src/GlmPlatform.cpp` (new; POSIX, empty under `_WIN32`) are
  declared: the monotonic clock (`clock_gettime`), file names (`\` to `/`, then each missing part of the path looked
  for whatever its case, since the data names files in any case), `chdir`/`getcwd`/`_fullpath` with Golem's
  backslashes, finding files (`*.*` is every name as on Windows; sorted by name whatever the case, as NTFS gives
  them), and a reader of `.ini` values for `U2.gws` (as `GetPrivateProfileStringA`). `GlmLib.h`: `GLMLIB_API` is
  empty off `_WIN32` (Golem is linked into the program).
- S2: Win32 imports, file by file, under `#if defined(_WIN32)`, with file-local stand-ins of the same names otherwise,
  so the code reads as the stock does: `GlmLog.cpp` (no message box: an alert line has gone to the log already, and
  the engine starts the log without the alert flag; `QueryPerformanceCounter` from the clock in nanoseconds),
  `GlmCore.cpp` (no module handles; no plug-ins: the only one, `Plugins/UnrImp.gpi`, is the editor's Windows DLL, and
  one found is logged; no module list; `_msize` is `malloc_usable_size`), `GlmFile.cpp` (`_findfirst`/`_chdir`/`fopen`
  through the platform layer), `GlmGemWorkspace.cpp` (`GetPrivateProfileStringA`; every drive local and writable;
  `Sleep(0)` nothing), `GlmAbilities1.cpp` (`APlaySound` plays no `.wav` of its own natively: logged).
- S2: the x87 forms (inline `fsqrt`/`fsin`/`fcos`/`fpatan`, and the MSVC runtime's `_CIacos`/`_CIfmod`/`_CIasin`
  called by inline `call`) only under `U2_STOCK_ABI`; otherwise `__builtin_sqrt/sin/cos/atan2/acos/asin/fmod` in
  double (`GlmEntityPrivate.h`, `GlmAbilities1Private.h`, `GlmAbilities2Private.h`, `GlmBones.cpp`, `GlmRagdoll.cpp`,
  `GlmNodeAbilities1.cpp`). The values agree but for rounding in the last places, so animation drifts by rounding,
  not by logic.
- S2: MSVC-ABI calls made portable: `GEM_STATIC_NEW` (`GlmGemClasses.cpp`) called constructors by their MSVC
  mangled names through asm labels; natively placement new, sized by the compiler (`sizeof`, not the stock size: the
  Itanium layout of a class can differ). `GlmStandalone.cpp` named two `StaticGetClass` by MSVC names; natively
  `GlmFrames.cpp` (where the classes are declared) has a function for each. The `GlmSlot<>` calls by MSVC slot number
  are the hybrid build's only (the stock random generator), and the source-control calls by slot number
  (`GlmGemFile.cpp`, `GlmGemWorkspace.cpp`) are under `U2_STOCK_ABI`: natively unreachable, since
  `VSS_CreateDatabase` (`GlmTool.cpp`) makes no database.
- S2: random numbers: the stock Core and GlmLib both drew from MSVCR70's `rand` (one state). Natively `GlmCore.h`
  has `LIB_SetRandom( int (*)() )` for the engine to hand Golem `appRand`, and `LIB_Random()`, which until then is
  Golem's own copy of the Visual C++ generator with its first seed (1). `GlmRandom`, `AbilRand`,
  `AbilRandomUnit` use it natively, and `AgentRandomMax` is 0x7fff there (glibc's `RAND_MAX` is not). The wine
  build keeps msvcrt's `rand`. (Observation: in the wine build our Core's `appRand` is its own LCG, so there Golem's
  and the engine's draws no longer share a sequence as they did in the stock game.)
- S2: tool-side entries: `GlmTool.cpp` already had them (message boxes logged, no source control, no file dialog).
  New `Src/GlmNative.cpp` (native only): what the DLL takes from the generated stubs: the class objects' storage
  (`sClass`), the classes' `operator delete` (the allocator's `MemFree`, as the stock), and `StaticNew` of the
  classes the game never makes (logged once as `!!NOT PORTED`, as the stubs); likewise `GlmFrames.cpp` (point frames)
  and `GlmGemTree.cpp` (`RGemImageList::sInstance`). The generated copy constructors (`GlmStandaloneClasses.cpp`,
  exports only) are compiled only for `_WIN32` (also in its generator, `analysis/glmlib/mkstandalone.py`).
- S2: `GlmStandaloneData.cpp`: the objects the class registrations at load use (`CRefPtr::sFreeList`, ...) were made
  first by `#pragma init_seg(lib)`, which only MSVC knows; natively `__attribute__((init_priority(1000)))` (without
  it the native program crashed in the first registration).
- S2: `GlmCore.h` now declares what the engine calls and only `.cpp` files declared: `ILogTarget`, `LOG_AddTarget`,
  `LOG_Shutdown`, `TIME_Init/Shutdown/GetTimeRaw`, `PLG_Init/Shutdown`.
- S2, for 64 bits (STUDY C.2, not done): Golem's `unsigned long` (its DWORD, 8 bytes on LP64) is in layouts, file
  reads of 4 bytes and `~0ul` tests; `.gem` object fixups write object pointers into 32-bit slots
  (`GlmGemFile.cpp`, `GlmScripts.cpp`, `mFileValue`); `operator new( unsigned int )` in every class and in
  `GlmCore.h`'s placement new must take `size_t`; `GlmFloatBits`/`Abil2Abs` read a float through an `unsigned long`
  union (works little-endian, but wrong width); `sprintf("%d", long)` in `GlmScripts.cpp:107,157`,
  `GlmGemObject.cpp:657`; `PLAT_FindFirst`'s handles and `long` `_findfirst` handles are fine. Engine's
  `(IEntFactory*)((BYTE*)Blueprint + 0x90)` (`UnLegendMesh.cpp`) is an MSVC offset: a static_cast once Engine
  includes Golem's headers.
- S2, floating point on a 32-bit x87 build: Golem's abilities reproduce where the stock code rounds to float with
  `(float)` casts and assignments (`GlmAbilities1Private.h`); GCC drops such roundings unless compiled with
  `-fexcess-precision=standard` (its C++ default is `fast`; clang always rounds). The native build should pass it
  for Golem at least (the test's CMakeLists does). Windows (and wine) run the x87 at 53-bit precision, Linux at 64:
  `glmdump` sets 0x27f natively on x87; the native engine should do the same at start-up on an x87 build (Core,
  S3/S4) to be near the stock game; SSE builds need neither. XMP: the precision part yes, for any x87 Linux build.
- S2, the check (`Source/GlmLib/test`): `glmdump` loads `U2.gws` and the 226 `.gem` as the engine does, makes the
  entity of each of the 718 blueprints, evaluates level 0's points and normals at rest and for three scripts at 0, 37
  and 81 % of their length, and prints per evaluation the mean and deviation of each axis (tenths of a unit; normals
  hundredths) and every log line; `compare.py` takes one unit of the last place as equal. Native (g++ -m32, its own
  CMakeLists.txt) against the wine build (`build-wine.py`: glmdump.exe on GlmLibSA.dll, in a prefix of its own):
  8337 lines, 8320 equal, 8 within one unit, 9 differ, all of them the Point Plumper ability (`SHARED_Depressurize`
  at 37 and 81 %) on 7 creatures, where 2 to 5 points of a few hundred move by up to 18 units: the skinned points it
  starts from differ by last places only (checked point by point, `-vb` and `compare.py --raw`), and its normal of a
  point from nearly degenerate neighbouring triangles turns. No "Unable to locate"; the one log line, 16 times in
  both, is the data's own ("BindHierarchy: Could not locate bone Dummy23"). The random sequences are equal
  (`glmdump -r`).
- S4 check: FEAST's node and iterator templates (`FeastNode<N>`, `TokenIterator`, `TerminalIterator`,
  `NonTerminalIterator`, `NodeIterator` in `Thirdparty/Feast/Inc/FeastExpressions.h`) are instantiated by UI
  (`ActionEvents.cpp`) and U2Dialog (`DialogCondition.cpp`) with different node sets under the same names; in one
  static program the linker kept one copy of each instance, whose inline code reads its own file's `static` parser:
  the first native run crashed in the UI console's start-up (`NonTerminalIterator<214>::Iterate`, U2Dialog's copy
  with U2Dialog's parser still NULL). In the static native build (`__STATIC_LINK`, not `U2_STOCK_ABI`) the five
  names take the package's name (`FeastNode_UI`, `FeastNode_U2Dialog`, ... by `ThisPackage`), so each package keeps
  its own instances, as each DLL did. XMP: yes if its UI and another package parse expressions in one binary.
- S5c: Golem's 32-bit integers. The stock code is Visual C++'s, where `long` is 32 bits: its `unsigned long` (counts,
  flags, offsets, hashes, every word of a `.gem` file) and `long` are now `GlmUnsignedLong` and `GlmLong`
  (`Inc/GlmPlatform.h`): `unsigned long`/`long` where `long` is 32 bits (Windows and every 32-bit system, so the stock
  build's MSVC names `K`/`J` and the 32-bit native build stay as they were), `unsigned int`/`int` where it is 64 bits
  (LP64), so layouts, file records and arithmetic (wrap-around, `(long)x > 0` sign tests, shifts) are the stock DLL's
  at every width. Every `unsigned long`/`long` in the native Golem set's code was converted mechanically (2,329 lines,
  not in comments or strings: `RegisterCommand`'s type names are parsed text); the Win32 declarations under `_WIN32`
  keep Windows' own types, their native stand-ins at global scope say `GLM::`, and the `GLM_HOOK` lines keep
  `unsigned long` (the hybrid's hook names are their text; they are empty natively). Constants lost their `l` suffix:
  `~0ul` is 64 bits on LP64 and never equals a 32-bit `~0` (19 sentinel tests and assignments: `~0u`); the `0ul` that
  picked `CGemRefString::operator=( unsigned long )` over `operator=( const char* )` is `GlmUnsignedLong( 0 )` (a
  plain `0u` is ambiguous with the pointer). FEAST keeps its own `unsigned long` (its interface; memory only): the two
  `PrsGetLastError( &Line, &Column )` calls in `GlmAgent.cpp` pass FEAST's type. The generator of `Inc/GlmClasses.h`
  (`analysis/glmlib/mkskeleton.py`) writes the same names (checked: it reproduces the converted header). XMP: no.
- S5c: every class's `operator new( unsigned int )` and `GlmCore.h`'s placement new take `size_t` (a compile error
  at 64 bits otherwise; the same MSVC name, `I`, at 32). XMP: no.
- S5c: `.gem` object fixups at 64 bits. The load writes each object number of an object's data (and of its object
  attributes) as the object's address into the 32-bit word, and the data classes read the word back as the object.
  `GemFixupValue( Object )`/`GemFixupObject( Word )` (`Inc/GlmGem.h`) are those two conversions: casts where
  addresses are 32 bits (the stock's, unchanged), elsewhere a number from 1 on per object ever put into a word, kept
  in a table with a hash of addresses (`GlmGemFile.cpp`; never given back, as a stock word keeps a freed address).
  Used by `RGemFile::GemFileApplyObjectFixup` (load and save), `GemFilePostLoad` (links), `CGemAttrTable`
  (`AttrSetObject`, `AttrPostLoad`, `AttrSyncRecords`), the scripts data (two reads, two writes) and the bone
  hierarchy's relays: their file record `{ object, count, first }` was declared with an `RObject*` and read with
  `sizeof` (16 bytes at 64 bits where the file has 8): now the word. A word that holds no number given out is
  logged (`!!GemFixupObject`) and read as no object. XMP: no.
- S5c: other places that took the stock pointer width: `CEntProperty::FromLink` stepped back 4 bytes from the link to
  the property (the table pointer's size): now the member's offset; `FEntRefArray`/`FEntChannelOwnerArray` (the
  hybrid's hooks only) allocated 4 and 8 bytes per element: `sizeof`; `RObject::Cast` and `RGemEntity`'s
  evaluation hash take an address as a number: its low 32 bits (`GlmAddressBits`); `RGemFile::SLink::mPlaces`'
  element size `sizeof(GlmUnsignedLong*)`; the agent compiler's open `random` blocks (addresses of locals on a stack
  of dwords): two dwords each at 64 bits; the ragdoll wrote a collision model's user data at the SDK's 32-bit offset
  (`McdModel` +0x74): natively `McdModelSetUserData`. `STR_Va` reads the arguments behind its format on the stack,
  which only 32-bit x86 has: elsewhere it logs `!!NOT PORTED` and returns the format; its two callers in Golem
  (`GlmAgent.cpp`'s error texts) format with a `va_list` natively (`AGENT_VA_TEXT`). The engine's
  `LegendDatStringPrintf` (`Retail/UnLegendMeshRender.cpp`) hands it the place of its own format, which works at
  32-bit x86 only: at 64 bits it must format with its `va_list` itself. XMP: no.
- S5c: `RGemBonePoints::BonePointsEval` handles a bone without a node (index `~0`) as frame -1: in the stock DLL's
  data the frames follow the 256 done-bytes, so frame -1 lies over the last 60 of them, and the stock's address
  arithmetic wraps at 32 bits. Natively the index is signed and the done-bytes and frames are one block in that
  order (`GlmBones.cpp`), so frame -1 lies where the stock's does at every width; before, the native and standalone
  builds wrote 60 bytes in front of a static array (at 64 bits the unsigned index faulted). The stock-ABI builds
  are unchanged. XMP: no.
- S5c, the check (`Source/GlmLib/test`): CMakeLists options `GLMDUMP_SSE` (32-bit SSE math) and `GLMDUMP_SANITIZE`
  (`-fsanitize=...`, without UBSan's vptr check: a few classes the game never makes have no virtual table
  natively), `-Werror=int-to-pointer-cast` at 64 bits; `glmdump.cpp` uses Golem's types and prints them as
  `unsigned long`. Results: "Validation".
- S5c: packed rotations (5 bytes each: a 24-bit axis and a 16-bit angle) were read through `unsigned long*` and
  `unsigned short*` casts at any address (`AbilUnpackRotation`, `GlmNodeAbilities1.cpp`); natively through
  `GlmReadUnaligned<T>` (`GlmPlatform.h`: a `memcpy`; the cast under `U2_STOCK_ABI`): misaligned loads are undefined
  in C++ and fault on some ARM loads. XMP: no.
- S5c, FEAST (`Source/Feast/Src/PrsMain.cpp`): `CPrsParseProd::operator==` compares this production's items with
  another's for this one's count, reading past a shorter one's array, as the stock library does (heap bookkeeping
  there, never a rule, so the answer is "not equal"; AddressSanitizer stops on it at 64 bits). Natively it answers
  that without reading past; the stock-ABI build keeps the stock read. XMP: yes, if its UI links `Source/Feast`.
- S5b/S5d: `Src/GlmNative.cpp` (native only) defines `GemBlueprintGetFactory` and `GemModelGetAttributes` for the
  engine, which read a blueprint's entity factory and a model's attributes at Visual C++ offsets (Engine, S5b).
  `Src/GlmRagdoll.cpp`: natively the engine's Karma memory and pool tables are not copied over Golem's when they are
  the same tables (Karma, S5d). XMP: no.
- MAPS A/B: `RGemBoneHierarchyNode::NodeGetCoords` (0x10097d20, `GlmGemNode.cpp`) composes a node's frame with its
  parents' at 53 bits: the offset scaled by the parent's scale unrounded, its turned sums stored before the parent's
  origin is added, every row summed in the stock's order and stored; ours kept the float expressions in registers.
  From the stock's own local frames (m01c's ragdoll set-up, 21 chains) it gives the stock's results bit for bit.
  XMP: no.

## U2AI, U2Dialog and the game packages

- S0: `U2/Inc/U2Structs.h`: `BITFIELD bPlayed:1 GCC_PACK(4)`: GCC packs a bitfield after a `BYTE` into its unit, MSVC
  starts a new one (FSoundInfoT is 20 bytes in the stock U2.dll and the script). XMP: no (retail struct; XMP's generated
  headers already write `GCC_PACK(4)` on such bitfields).
- S0: `ParticleSystems/Src/UnForces.cpp`: `AProjector::InitializeProjector()` called as the virtual `AProjector.h`
  declares, not through slot 100 by hand (an MSVC slot number). XMP: no (retail).
- S1: one static binary holds what each DLL had to itself, so the first link stopped on duplicates between UI and
  U2Dialog: `Thirdparty/Feast/Inc/DataType.h` defines `GetGStringMap()` and the seven `DataType::As*` out of line in
  a header both include (`FeastExpressions.h`): natively they are `inline` (`DATATYPE_LINKAGE`, empty under
  `U2_STOCK_ABI` or without `__STATIC_LINK`), one copy and one string map for both. `U2Dialog/Src/ImportDialog.cpp`
  has its own `GetGFilename()` beside the UI's (`ImportUI.h`): natively renamed `GetGDialogFilename` by a macro (also
  inside ImportUI.h's `NEXT_TOKEN_LOCALIZED` expansions there), line numbers kept. XMP: the same if its UI and
  another package share FEAST's DataType.h in one binary.
- S5b: the particle systems' archives (`ParticleSystems/Src/SerializeParticles.cpp`, used by
  `UParticleTemplate::Serialize`, so in packages and saved games) write each particle and force-variables object as a
  32-bit key, then, the first time, its class and data; loading tells objects apart by the key. The stock key is the
  object's address (`*this << *(DWORD*)&P`): at 64 bits a save wrote the low half (keys of two objects could be
  equal) and a load filled the low half of a pointer whose high half was left as it was. Natively the loader reads
  the key into a `DWORD` and the saver numbers the objects of an archive from 1 (`SaveParticles::KeyOf`, a map of
  addresses in `Inc/SerializeParticles.h`), so native saves no longer depend on where objects lie; the stock code is
  kept under `U2_STOCK_ABI`, and files of either kind load in either build. XMP: yes (its particle systems).
- S5b: UI. The key listeners `UIConsole.AddKeyListener`/`AddKeyEventListener` return to script (`U2Weapon.MagicKey`)
  and `Remove*` take back the `ActionEvent*`: through `ScriptIntFromPointer`/`ScriptIntToPointer`, the number
  forgotten when the listener is deleted (`UUIConsole.cpp`). Hashes of pointers keep their low 32 bits through
  `PTRINT` (`UIComponents.h`, `UnUIRenderTypes.h`). Pointers archived as a 32-bit "there is one" word
  (`ActionEvents.h`, `ActionEvents.cpp`, `SerializeUI.cpp` x4, `UComponent.cpp`, `UIComponents.cpp`,
  `UMouseCursor.cpp`: `Ar << *(DWORD*)&P`) use Core's `AR_POINTER_WORD` (S5a, `UnArc.h`: the stock expression under
  `U2_STOCK_ABI`). XMP: yes (its UI).
- S5b: U2Dialog. `DialogCondition.cpp` archived a node's condition pointer with `Ar.ByteOrderSerialize( &C,
  sizeof(C) )`: 8 bytes at 64 bits where every map's and save's dialog node has 4, so at 64 bits each dialog node read
  4 bytes too many. Now `AR_POINTER_WORD` (4 bytes at every width; the stock expression under `U2_STOCK_ABI`). The
  member `DialogNode.Condition` (`DialogCondition*`, a script int) is one of Core's placeholders (S5a). XMP: no.
- S5b: ParticleSystems' `SpringForce.StiffnessPtr`, a script int holding the address of another object's float
  (`USpringForce::SetStiffnessRef`, from the tarp builder) and, unlike the other pointer ints, saved: through
  `ScriptIntFromPointer`/`ScriptIntToPointer` (`UnForces.cpp`); a value a 32-bit build saved reads as no reference at
  64 bits, where the stock code read a stale address. No retail map has a spring or a tarp (`grep -a` of the maps).
  XMP: yes.
- LANGUAGES: conversations and speech in the game's language. The European release (French, Spanish, Italian)
  installs its dialog files and voice lines over the English ones, at the same paths; the stock engine reads them
  from one place in every language (`[Core.System] DialogPath`, ALAudio's `..\Voice\`), so one tree could hold one
  language. In a language other than `int` a dialog folder is now read from `<DialogPath>\<language>\<folder>` when
  that holds dialog files (`ImportDialog.cpp` `GetDialogFolder`; `FindDialogFiles`, `LoadDialogFiles` and the
  `File.Node` names of other files of the folder take the same one), a folder at a time because a conversation's
  files name each other's nodes; and each voice line from `..\Voice\<language>\<path>` when that file is there, else
  the English one (`ALAudioRetail.cpp` `VoicePath`, for `GetOggDuration`, `PlayVoice` and `StopVoiceFile`), a file at
  a time because the localized sets lack lines the English has (the European discs lack 68 to 84 of the Steam
  release's voice files, none of them named by a dialog). The checks are the file manager's `FindFiles` and
  `FileSize` (natively case-insensitive through `appUnixPath`; on the web WasmFS entries of the page's manifest, so a
  missing file is a lookup and no request). In `int` no call is added. Results (native 64-bit, TutA for 170 s headless
  with OpenAL's null device, every file call traced): `int` opens the three dialog files of `Dialog/TutA` and the 14
  voice lines the cut-scene plays, and its 556 calls under `Dialog/` and `Voice/` (listings, case lookups, stats,
  opens) are the baseline engine's (`native` before the change), call for call; `frt`, `est` and `itt` open the same
  three files from `Dialog/<language>/TutA` and the same 14 lines from `Voice/<language>/` and no English one, where
  the baseline engine in `frt` reads the English ones; with `Dialog/frt/TutA` and two French lines taken away, `frt`
  reads the English folder, those two lines in English and the other twelve in French, with no error. The stock-ABI
  `U2Dialog.dll` links with its 299 exports, and only `ImportDialog.cpp`'s code differs from the baseline's. On the
  web (the frontend's `unreal2` target serving the language files) each language opens the same files through the
  page's file system, nothing of another language, and a localized file that is not served is never requested.
  XMP: no (the retail game's dialogue).

## Karma

- S4 check: a defect of the recovered Karma (`metoolkit-karma-decomp` 69ec365, also in ef0d77d), to be fixed in that
  repository's generator: `CxSmallSort`'s table (`_ZTV11CxSmallSort`, `src/McdCommon/CxSmallSort.c`) has the
  deleting destructor (D0, which ends with `operator delete(this)`) in both destructor slots, where the gcc 3.2
  library has the complete-object one (D1) first. `CxSmallSort::Delete` calls slot 0 and then frees the object with
  `MeMemoryAPI.destroy`, so every `McdSpaceDestroy` frees the space twice. UT2004 never destroys an McdSpace; the
  retail game destroys the level's (`KTermLevelKarma`) at every level change: the first native run aborted
  ("double free") leaving CS_Intro. Until the generator gives the D1 slot, Engine destroys the space through
  `KSpaceDestroy` (`KUtils.cpp`, native only; `U2_STOCK_ABI` maps it to `McdSpaceDestroy`): while the table's two
  slots are the same function, `MeMemoryAPI.destroy` skips that one block during the call; with a fixed table it is
  `McdSpaceDestroy` itself. XMP: only if it destroys McdSpaces.
- S5d: the recovered Karma is pinned: root `CMakeLists.txt` `KARMA_DECOMP_GIT_TAG` defaults to
  69ec365c7752ef40cec3f75634b8ebc5b5dea444 (the repository's `main` when pinned; `-DKARMA_DECOMP_GIT_TAG=main`
  follows the branch; a full clone for a commit, since a shallow one needs a name), and a local checkout
  (`U2_DEPS_DIR`) at another revision is reported at configure time. Why: the LP64 defect the STUDY names
  (`IxSphylLineSegment` read a capsule's radius and half-height at the i386 offsets +0x10/+0x14, the low halves of
  two pointers at 64 bits, so every line check against a ragdoll capsule, shooting a ragdoll, tested an address as
  the radius) is fixed in that repository by 7ff6a73 ("the line-segment registry types IxSphylLineSegment's capsule",
  tested by its `lineseg_lp64.sh`), an ancestor of the pin, as are its earlier LP64 repairs and 08e51c0 (float
  sentinels: a missed ragdoll bone is a miss again). `deps/metoolkit-karma-decomp` is at the pin. The CxSmallSort
  defect above is still in it. XMP: the same pin when it links Karma.
- S5d: one Karma for the engine and Golem. The stock `Engine.dll` and `GlmLib.dll` each link their own copy; the
  game's ragdolls live in the engine's world: `ULegendMeshInstance` gives each entity a "KarmaSetup" with the
  engine's framework, level space, bridge, world and its `MeMemoryAPI`/`MePoolAPI`, which Golem's copy then took as
  its own by copying the two tables over its own (`GlmRagdoll.cpp`). In the one native binary both are the same
  object: the copy was a `memcpy` onto itself (overlapping: undefined); natively it is skipped when the tables are
  the same (`U2_STOCK_ABI` unchanged). What the copies used to keep apart and is now shared, checked: the memory and
  pool tables (above: now the engine's for both, as the stock Golem made them), the message handlers (`MeSet*Handler`:
  only the engine sets them, so Golem's Karma messages reach the engine's log), the solver's scratch (`MdtKea`'s
  pool stack, the partitioner's buffers: used within a world's step, and worlds are stepped one at a time); frameworks,
  spaces, bridges and worlds are objects (Golem's own world, made only for an entity without "KarmaSetup", is a
  second framework beside the engine's, which `McdInit` allows). Left: Golem's own world destroys its space with
  `McdSpaceDestroy` (`KarmaWorldRemoveUser`), so the CxSmallSort double free above would hit it too; the game never
  makes that world (every level entity gets "KarmaSetup"), the standalone test may. XMP: no (no Golem).
- S5d check: a second defect of the recovered Karma, at every width and in every revision on this machine (69ec365,
  ef0d77d, a46ee42), to be fixed in that repository's generator: `MdtUpdatePartitions`
  (`metoolkit_decomp/src/Mdt/MdtPartition.c:264`). After partitioning it clears the "added" flag of the constraints
  it added, in a loop unrolled by four; the first iteration of the remainder reads `ppMVar2 = addedConstraints +
  iVar16` in Ghidra's dump (`lab/out14/MdtPartition.o.c:233`), but the product has `ppMVar2 = (kd_alloca_iVar16 =
  alloca(po->maxBodies * sizeof(MdtBaseConstraint*)))`: `ghidra_clean.py`'s `materialise_alloca_frame` took the
  index `iVar16` (the same variable held the negative size of the first alloca at the function's start) for an
  alloca site. So in every step with a constraint count that is not a multiple of four the code clears a bit through
  an uninitialised stack word, and that constraint keeps its flag and is left out of the next steps' partitions.
  Found by the first native ragdoll: native32, m01a, a Skaarj killed in the test run, SIGSEGV in
  `MdtUpdatePartitions` from `MdtWorldStep` (`KTickLevelKarma`) at the first step of the ragdoll. Not changed here
  (generated sources are never edited); until the generator gives the index, native ragdolls fault or corrupt. XMP:
  the same for any Karma constraint (UT2004's vehicles and ragdolls run the same code).
- S5d check: a third, LP64 only, in the same revisions: `CxSmallSort::Remove`
  (`metoolkit_decomp/src/McdCommon/CxSmallSort.c:691`), the second loop over the pairs of the removed model with the
  models after it, reads each one's model as `*(void **)((kd_iptr)(this->mRepList->mAABBMarkers + -1) + local_30)`
  with `local_30 += 0x98`: i386 arithmetic (Ghidra's dump has it so, `lab/out14/CxSmallSort.o.c:680`), where
  `CxSmallSortRep` is 152 bytes with `mModel` 20 bytes before `mAABBMarkers`; at LP64 it is 296 bytes with `mModel`
  at 24 and the markers at 56, so the loop hands `McdModelPairManagerDeactivate` a word that is no model (0x2 in
  the run) and it faults. The first loop is typed (`this->mRepList[inID].mModel`); the second should read
  `this->mRepList[iVar10].mModel`. Found by the first 64-bit ragdoll: when its ability ends, Golem's
  `RKarmaEntityState::StateTeardown` takes its parts out of the level's space (`McdSpaceRemoveModel`) while they
  touch each other. Not changed here; to be fixed in the generator's LP64 passes. XMP: the same at 64 bits.
- S5d check: a fourth, LP64 only: `DestroyContactGroupReferences` (`metoolkit_decomp/src/Mst/MstUtils.c:697`, the
  world handler `MstSetWorldHandlers` installs for a destroyed contact group) clears the model pair's `responseData`
  with `*(undefined4 *)(...) = 0`: a 4-byte store into an 8-byte pointer, whose high half stays, so the pair still
  "has" a contact group. Golem's ragdoll teardown destroys its bodies (and with them their contact groups) before
  taking the models out of the space; `MstBridgeUpdateTransitions` then resets the pair's dead group and faults
  (`MdtContactGroupReset` -> `MdtConstraintIsEnabled`). The store should be pointer-wide. Not changed here (the
  generator's narrow-store handling). XMP: the same at 64 bits.
- S6: the four defects above are fixed in the build by patches this repository carries until the recovered Karma's
  generator has the fixes: `patches/metoolkit-karma-decomp/` (`series` and one `git apply` diff per defect, each with a
  header saying what it fixes, at which widths, which part of the generator has the defect, and when to drop it;
  `patches/README.md`): 0001 `CxSmallSort.c` gets the complete-object destructor `_ZN11CxSmallSortD1Ev` (the deleting one
  without its `operator delete`; the gcc 3.2 `libMcdCommon.a` of the SDK defines D0, D1 and D2) in slot 0 of its table;
  0002 `MdtPartition.c:264` `ppMVar2 = addedConstraints + iVar16`; 0003 `CxSmallSort.c:691`
  `this->mRepList[iVar10].mModel`; 0004 `MstUtils.c:697` the pointer-wide store. How: the root `CMakeLists.txt` only
  populates the fetched source (`SOURCE_SUBDIR populate-only`), and `cmake/U2PatchedSource.cmake` copies what the build
  compiles (`CMakeLists.txt`, `metoolkit_decomp/`, `metoolkit/include/`) into `<build>/_deps/metoolkitkarmadecomp-patched`,
  applies the series with `git apply` (outside any repository: `GIT_CEILING_DIRECTORIES`, since a build folder sits
  inside this work tree), brings the copy up to date file by file (only changed files are written, so a reconfigure
  recompiles nothing and dropping a patch recompiles its file), and the build adds that copy; the same for a
  `FetchContent` download, a `U2_DEPS_DIR` checkout or `FETCHCONTENT_SOURCE_DIR_METOOLKITKARMADECOMP` (Android's
  `-PkarmaDir`), none of which is written to. A patch whose reverse applies is already in the source: skipped with a
  warning to drop it; one that does neither stops the configure. `U2_KARMA_PATCHES=OFF` builds the source as it is.
  Why patches and not an edit: the sources are generated and the fixes belong in the generator (that repository's
  rule), but the game needs working ragdolls now. XMP: the same patches when it links the recovered Karma.
- S6: with 0001 the engine's `KSpaceDestroy` (S4's workaround for the double free) is gone: `KTermLevelKarma` calls
  `McdSpaceDestroy` again, and `KarmaSupport.h`, `KarmaSupport.cpp` and `KUtils.cpp` are as before S4 (the stock-ABI
  build compiled `McdSpaceDestroy` there all along). Golem's own world (`KarmaWorldRemoveUser`), which the workaround
  did not cover, is fixed by the same patch. XMP: no.
- S8: patch 0005 `CxSmallSort.c`, `CxSmallSort::New`: every record of `mRepList` is marked free by
  `*(undefined4 *)((kd_iptr)this->mRepList->mAABBMarkers + iVar9 + -0x18) = 0xffffffff` (and `mRepList[1..3]` in the
  unrolled loop), i386 arithmetic where `mID` is 0x18 bytes before the markers. At LP64 the word went to offset 32,
  `mDynamic` and its padding: every free record started "dynamic" (the byte 0xff) with `mID` 0. `Insert`'s
  `SetDynamic(true)` compares that bool with true: GCC's code compares the byte (255 is not 1) and links the record
  into the active list, the NDK clang's tests the low bit (equal) and never links it, and the first
  `McdSpaceFreezeModel` (`KInitLevelKarma`) unlinked it through a null link: Android x86_64 faulted at TutA's load. The
  four stores now write `this->mRepList[i].mID`. At 32 bits the two expressions are the same address; native64 (GCC)
  ends TutA on the same random number with and without it. Seen and not changed: the marker update's culling-table
  branch reads the record's `mCullingID` and `mCullingIndex` as `Link` words (rep+48 for 8 bytes, rep+56), wrong at
  LP64, but only for models inserted with a culling table, which neither the engine nor Golem does
  (`McdSpaceInsertModel`). XMP: the same.
- Karma pin: the five defects above are fixed where they belong, in the recovered Karma's generator, and pass that
  repository's gates (branch `fix/unreal2-karma`, 8690c34 on top of 69ec365). The build pins that revision and builds
  the source as it is: `patches/`, `cmake/U2PatchedSource.cmake`, `U2_KARMA_PATCHES` and the Declare's
  `SOURCE_SUBDIR populate-only` are gone. Where each is fixed:
  - 0001: `ghidra_clean.py` emits each constructor and destructor variant under its own name (D0, D1, D2, as the
    SDK's object defines them; the naming rule is `gen_vtables.structor_variants`), so slot 0 of the table is D1.
  - 0002: `materialise_alloca_frame` refuses a site past the end of the size variable's live range. The stray alloca
    was already in the raw recovery, which is why the i386 acceptance (post-passed against raw) never saw it.
  - 0003, 0005: `fix_member_base_walk.py` takes negative offsets and subscripted chains. The product spells the
    offsets as `offsetof` differences and the cursor steps `sizeof(CxSmallSortRep)`.
  - 0004: `fix_setter_typed_slot.py` asks the width of the access.
  The same pass fixed four siblings in `McdSpace.c`, the `0x98` strides of the three line-segment queries and
  `McdSpaceGetModel`, wrong at LP64 and not reached by the game so far. Still open there: S8's culling-table branch,
  and two narrow pointer stores (`MdtBclAddContactGroup`, `IxConvexTriList`) that are leads only.
  Why UT2004 never met these: its engine has its own broadphase (KFarfield), stepper and contact group handler, and
  calls no `McdSpace*`, `MdtWorldStep` or `MstSetWorldHandlers`. On its native64 build under gdb, none of these was
  entered. Unreal II's Engine and Golem use all three.
  Checked in that repository:
  - the i386 acceptance, 145/145;
  - the LP64 pipeline;
  - the standalone tier, 15/15, with a new McdSpace gate that is 11/11 at both widths and with the NDK's clang;
  - the substitution scenes (MdtPartition is now bit-identical on all three);
  - UT2004's trace gate byte-identical, and its Onslaught smoke test passed.
  Checked here, on native64 against native-sse built from the pinned revision with no patches: `tools/test/ab.py`
  ends TutA on 6876, M08A2 on 9310, m01a's combat with a Skaarj ragdoll on 10832, and TutA to m01a by `open` (Karma
  ended and started again) on 22500, the same random number at both widths. A Golem ragdoll on m01a comes to rest at
  the same place at both widths, as with the patches.
  The pinned commit is not on GitHub yet: a configure that fetches (no `U2_DEPS_DIR` checkout) fails until the
  branch is pushed. XMP: the same pin.
- Karma on wasm: the web build trapped ("function signature mismatch").
  - Two traps:
    - leaving a level, in `CxSmallSort::Delete`'s vtable call;
    - the first test of a ragdoll's collisions, in `McdBatchIntersectBucket`, which called `intersectFn` with four
      arguments where its type takes two.
  - Both are calls through Ghidra's untyped `code` pointers. x86 ignores the argument count and return type; wasm's
    `call_indirect` checks them.
  - The Karma project's generator now types every such call as its callee: destructors take `this` alone, as in the
    shipped object, and `MePoolMallocPutStruct` is fixed as well. Its new wasm gate runs the calls under node.
  - Merged into that repository's `main` (9e2d523, a fast-forward of the branch), and this build pins it.
  - On x86 nothing changes: native-sse and native64 Karma traces of the ragdoll and the level change before and after
    are the same line for line, handle numbers aside.
  - The web build at 9e2d523 leaves levels and runs the m01a combat past the ragdoll to the native number. XMP: the
    same pin.
- Karma against the stock DLLs: a call trace (`Source/KarmaTrace`, `tools/test/karma-trace`; branch
  `test/karma-trace`) records every call the engine and Golem make into Karma.
  - How it is recorded:
    - arguments, results, output parameters, callbacks and each body's state after a step;
    - on the stock `Engine.dll` and `GlmLib.dll` under wine through detours at their Karma addresses, and natively
      through `-Wl,--wrap`.
  - What it shows:
    - The level change TutA → m01a (3690 calls) and TutA's 1805 ticks (7271 calls) are bit-identical to the stock on
      native-sse, native64 and native x87.
    - TutA's different exit number (stock 9509, native 6876) is not Karma: the draws differ from ticks 801–810 with
      every Karma call still equal.
    - A ragdoll's first difference is Golem's input (bone transforms 1–3 ULP off). Replayed with the stock's inputs
      (`karma-replay`), our Karma's per-step results differ from the stock's by what x87 and SSE differ by.
  - The trace found one engine defect: `KInitLevelKarma` set the box friction model where the stock passes the
    normal-force one (fixed: `Engine/Src/KarmaSupport.cpp`).
  - Open: GlmLib.dll links another revision of `MdtSkeletal` than the SDK's `Mdt.lib`, which the stock `Engine.dll`
    and the recovered Karma share. Its angle setters store the sine and the cosine of the half-angle, and its
    stiffness and damping sit at 0x184–0x190. So the bodies a ragdoll's joint limits hold move differently from
    the stock's. No source of that revision is in the SDK or the source drop. XMP: the same.
- XMP: the recovered Karma's convex hull (its hand-written `kd_convexhull.c`, which replaces qhull) built none of the
  133 hulls XMP-Garden asks for (static meshes, the Raptor, turrets: "Could not create Convex geometry", so no
  collision), where the stock qhull builds them all: a mesh is flat only to float rounding, and a tolerance test per
  triangle let one point see two separate patches. Pinned to the revision that decides what a point sees exactly and
  takes qhull's own float tolerances (metoolkit-karma-decomp `e5d7055`, branch `xmp-hull-coplanar`; its gates and
  numbers in that repository). XMP-Garden: no hull fails, and the 120-tick test run ends on the same random number.
  One mesh's hull is larger than the stock's: qhull leaves 4 of its 28 points outside. XMP: yes; retail: the same
  library, not measured.
- XMP: the Community Edition changed functions of its Engine.dll's Karma integration that it does not export, which
  the comparison of 3239's and CE's exports could not see. Found by driving a Raptor into a wall at 1,500 u/s with
  CE's own DLLs, ours, and single DLLs of ours among CE's (`mkrun-xmp.sh <tree> swap`): until the wall the drives
  agreed to 1e-4; there CE's stopped dead and ours, natively and with MathEngine's libraries alike, was thrown up.
  Written from CE's code: the safe-time sweep (KDynStep.cpp `FindModelSafetime`, 0x103b9ce0, UT2004's: spheres
  fitted in each element but a convex mesh, stopped by anything `KShouldStopKarma` names, where 3239's stopped only
  at BSP and terrain, so a static-mesh wall let a fast body into it), a body whose hit cuts the step short keeping a
  tenth of its velocity (`KWorldStepSafeTime`, 0x103ba350), the farfield's intersection by `KIntersect` with
  engine-side aggregate and box-against-level tests (KFarfield.cpp 0x103bbd80, 0x103bb920; KIntersectFunctions.cpp
  is `engine-ut2004`'s file, which CE's code matches), the octree's box in `KUpdateContacts`, the contact softness
  0.008 and penetration cap 0.13 (`KPerContactCB` 0x103d3420) and the sleep thresholds (`KInitLevelKarma`
  0x103d5b20). The Raptor now stops at the wall as CE's does (at the impact 59 u/s left against CE's 61) and rests
  within a few units of it; the Karma-car Raptor climbs that wall in CE's game as in ours. XMP: yes; retail: no
  change (retail view of every file the same).
- Karma pinned to `e1b0a87`, the tip of metoolkit-karma-decomp's `xmp-vehicles`: `e5d7055` (the convex hull above)
  and gates only (car wheels, hinges, cone limits, tyre pairs; LP64 and wasm32 against the 32-bit control), no
  change to the sources the build compiles. XMP: yes; retail: yes.
- Karma pinned to `b699f18`: a convex hull's contacts as the shipped library gives them (its fatness and padding, the
  room for 1000 contacts a call). The Raptor drive of the fixed-tick run ends on 1049 instead of 10582, native 64-bit
  and web alike in all 220 logged generator states; at `e1b0a87` the same native build still ends on 10582. The Raptor
  meets the wall at 1,497 u/s, stops there and rests. The run without the drive is unchanged (12854). XMP: yes; retail: yes.

## Launcher and platform layer (SDL2)

Reference: the stock retail `WinDrv.dll`, decompiled whole into `analysis/ghidra/WinDrv.dll.c` (its own Ghidra project
`analysis/ghidra/WinDrv.dll.{gpr,rep}`); the Windows launcher of the wine build, `Source/Launch/Src/LaunchRetail.cpp`
(unchanged); engine-ut2004's `Source/SDLLaunch` (read only).

- S4a: `SDL2Drv/Inc/SDL2Drv.h`, `Src/SDL2Client.cpp`: the client's settings are the retail WinDrv's (stock
  `UWindowsClient::StaticConstructor` 0x11101090): `RemapMouseEvents` added; XMP's `Coronas`, `DecoLayers`,
  `Projectors`, `PlayerShadows`, `ReportDynamicUploads`, `TextureLODSet` are not in the retail `UClient` (#if !U2_RETAIL);
  compiled defaults from the retail `Default.ini` `[WinDrv.WindowsClient]` (800x600 windowed, 1024x768 full screen,
  MouseSpeed 1.5, MinDesiredFrameRate 25, StartupFullscreen). The WinDrv joystick settings (UseJoystick, DeadZone*,
  InvertVertical, Scale*) are DirectInput's and have no SDL counterpart yet. XMP: keeps its own (its UClient has the
  detail settings).
- S4a: `SDL2Viewport.cpp` keys: Shift, Ctrl and Alt of either side are `IK_Shift`/`IK_Ctrl`/`IK_Alt` (Windows' VK_SHIFT,
  VK_CONTROL, VK_MENU, which the stock WinDrv passes as the key): the retail `User.ini` binds Shift=Walking, Ctrl=Duck.
  XMP's map sends `IK_LShift`..`IK_RControl` (its bindings use them); kept for XMP.
- S4a: typed characters: the retail `UEngine::Key(Viewport,Key)` has no character parameter; the stock window procedure
  gives every WM_CHAR but Enter to it. Natively `USDL2Viewport::TypeKey`: SDL's UTF-8 text decoded, Latin-1 code points
  passed (WM_CHAR's code units of the stock Unicode build), plus the control characters Windows follows Backspace,
  Tab and Escape with. XMP: `Key(Viewport,Key,Unicode)`, ASCII only.
- S4a: mouse as the stock WinDrv reads it through DirectInput (`UpdateInput` 0x11104430): relative `IK_MouseX`/`IK_MouseY`
  axis events for every motion, captured or not (the retail menu cursor, `UMouseCursor`, integrates them times
  MouseSpeed while the mouse is captured: the 1.5 px per pointer px of tools/test/scenarios/u2-goals.scn); the wheel is
  an `IK_MouseW` axis event (120 a notch) then `IK_MouseWheelUp/Down` press and release; only the left, right and
  middle buttons. `WindowsMouseX/Y` follow the pointer while it is not captured (WM_MOUSEMOVE). No `MouseDelta`
  click-to-capture (XMP's): a key press or a click captures the mouse while it is not (stock WM_KEYDOWN and
  WM_xBUTTONDOWN call `SetMouseCapture(1,1,0)`). XMP: absolute GUI pointer through `bShowWindowsMouse`, X1/X2 buttons.
- S4a: `SetMouseCapture` (stock 0x11103fd0): `bWindowsMouseAvailable = !Capture` (the only place the retail driver sets
  it; `ResizeViewport` no longer does, #if !U2_RETAIL), and with FocusOnly nothing else unless the window has the focus;
  capture is SDL's relative mode. XMP: set by `ResizeViewport` from full screen.
- S4a: Legend's remaps (stock `MaybeRemapFunctionKey` 0x11102bf0, `RemappedMouseEvent` 0x11104310): Shift/Ctrl/Alt with
  F1..F12 are F13..F24, IK_Unknown92..9D, IK_UnknownA4..AF (press and release); with `RemapMouseEvents`,
  Shift/Ctrl/Alt with a mouse button are IK_UnknownB1..B9 (the game's User.ini binds them). XMP: no.
- S4a: `TryRenderDevice`: the retail level has two detail modes: `DetailChange(RenDev->HighDetailActors)` (stock
  0x111049b0). `GetLocalizedKeyName` is not in the retail viewport (#if !U2_RETAIL). XMP: its three-level detail.
- S4a: the native launcher is `Source/SDLLaunch/Src/SDLLaunch.cpp` (built as `unreal2-bin`; `Source/Launch` keeps only
  the Windows launchers). For U2_RETAIL: the program's stem `unreal2` is spelled `Unreal2`, so it reads `Unreal2.ini`
  and writes `Unreal2.log` in its folder as Unreal2.exe does (tools/test/scenario.py watches `<stem>.log`);
  `-FLUSHLOG` (each log line flushed, LaunchRetail.cpp's class); the test run (`UnLaunchTest.h`, shared with
  LaunchRetail.cpp): seed 0 right after appInit with -TESTRUN, `Init` at the loop's start, `PreTick` before and `Tick`
  after each engine tick, so -TESTSHOTS, -TESTEXIT, -TESTEXEC, -TESTRANDCHECK, -TESTPAWN work as in the wine build;
  no GStats/GEngineStats (retail has `UEngine::Stats`), no Running.ini, consolecommand= or BENCHMARK (XMP's launcher;
  the retail one has none). XMP: its branch is kept (#if !U2_RETAIL).
- S4a: device replacement (engine-ut2004's idea, by package name instead of class lookup because a static build
  registers a package's classes only when it is loaded): `[Engine.Engine] ViewportManager=WinDrv.*` becomes
  `SDL2Drv.SDL2Client`, and the keys of `[WinDrv.WindowsClient]` that `[SDL2Drv.SDL2Client]` lacks are copied there (the
  player's resolution, MouseSpeed, detail settings); `RenderDevice`, `GameRenderDevice`, `WindowedRenderDevice` naming
  `D3DDrv.*` become `OpenGLDrv.OpenGLRenderDevice`; ALAudio stays. `-NoReplaceViewport`, `-NoReplaceRenderDevice` keep
  the ini's. The change is written back to the run's Unreal2.ini (not in a test run, which detaches the inis). XMP: the
  same with U2XMP.ini's devices.
- S4a: `-ini:<File>:[<Section>]:<Key>=<Value>` (engine-ut2004's `appApplyIniOverrides`) is a static function of the
  launcher, applied right after appInit: in Core it would be an export the stock Core.dll does not have. XMP: the same.
- S4 check: on a 32-bit x87 build (`__i386__` without SSE math) the launcher sets the x87 control word to 0x27f first
  thing in `main`: 53-bit precision, round to nearest, exceptions masked, as Windows (and wine) start a process and so
  as the stock game computes (its Direct3D device keeps it: the stock D3DDrv creates the device with
  `D3DCREATE_FPU_PRESERVE`, behaviour flags `| 2` in `UD3DRenderDevice::SetRes`). Linux starts at 64-bit precision.
  `ucc-bin` does not do it yet. XMP: the same for any x87 Linux build.
- S4 check: `tools/dev/mkrun-u2.sh <build dir> <name> [--link]` makes the native run tree `run/<name>`: the retail
  game's content folders linked, its `System` copied (each time, so a run starts from the shipped inis), windowed at
  start (`StartupFullscreen=False`, as the stock reference runs), an `[OpenGLDrv.OpenGLRenderDevice]` section with the
  options the retail ini gives D3DDrv (no antialiasing, anisotropy 1, detail-texture bias 0.8, no cubic light maps,
  no hardware gamma), and `unreal2-bin`, `ucc-bin`, `libopenal.so(.1)` copied (or linked) from the build. XMP:
  `mkrun-xmp.sh`.
- S3: `ucc-bin` (`Source/UCC/Src/UCCNative.h`, new, native only; UCC.cpp includes it and kept its 730 lines, so the
  wine build's UCC.exe is unchanged): commandlets that load content ask the ini's client for its settings
  (`UClient::GetDefaultSettings`, from the particle systems' loading) and stopped on `WinDrv.WindowsClient`: as the
  launcher, the ini's WinDrv client becomes `SDL2Drv.SDL2Client` with the `[WinDrv.WindowsClient]` keys copied
  (`-NoReplaceViewport` keeps it). `verifyclasses` for the retail game: the retail headers carry no member lists, so
  `tools/dev/verify-lists.py` writes them at build time from the generated headers (`UCCVerifyRetail.h` in the build
  folder: size, every member's offset, every bitfield's word and bit, 3138 checks), every game package is loaded, the
  native classes without C++ are listed (by their `PrivateStaticClass` symbol), `DUMP=<file>` writes engine-uc2's
  layout dump for `tools/dev/layout-check.py` (DWARF). (Core's "Native class layout" warning in `UStruct::Link`
  never fires: a native class loaded from its package is destroyed and made again before it links, losing its
  C++ size.) `nativedump` natively names the function behind each number with `dladdr` and the demangler;
  `tools/re/natives.py` reads such dumps beside the Windows ones. XMP: the same tools; its exporter writes the lists.
- S4 check: SDL2Drv opens the window at the client's `WindowedOffsetX`/`WindowedOffsetY` (the retail UClient's
  settings, -1 by default: centred, as before). A run can then put the game's picture where the stock game's is in the
  reference runs: under wine without a window manager the stock window has wine's own frame, so its client area starts
  at (4,22) of the display; `-ini:System:[SDL2Drv.SDL2Client]:WindowedOffsetX=4 ...WindowedOffsetY=22` places the
  native one there. XMP: no (it never read these).
- S4 check, for Android (S7's request; not run there yet): the device replacement gives `GL4ESDrv.GL4ESRenderDevice`
  on `__ANDROID__`, for an ini naming D3DDrv or the desktop `OpenGLDrv`; ALAudio opens `libopenal.so` there (the APK's
  name; `libopenal.so.1` elsewhere). XMP: the same for its Android build.
- S4 check: `-LOGTICKRATE` (launcher, U2_RETAIL): the engine's ticks per second, once a second, in the log (to see
  whether a software-GL run stays above the 2.5 ticks a second under which the level's time falls behind the clock).
  XMP: no.
- Exit signals (`Source/Core/Src/UnUnix.cpp`, the native platform layer; Linux and Android): the game sometimes hung
  on its way out, after its log's last line, and ignored SIGTERM. The test tools that end a scenario on the
  "TestRun: tick N exit" line send SIGTERM the moment the shutdown starts, and the handler (engine-ut2004's
  `HandleSignal`) ran `printf` and `appRequestExit` (the log) inside the signal. Two core dumps showed the main thread
  in `UObject::StaticExit`'s purge, interrupted inside `free`/`malloc` with the heap's lock held; the handler's first
  `printf` allocated stdout's buffer and waited for that lock forever, SIGTERM blocked inside its own handler (a later
  SIGTERM, taken by the file streaming thread, waited on stdout's lock). Now SIGHUP, SIGQUIT, SIGTERM and SIGINT (in
  the main loop) go to `HandleExitSignal`, which only writes with `write` and sets flags: the first sets
  `GIsRequestingExit` (`appPlatformPreExit` logs "Signal: SIGTERM [terminate]: exit requested"), the next one takes
  the signal's default action. `HandleSignal` keeps the fault signals; CTRL-C outside the main loop still leaves at
  once (`_exit(42)`). The stock-ABI build does not compile this file. XMP: the same (the handler is the same code).
  Check, native64, native and native-sse, TutA: SIGTERM 0 to 80 ms after "SDL2 client shut down" hung 2 of 20 runs
  before (native64), none of 60 (native64) and 20 each (native, native-sse) after; every run of -TESTEXIT (10),
  the console's `exit` and `quit` (5 each), the menu's Quit (5), WM_DELETE_WINDOW (5), SIGTERM in play (5) and in
  the shutdown (10) and SIGINT in play (3) ended with 0, two SIGTERMs 50 ms apart with 143 or 0 (the second after the
  log had closed); TutA 300 ticks 15110 and m01a 1805 ticks 27828 on all three before and after. The five goals
  (`u2-goals.scn`) on all three: the game leaves on the scenario's SIGTERM with its log closed.
- Game pads (`Source/SDL2Drv/Src/SDL2Viewport.cpp`, `SDL2Client.cpp`; engine-ut2004's path, for the retail game's
  input): SDL's game controllers on every target (SDL_INIT_GAMECONTROLLER), one pad, hot-plug, the web's listing press
  as a tap. The retail game's DirectInput joystick (stock WinDrv `UpdateInput` 0x11104430: buttons `IK_Joy1..16`, axes
  through `UInput::DirectAxis`) was off in the retail inis and its `DefUser.ini` bindings commented out. The pad sends
  the retail `EInputKey`'s keys: `JoyX`/`JoyY` are 0xE0/0xE1 there (XMP's C++ enum has them at 0xF0), `JoyU`/`JoyV`
  0xE8/0xE9; the sticks as `IST_Axis` events of `stick * DeltaSeconds`, which the retail `Axis ... SpeedBase=` command
  (stock 0x10398eb0) adds times SpeedBase whatever the action, so `SpeedBase=300` makes full tilt a movement key's
  `Speed=300` and turns 253 degrees a second (aTurn x 20/dt x FOVScale x 0.24, 32 units a second each). The D-pad gives
  the digit keys: U2Dialog's player controller takes a conversation's choice from the UI console's key events
  (`ADialogControllerPlayer::ProcessKey`, digits only), so no pad key can reach it otherwise. The menus are the UI's,
  mouse-driven (no focus navigation): the stick moves the `UMouseCursor` (its axes times `MouseSpeed` while the mouse is
  captured, `WindowsMouseX/Y` while it is free) and A is the left button, while the console draws no world or the level
  is paused (`CodeMonkey.Pause` does both for the menus; the Android overlay's test, now shared). The switch is
  `UseGamepad`, not `UseJoystick`: the launcher copies the retail `[WinDrv.WindowsClient] UseJoystick=False` into the
  section. The launcher adds `DefUser.ini`'s `Joy` bindings a `User.ini` lacks. XMP: no.
- `ReplaceWindowsDevices` crashed in a fresh tree when adding `[SDL2Drv.SDL2Client]` to the ini moved the
  `[WinDrv.WindowsClient]` section its loop read (a TMap of sections grows in place or not, as the heap has it): the
  section copied into is made first. XMP: no.
- Check, native64, m01a test run with `VIRTUALPAD` at fixed ticks (`-TESTPROBE=PlayerController` for the place, the
  view and `bRun`): the opening cut-scene takes the pad as it takes the keys; then the left stick forward 2 s walks 521
  units along the view, a tilt of 0.27 walks 156 (bRun's 0x40 set), the right stick at full tilt turns 46050 units in
  30 ticks (253 degrees a second), at half tilt 106, up to the pitch limit; RT fires; Start opens the main menu, the
  stick moves the cursor onto LOAD GAME and A opens it, B goes back and B closes it; the left stick's X strafes right;
  D-pad up selects weapon 1.
- `ucc-bin`/`UCC.exe` (`UCC.cpp`): the commandlet object was not rooted, and the server commandlet collects garbage
  on its way out, so it freed itself and `main` then read its `ShowErrorCount` (AddressSanitizer, a dedicated server
  stopped by a signal). The commandlet is rooted while it runs and the flag read before it is let go. XMP: yes;
  retail: the same code.
- `ucc-bin`'s Windows client replacement (`UCCNative.h`, `UCCReplaceWindowsViewport`) copied `[WinDrv.WindowsClient]`'s
  settings into `[SDL2Drv.SDL2Client]` while it walked the first section, and the first copy added the second, which
  moves the ini's sections: the walk read freed memory, and the first commandlet on an ini that names the Windows
  client crashed (natively at 64 bits; seen when `mkrun-xmp.sh` stopped naming the SDL2 client for the launcher).
  It makes the section first, as the launcher's `ReplaceWindowsDevices` does. `mkrun-xmp.sh` gives every kind of
  XMP tree the packages' checksums (wine trees from a native build's `ucc-bin`). XMP: yes; retail: the same code.
- XMP's input is the retail game's SDL2 implementation (`SDL2Viewport.cpp`): XMP's separate event loop (no game pad,
  no touch overlay, no remapping) is gone, and `UpdateInput`, `TypeKey`, `SetMouseCapture`, the remapping and the pad
  serve both games, with XMP's differences under `#else` from CE's WinDrv.dll (window procedure 0x111082d0,
  `ResizeViewport` 0x11106df0, `SetMouseCapture` 0x11105830, `RemappedMouseEvent` 0x11105b30): `UEngine::Key`
  takes the character; the Windows mouse is available while windowed (Android: always) and the menu cursor follows
  the pointer captured or not; fullscreen captures the mouse; a focus loss lets it go and keeps it to be captured
  again when the focus returns or a key is pressed; no click capture; remapped buttons are `IK_UnknownB0..B8`; X1 and
  X2 are `IK_Mouse4/5`; the pad's sticks go through `UInput::DirectAxis` (XMP's joystick model) on `IK_JoyX/IK_JoyY`
  (0xF0/0xF1). Shared where CE does the same: Shift and Ctrl of either side are `IK_Shift`/`IK_Ctrl` (XMP's Sprint and
  Duck: the old loop's `IK_LShift`..`IK_RControl` were unbound), the F-key remapping, `IK_MouseW`, the control
  characters, Latin-1 text. `xmp/DefUser.ini` binds the pad (Use, Reload, the scores, Sprint, the view, the weapons;
  `SpeedBase=24000` on JoyX/JoyY, the movement keys' own axis value, and 1500 on JoyU/JoyV, about 250 degrees a
  second). A `User.ini` of the Community Edition keeps its DirectInput joystick lines, which the launcher does not
  replace. Check, native64 XMP-Garden with `VIRTUALPAD`: the stick forward gives the W key's pawn lines tick for tick,
  half tilt walks, the right stick turns 45420 units in 30 ticks, A jumps; in the main menu Start, the cursor, A and B;
  under Xvfb with xdotool: menu hover, click and text editing, Ctrl crouches, the console runs a typed command, the
  remapped F-keys and buttons reach their bindings; the web page opens the main menu with Escape. XMP: yes; retail:
  its view of the files is the same.
- Speed by tilt (`[SDL2Drv.SDL2Client] PadTiltSpeed`, True), engine-ut2004's: the move stick still gives its
  direction at full length, so the player sets off at once, and the tilt past the dead zone is that share of the
  pawn's full speed: the stick sets `GMoveStickPawn` and `GMoveStickSpeed` (Engine) each tick, and
  `APawn::calcVelocity` limits that pawn's speed to the share (both games' branches; not in the stock-ABI build).
  Without it a tilt under `PadWalkTilt` walks, as before. Check, native64 XMP-Garden, `VIRTUALPAD` pushes of 0.6 s
  forward: 272 units at full tilt, 141 at 0.56, 29 at 0.28; the retail game builds natively. XMP: yes; retail: the
  same code.

## Rendering (OpenGLDrv, GL4ES): the retail render interface and Golem drawing

Reference throughout: the stock retail `D3DDrv.dll`, decompiled whole into `analysis/ghidra/D3DDrv.dll.c`, its account
`analysis/native-work/D3DDRV-GOLEM.md` (DG below); addresses are that DLL's. Every change is under `#if U2_RETAIL` with
XMP's code kept in the `#else`, unless it says otherwise. All in `Source/OpenGLDrv` unless named.

- S4c: the 34-slot retail `FRenderInterface` (`Engine/Inc/UnRenDev.h`). `SetMaterial` without `INT* NumPasses` (slot 14);
  no `SetNPatchTesselation` slot; slots 28-31 `LockDynamicStreamEx`, `UnlockDynamicStreamEx`, `SetVertexShaderEx`,
  `DrawGolemMesh` declared in `Inc/OpenGLRenderInterface.h`, written in the new `Src/OpenGLGolem.cpp` (below).
  XMP: its own interface (NumPasses, SetNPatchTesselation, Legend's single-stream lock slots only); keep the `#else`.
- S4c: the retail engine's classes. No `UVertexColor`, no `UOpacityModifier` (material code, `CheckMaterial`'s modifier
  chain, `HandleVertexOpacity`); `UConstantMaterial::GetColor()` and `UTexModifier::GetMatrix()` without the time
  argument (`CONSTANT_COLOR_TIME`, `OpenGLRenderInterface.h`); `EOutputBlending` without `OB_Brighten`/`OB_Darken`
  (stock SetShaderMaterial 0x10005570); no `UTexture::bTwoSided`: an unmodified texture's pass is one-sided
  (`TEXTURE_TWOSIDED`, stock SetSimpleMaterial 0x10007220); no `UViewport::PendingFrame`; `URenderDevice::SetRes` with
  five arguments, `GetStats(INT,FLOAT)` (slot 40: a resource count; the stock's Direct3D counters, 0x1000b460, have no
  OpenGL meaning), no `GetRenderCaps`/`SetEmulationMode`; `FTexture` without `GetUTexture` (the UTexture is found from a
  static texture's cache id, `CID_RenderTexture` + object index, checked by its render interface; used only to
  decompress DXT for a device without S3TC) and without `UnloadRawTextureData` (calling it would throw: it is
  `XMP_PURE`); `INDEXDATA` is `_WORD`, so `GetContents` takes typed pointers. XMP: the `#else` branches.
- S4c: the retail terrain material is one layer (`FirstLayer`, `Texture`, `AlphaMap`, `TextureMatrix`): one pass, two
  stages (stock 0x10003ad0): first layer ONE/ZERO, others SRCALPHA/INVSRCALPHA alpha-tested; stage 0 the layer texture
  by world coordinates through the matrix, `TEXTURE x DIFFUSE` doubled always; stage 1 the alpha map from texture
  coordinate set 1, its colour modulating (doubled) and its alpha the layer's (times the texture's for an
  `bAlphaTexture`). `Src/OpenGLMaterialState.cpp` `SetTerrainMaterial`. XMP: its layered/pixel-shader terrain (`#else`).
- S4c: `SetParticleMaterial` for the retail game's `UParticleMaterial` (Epic's emitters: `UnEmitterSprite.cpp` etc.),
  which this driver (from UT2004 via XMP) had dropped: Epic's UT2003 OpenGL code with the stock's differences
  (0x100030b0: no depth write, depth test, two-sidedness/alpha test/reference from the material, the subdivision blend
  turned off on two units only when projectors are wanted, stage 1's address modes). Dispatched between terrain and
  projector as the stock SetMaterial 0x10014ed0. XMP: none (no UParticleMaterial).
- S4c (both builds): `ApplyFinalBlend` Translucent ONE/ONE, Brighten ONE/INVSRCCOLOR, and ShadowBlend (8) SRCALPHA/ONE
  with black fog, as the stock retail driver (0x10007a00) and XMP's D3DDrv; the driver had UT2004's values
  (ONE/INVSRCCOLOR, SRCALPHA/ONE, no ShadowBlend). XMP: the same fix.
- S4c (both builds): `SetMaterialBlending` no longer calls `SetCullMode`: a two-sided pass left `CM_None` in
  `CurrentState->CullMode` for every later draw (Epic's OpenGL driver did the same; D3DDrv sets the render state only).
  New `ApplyCullMode` (GL only) and `SetMaterialBlending(State, PassCullMode)` (the stock retail 0x10010010 takes the
  cull mode as an argument; DrawGolemMesh passes the opposite one). XMP: the same fix.
- S4c: retail lighting (DG section 7). The device material's diffuse is 0.5 (`OpenGLRenderDevice.cpp` SetRes, as the
  stock SetRes 0x1000e890), and `SetLight` no longer halves the light under 2x lighting (XMP's D3DDrv does): every
  dynamic light is at half, doubled back by the MODULATE2X stages. Sunlight is `Color x Alpha x Scale x 3.5` with diffuse
  alpha 0 (XMP 1.75; stock 0x100127c0). `EnableLighting`: `LightingModulate2X = Modulate2X && !LightingOnly`
  (0x100126a0). Light maps (`HandleLightmap_SP`): doubled under 2x lighting whether or not static lighting is on
  (0x10007790, as UT2003; XMP: `&& !UseStaticLighting`). `HandleDiffuse_Patch` doubles colour and alpha for the caller's
  Modulate2X or 2x lighting (0x100077f0), `HandleDiffuse_Stage` the colour (0x10007860); the shader path passes the
  shader's `ModulateStaticLighting2X` (as 0x10005570). XMP: its own rules (`#else`).
- S4c: point sprites. Retail commits `D3DRS_POINTSPRITEENABLE` (0x10010540 + commit 0x10018410), so `SetPointSprite`
  enables `GL_ARB_point_sprite` with coordinate replacement on every unit (new `GL_EXT(_GL_ARB_point_sprite)` in
  `Inc/OpenGLFuncs.h`; enum values in `OpenGLDrv.h` if the headers lack them). SetPointScale unchanged (point size =
  viewport height, `GL_POINT_DISTANCE_ATTENUATION`). XMP: sprites stay off (its D3DDrv never commits the state).
- S4c: slots 28-30 (`Src/OpenGLGolem.cpp`, new `FOpenGLVertexStreamEx` in `Inc/OpenGLResource.h`). Each stream of
  `LockDynamicStreamEx` keeps a persistent system-memory copy of the whole stream (the engine's Golem vertex cache is a
  ring kept over frames and re-evaluates only some kinds of data, so a lock must give the old vertices back, as the
  stock's non-DISCARD lock does) plus, with `ARB_vertex_buffer_object`, a buffer object of the same size that gets the
  locked range at the unlock (`glBufferSubData`, never orphaned); without VBOs the copy is the client array. A copy made
  or resized sets `*OutDiscarded` and the lock starts at vertex 0 (decided for all streams first; the stock decides per
  stream, which differs only if streams were made at different times). `UnlockDynamicStreamEx` makes the copies the
  vertex streams; `SetVertexShaderEx` declares stream i = Streams(i). XMP: not needed (no multi-stream locks).
- S4c: slot 31 `DrawGolemMesh` (stock 0x100141a0, DG section 3), fixed function as the rest of the driver:
  level of detail as the stock (last level with >= Detail x model vertices; `_ftol` truncation); pass loop 0..highest
  batch material index (the stock's quirk, kept); per batch the Golem material (or the library's default material's
  values when the entity has none: flags 0, ONE/ZERO, colours 0xffffffff/0xff000000 x4, stage 0 operations 0, from
  `RGemMaterialsMat::SRecord::SRecord`), skipped unless its priority is the pass; the Unreal material from
  `ULegendMeshInstance::GetTexture(Index, GetActor())`: not a plain bitmap → `SetMaterial` and all its passes with the
  swapped cull mode; else a static `UFinalBlend` (Overwrite, depth on) over the bitmap, and one pass built as an
  `FOpenGLMaterialState` from that pass's unit 0 with the Golem states: blending only with FlagAlphaBlend (bit 2;
  `EEntMaterialBlend` → D3DBLEND 0x10011870 → GL), no depth write with bit 16, two-sided with bit 0 else `CM_CCW`
  absolutely, no alpha test, TFACTOR = colour 4, unit 0's combiner from the stage words (operation 0x10011910 with
  colour MODULATE promoted to MODULATE2X, arguments 0x10011950, coordinates 0x100119c0 → texgen) mapped D3DTEXTUREOP →
  GL_COMBINE (DG section 4; ADDSMOOTH and the *_ADD operations through `ATI_texture_env_combine3` when present, else
  approximated and logged; PREMODULATE/BUMPENV as SELECTARG1), units 1-7 off; lighting colours as the stock's D3D
  material: diffuse 0.5 x colour 0 (alpha whole), specular colour 1, ambient 1, emissive colour 3, and global ambient =
  colour 2 + the scene's, byte-saturated; vertex colours off for the whole draw. Wireframe (0x200000) → `GL_LINE`;
  wireframe or thrash (0x20) → one pass, lit colour only. Index lists, strips, fans → `glDrawRangeElements` from the
  bound level's indices, relative to the base vertex. Restore: SetRes's material colours, colour material on, fill, the
  cull mode, depth/alpha-test fields and GL state, the fog colour, lights and arrays re-dirtied, current material state
  cleared. An untextured Golem stage reads a white 1x1 texture (`WhiteTextureID`; DG section 9 leaves D3D8's value open).
  XMP: no Golem meshes; nothing.
- S4c: shared header `Engine/Inc/Retail/GlmLib.h`: `IEntMaterialStage` +0x14 `StageGetColorOp`, +0x1c `StageGetAlphaOp`,
  +0x24 `StageGetTexCoordSrc(BYTE*,BYTE*)`; `REntMaterial` +0x34 `MaterialGetPriority`, +0x3c/+0x40
  `MaterialGetSrcBlend`/`DstBlend`, +0x48 `MaterialGetColor(EEntMaterialColor)` (were `RetailSlotNN` placeholders; names
  as `Source/GlmLib/Inc/GlmGemNode.h`), and opaque `enum EEntMaterialBlend : int; enum EEntMaterialColor : int;`.
  Layout and slot order unchanged. When Engine switches to Golem's own headers (S1/S2), OpenGLGolem.cpp needs one
  change: `GOLEM_MATERIAL_FLAGS` → `MaterialGetFlags()` (Engine's header calls slot +0x2c `MaterialGetBlendMode`).
  The prims structs are OpenGLGolem.cpp's own (`FGolemPrimsBatch`, `FGolemPrimsCommand`) so either header works.
- S4c: debug switch: `-GLGOLEMDEBUG=<n>` on the command line or the console command `GLGOLEMDEBUG [n]` (default 32)
  logs the next n `DrawGolemMesh` calls: instance, actor, level chosen, cull mode, base vertex, lighting, then per
  drawn batch the path, the Golem values in the stock driver's Direct3D codes (D3DBLEND, D3DTOP, D3DTA, TEXCOORDINDEX)
  next to the GL combiner it became, colours, command count; and the triangle total.
- S4c, GL4ES: everything above is OpenGL 1.3 fixed function plus extensions OpenGLDrv already uses
  (texture_env_combine incl. SUBTRACT/DOT3, ARB_vertex_buffer_object, glDrawRangeElements, glTexGen
  NORMAL_MAP/REFLECTION_MAP). New: `ARB_point_sprite` (gl4es maps it to GLES point sprites), `glPolygonMode(GL_LINE)`
  for wireframe Golem meshes (gl4es emulates it; editor/wireframe view only), `ATI_texture_env_combine3`'s
  MODULATE_ADD (only if a Golem stage uses ADDSMOOTH-like operations; gl4es's fixed-function shaders know it, otherwise
  the ADD approximation). Nothing desktop-only beyond what the driver already needed.
- S4 check (both builds): `SetViewport` turns the engine's top-left rectangle into GL's bottom-left one with the height
  of the surface drawn to: a render target's (`FOpenGLSavedState::RenderTargetHeight`, set by `SetRenderTarget`), else
  the frame's at `Lock` (`UOpenGLRenderDevice::LockedHeight`). It used the locked viewport's `SizeY`, which
  `UShadowBitmapMaterial`'s shadow render (`UnShadowProjector.cpp`) sets to the shadow texture's size until after
  its `PopState`: the viewport restored there was flipped by 256 instead of 768, so in a cutscene's letterbox every
  actor drawn after a character's shadow (the characters themselves) landed in the lower band, and the next frame's
  clear left that band uncleared. XMP: the same fix (its shadows do the same).
- S4 check: `DrawGolemMesh` starts from the device's default lighting material (diffuse 0.5, ambient 1, no specular,
  no emission), as the stock driver has it before every Golem draw (SetRes's, put back after each Golem draw). With
  `GL_COLOR_MATERIAL` turned off, GL's emission kept the last vertex colour the colour material tracked for the draw
  before (the static lighting of a mesh), so a batch of the Unreal-material path was lit by it. XMP: no.
- S4 check: vertex colours. The retail engine writes `FColor` as Direct3D reads it (B, G, R, A): its
  `FColor::RenderColor` swaps nothing (the retail Core has no `GIsOpenGL`), so the driver's conversion of static
  streams and the engine's own for dynamic ones do nothing, and `glColorPointer( 4, GL_UNSIGNED_BYTE, ... )` read red
  and blue exchanged (the static meshes' vertex lighting came out bluer: the consoles of TutA had red 0.83, blue 1.23
  of the stock's). Natively the colour array is `glColorPointer( GL_BGRA, ... )` where `ARB_vertex_array_bgra` or
  `EXT_vertex_array_bgra` is there (new `GL_EXT` entries in `Inc/OpenGLFuncs.h`; llvmpipe and desktop drivers have
  it); without it a warning says the colours are exchanged (gl4es: to check on Android). XMP: no (its engine swaps).
- S4 check: `GL_NORMALIZE` is off (retail; XMP's driver turns it on): Direct3D lights the normals as the transform
  leaves them (the stock D3DDrv never sets `D3DRS_NORMALIZENORMALS`), so a mesh drawn with a scale is lit as in the
  stock game. (No measurable change in TutA's pictures; the Golem characters' 0.7 is not this.) XMP: no.
- Golem brightness (the characters at about 0.7 of the stock's): the dynamic lights were half as strong as the stock
  driver's. The stock retail D3DDrv's `UnrealAttenuation` (0x10010800, called by SetLight 0x100127c0 for the
  near and far distance of the lit sphere) multiplies by 4 (`fmuls` of the float 4.0 at 0x1001f494), UT2003's and
  XMP's (and this driver's) by 2; the constant and linear attenuation fitted from it are therefore half, and every
  point and spot light is twice as bright at the vertex. Under the device material's diffuse 0.5 (stock SetRes) this
  makes a dynamically lit character as bright as the light, not half of it; the ambient and the sunlight (directional,
  unattenuated) are not affected, which is why the shadowed side of a face matched and the lit side did not.
  `UnrealAttenuation` multiplies by 4 in the retail build. XMP: 2, as its D3DDrv.
- Spot lights as the stock driver makes them (SetLight 0x100127c0): Direct3D gets the light's `Direction` as it is
  (the way the light shines; the engine's own spot sampling, `FDynamicLight::SampleIntensity`, uses it so), an outer
  cone `Phi = 1.15 acos((1 - LightCone/256)^2)` (full angle), an inner cone of 0.05 Phi and falloff 1. OpenGLDrv
  (UT2004's code) pointed GL's spot the other way (`-Direction`) with a cutoff of `LightCone/256 * 90` degrees and
  exponent 2. Now `GL_SPOT_DIRECTION` is `Direction`, `GL_SPOT_CUTOFF` the outer half-angle and `GL_SPOT_EXPONENT`
  the power that gives the cone as much light as Direct3D's linear falloff (`D3DSpotExponent`: both integrated over
  the cone's solid angle). Fixed function cannot copy two things: Direct3D's factor falls to 0 at the outer edge (the
  power leaves about 0.2 there), and Direct3D drops a light beyond its Range. XMP: its own (`#else`).
- `GL_NORMALIZE` is on in the retail build again: the stock SetRes sets `D3DRS_NORMALIZENORMALS` right after
  CreateDevice (`SetRenderState(143, TRUE)`, D3DDrv.dll.c near SetRes's "Creating device"); the S4 entry above read it
  wrong. XMP: on, as before.
- `-GLGOLEMDEBUG` also logs the lit sphere and each enabled light (position, direction, spot cutoff and exponent,
  attenuation, colour), and for the Unreal-material path every pass's stages (texture, coordinates, GL combiner,
  scale).
- S9: vertex colours on a context without BGRA vertex arrays (gl4es on OpenGL ES; WebGL), and the colours of Legend's
  UI and particles on desktop. The retail engine writes every vertex colour as `FColor` in memory (B, G, R, A, as
  Direct3D reads a `D3DCOLOR`), which the S4 entry above reads as `GL_BGRA` arrays where the context has them. Two
  faults were left: without BGRA arrays (gl4es exports `GL_ARB_vertex_array_bgra` only with `LIBGL_VABGRA`) the
  static and dynamic streams drew with red and blue exchanged (TutA's sunset-lit rock blue on the emulator, S8); and
  `UnlockDynamicStream` (the 2226 interface's caller-filled buffers: Legend's UI, `UI/Inc/UnUIRenderTypes.h`, and the
  sprites, beams and lines of `ParticleSystems`) still exchanged red and blue itself, as XMP's engine needs, so since
  the S4 change those colours were exchanged on desktop: the main menu's gold "BACK" (the stock game's (217, 196, 134))
  was light blue natively ((91, 161, 198)) and right on the emulator ((212, 193, 134)). Now (all `#if U2_RETAIL`,
  `Source/OpenGLDrv`): every colour array keeps Direct3D's order up to the upload, and `SetRes` decides once
  (`UOpenGLRenderDevice::SwapVertexColors`) whether GL reads it as `GL_BGRA` (`ARB_vertex_array_bgra`,
  `EXT_vertex_array_bgra` or OpenGL 3.2, which made it core; and the new config option `UseBGRAVertexArrays`, True;
  `glArrayObjectATI` reads RGBA only) or every upload exchanges red and blue and `CommitStreams` reads RGBA; the log
  says which ("OpenGL: Vertex colours: ..."). The exchange is one function (`SwapVertexColorsRB`, `OpenGLResource.cpp`:
  every `CT_Color` component of a stream's layout) and one stream wrapper (`FOpenGLSwappedColorStream`,
  `OpenGLResource.h`: the source's vertices copied, exchanged, then written where the driver asks, so a write-only
  mapped buffer is never read), used at the three places a stream reaches a GL buffer: `SetVertexStreams` (the cached
  streams: static meshes, BSP, terrain), `SetDynamicStream` (the engine's dynamic streams: canvas tiles and text,
  Epic's emitters, projectors, lines, fluid surfaces, the 2226 `LockDynBuffer`) and `UnlockDynamicStream` (whose own
  exchange is XMP's only now). A Golem mesh's stream (`LockDynamicStreamEx`, `OpenGLGolem.cpp`) keeps the engine's
  vertices in its copy, which a later lock hands back, so `FOpenGLVertexStreamEx::Unlock( Layout )` exchanges into a
  second copy (`Swapped`) that the buffer object gets (or the client arrays read). GL4ESDrv's compiled default is
  `UseBGRAVertexArrays=False` (`GL4ESDrv.cpp` `StaticConstructor`): gl4es's own conversion (`LIBGL_VABGRA=1`, tried by
  S8) fixed the terrain but lost TutA's control-room glass. Checks under "Validation". XMP: no (its engine hands OpenGL
  RGBA colours through `GIsOpenGL`, and its unlock exchange stays). The web build takes the same path: WebGL has no
  BGRA vertex arrays and gl4es on it exports none, so OpenGLDrv finds none and GL4ESDrv does not ask.

- Characters' shadows broke up, went transparent and flickered as the characters moved (TutA's marines on the control
  tower's deck, and every shadow once a level had several), and most shadows had a thin dark line beside them. Two
  OpenGL differences from Direct3D, both on every target. First, `UShadowBitmapMaterial::Get` draws the character into
  a temporary target shared by the shadows of its size and clears its colour and depth first, but `glClear` leaves the
  depth buffer alone while depth writes are off, and they are off after the last shadow's blur (`ZWrite` 0), where
  Direct3D's `Clear` takes no notice of the state: each shadow was depth-tested against the last one's depth, and lost
  the parts behind it. `FOpenGLRenderInterface::Clear` turns depth writes on for a depth clear when the state has them
  off (`OpenGLRenderInterface.cpp`). Second, the retail `FCanvasUtil` (stock 0x1040e290) maps the canvas with
  Direct3D's half-pixel shift, which on OpenGL moves every tile half a pixel, so the blur's tiles, as large as the
  shadow texture, left its last column and row at the clear's black, and the projector drew that edge as a line. On
  OpenGL (`GIsOpenGL`) the native builds map the canvas without the shift, as XMP's code did; the stock-ABI build
  keeps the stock's mapping (the retail Core has no `GIsOpenGL`) (`Engine/Src/UnRenderUtil.cpp`). XMP: the canvas, as
  it was; the clear, the same.
- XMP's vehicles looked much darker natively than in the Community Edition (the Raptor's body dim, its red springs
  nearly gone). Not the renderer: OpenGLDrv's passes, texture stages and lighting for the Raptor's shader are
  D3DDrv's. The native run trees ran at `TextureDetail*=Normal` (an LOD bias of 4): the Raptor's 1024x1024 skin and
  its self-illumination mask loaded at 64x64, so the tan panels averaged into the dark ones and the springs' thin
  stripes faded out (the level's floor too). `USDL2Client`'s XMP defaults came from the 3239 drop's ini, and
  `mkrun-xmp.sh` named the SDL2 client in the tree's ini, so the launcher never copied the game's
  `[WinDrv.WindowsClient]` settings (the Community Edition ships UltraHigh) over. The defaults are now the Community
  Edition's shipped values (UltraHigh for every texture detail, 1280x720, full screen), and `mkrun-xmp.sh` leaves the
  Windows client in the ini for the programs to replace with its settings. Free-running test runs also fade a
  newly reaching light in over 0.35 s of wall time, as the Community Edition does: about 100 ticks natively and 18
  under wine, so picture comparisons with the wine game run with `-TESTREALTIME`. XMP: yes; retail: no change.
- `UseVSync` (the video options' VSync box) set the swap interval only through `wglSwapIntervalEXT`, when the GL
  extension string named `WGL_EXT_swap_control`, which no context on Linux (GLX, EGL) or through gl4es names: there the
  driver's default decided (NVIDIA's and Mesa's wait for the vertical blank) and the box did nothing; on Windows it
  worked where the driver names the WGL extension in that string, as wine does. The SDL builds now set the interval
  through `SDL_GL_SetSwapInterval` at every mode set and log it with the device's information (`OpenGL: VSync on,
  swap interval 1`), the WGL build as before, the web not at all (the page paces its frames)
  (`OpenGLDrv/Src/OpenGLRenderDevice.cpp`); GL4ESDrv's compiled default is `UseVSync` True, so Android keeps frames on
  the display's refresh. Checked natively in XMP-Alcazar at 1280x720, outside a test run (a test run starts the
  engine as benchmarking, which sets the interval 0): with the driver's own wait off and `UseVSync=True` 73 to 77
  frames a second before; now swap interval 1, 20 to 44 frames a second (every frame on a refresh of the 60 Hz
  screen); with the driver's wait on and `UseVSync=False`, swap interval 0, 52 to 81. Both games: the same code.

## Audio (OpenAL) and music (the DirectMusic replacement)

Reference: the stock retail `ALAudio.dll`, decompiled whole into `analysis/ghidra/ALAudio.dll.c` (its own Ghidra
project `analysis/ghidra/ALAudio.dll.{gpr,rep}`). It is Epic's ALAudio of build 829 with Legend's changes; XMP's
ALAudio (our `ALAudioSubsystem.cpp`) is a later Epic version of the same code.

- S4b: the retail subsystem is a file of its own, `ALAudio/Src/ALAudioRetail.cpp` (every function with its stock
  address), its class declared beside XMP's in `ALAudio/Inc/ALAudioSubsystem.h` (#if U2_RETAIL);
  `ALAudioSubsystem.cpp` is XMP's and compiles to nothing under U2_RETAIL. XMP: keeps its files.
- S4b: the retail interface (`Engine/Inc/UnAudio.h`): `PauseAudio(bPauseMusic)`/`UnPauseAudio` (pause every voice, music
  only when asked), `StopSound(Actor,Sound,FadeOutTime)` (stops music too when both are NULL), `StopSoundSlot` (a slot's
  voices, the not-interruptable ones only with bStopNoOverrideSounds), `GetOggDuration` (ov_time_total of
  `..\Voice\<file>`), `PlayVoice`/`StopVoice`/`StopVoiceFile` (speech streamed from `..\Voice\`, one voice per actor),
  `PrintStats` (two lines per voice through the UI's `FDefaultUIRenderer`, as the engine's statistics; header only, so
  ALAudio includes `UI/Inc/UnUIRender.h` as Engine's UnStats.cpp does); no voice chat, no `LowQualitySound`. XMP: its own
  interface (voice chat, LowQualitySound, `StopSound(Actor,Sound)`).
- S4b: no `GStats` (retail has `UEngine::Stats`): the stock audio statistics' Init is empty and its ten indices are never
  read; the counters are gone. XMP: registers them with GStats.
- S4b: music, retail: `PlayMusic(Song)` streams `..\Music\<Song>` (LevelInfo.Song names the file with its .ogg) as a
  looping Ogg at volume 1, flags Streaming|Music|No3D|NoUpdates, priority 100, regardless of the music volume (no
  PendingSong, no MusicVolumeOverride: the retail `ALevelInfo` has Song, DMSong and DMScript only); a new viewport
  plays its PlayerController's Song; music keeps playing across `SetViewport`. XMP: appends ".ogg", defers a song while
  the volume is 0, reads `LevelInfo.MusicVolumeOverride`, LOCKMUSIC.
- S4b: gains are the stock's: a voice's volume times the square of SoundVolume or MusicVolume (XMP: linear, with the
  Linux-only fourth power for music); `SoundPriority` uses the squared distance and adds 3 for music, 2 streamed, 1 for
  No3D and 1 for flag 0x80 ("HiPri" in PrintStats); a streamed sound never takes the first voice; pitch 0.1..2.0.
  Ambient sounds: every actor of the level (no static-actor cache), the view target's own weapon without 3D, volume
  SoundVolume/255 (no AmbientVolume setting); every actor sound's pitch follows SoundPitch when it is not 64; under
  water (the sound's PhysicsVolume or the listener pawn's HeadVolume) volume x0.9 and pitch x0.77 (Legend's); the
  listener's velocity is set when under 50 m/s; "up" is never flipped. Two stock oddities are kept and marked: leaving
  real time (and the ROLLOFF command) stops only the first voice (XMP's `StopSound(NULL,NULL)` meets the retail
  overloads as `StopSound(INT,FLOAT)`), and the listener's orientation is at=camera up, up=front (stereo panning is
  the same as XMP's at=front). XMP: its own.
- S4b: streaming: two buffers of 64 KB per stream (XMP four), `ALStream` without Looped; a finished streamed sound is
  unregistered; an underrun logs "WARNING: audio buffer underrun" and restarts. Config of `[ALAudio.ALAudioSubsystem]`
  (stock StaticConstructor 0x10001c80): Use3DSound, UseEAX, CompatibilityMode, UsePrecache, ReverseStereo,
  UseDefaultDriver, Channels, MusicVolume, SoundVolume, DopplerFactor, RollOff, TimeBetweenHWUpdates. `ShutdownAfterError`
  calls the Engine's `DMShutdown()` first, as the stock code does.
- S4b: natively only: OpenAL by soname (`libopenal.so.1`, dlopen'd, never linked) on the default device (the stock asked
  OpenAL32.dll for DirectSound3D/DirectSound/MMSYSTEM); EAX only where `__EAX__` (Windows) is defined; `.ogg` paths
  through `appUnixPath` (backslashes, case). XMP: the same (its Linux port).
- S4b: `Core/Src/UnUnix.cpp` (shared, #if U2_RETAIL): the Linux FFileStream had no Ogg cases (taken from engine-uc2, whose
  Core never streams Ogg), so music and speech could not stream natively; ST_Ogg/ST_OggLooping in Read/Create/Destroy as
  `UnVcWin32.cpp` has them (ov_read 16-bit little-endian, rewind of a looping stream, silence at the end), with the file
  closed when ov_open fails. Core links vorbisfile natively, as the stock Core.dll imports it. XMP: needs it too (its
  Linux build never streamed music).
- S4b: the hook for the portable DirectMusic replacement (`Engine/Inc/UnAudio.h`, shared, `#if U2_RETAIL &&
  !U2_STOCK_ABI`, so the wine build and the stock layout are untouched): `class FAudioStreamSource` (`StreamRate`,
  `StreamRender(SWORD*,Frames)` interleaved stereo 16-bit pulled in order, `StreamHeard(Frames)` the frames played out,
  for timing events) and `UAudioSubsystem::SetMusicStream(FAudioStreamSource*)` (empty default). ALAudio plays it on an AL
  source of its own (4 buffers of 4096 frames, unity gain, relative, untouched by PauseAudio/StopSound: the music volume is
  the source's, as DirectMusic's was), refilled in `Update` on the game thread; while Update does not run (a level
  loads) it runs dry and restarts. Coordinated in `analysis/native-work/music/STATE.md`. XMP: no (XMP's music is .ogg).
- Music: what DirectMusic played. Besides `.ogg` (ALAudio above) the retail game plays 8 DirectMusic containers,
  `Music/*.con` (Intro, M01, M08, AcheronE3, Angels, Body, DrakkBoss, Sulferon), through `Retail/UnMusicScript.cpp`
  (stock `DMCallRoutine`/`DMSendEvents`/`DMShutdown`, MusicScriptEvent's natives). Each holds one script (DMSC; 5 say
  AudioVBScript, Angels/Body/Sulferon say VBScript but use the same subset), 6 to 27 segments (DMSG, 101 in all) and 97
  waves (95 MS ADPCM 44.1 kHz stereo with 2036 frames a block, 2 PCM). The segments' tracks are only wave (one wave at
  0, music or clock time), tempo and time signature (one each, at 0), play markers, lyrics (Intro: 1,186) and script
  tracks (65 routine calls, all "queue" timed): no DLS, styles, bands, sequences, no MIDI. The scripts use: `Dim`, `Sub`,
  routine calls, assignments (also to undeclared variables), `If/Then/End If`, `Not`, `Select Case`, `Rand(n)`,
  `SetMasterVolume v[, ms]`, `Segment.Play [flags]`, `Segment.Stop`, the flags `PlayIntro`, `AtMarker`, `AtMeasure`,
  `AtBeat`, `NoCutOff`. The game reads only lyric and script-lyric messages (a tool in the performance graph), and
  only from a script whose name has "Intro": they become `GameInfo.DispatchMusicEvent` (the attract mode's UI events);
  segment notifications are not read. Dumps: `analysis/native-work/music/dump/` (`dmdump.py`). XMP: no DirectMusic.
- Music: existing libraries checked first (owner's instruction; `analysis/native-work/music/STATE.md`): GothicKit
  `dmusic` (MIT, C11, active; OpenGothic uses it) plays styles, bands and DLS through a synthesizer but has no
  containers, scripts, wave tracks, lyrics or markers; frabert's `libdmusic` (MIT, archived 2024) parses the track
  forms only; wine's dmime/dmscript are LGPL and COM, and wine 10's script `CallRoutine` is a stub (its loader does not
  even give these containers' scripts). None plays script-driven wave music, so U2Music was written.
- Music: **U2Music** (`Thirdparty/U2Music`, MIT, its own CMakeLists, no dependency on the engine): the container,
  segment, script and wave parser (`src/Container.cpp`; anything it cannot play fails the load with its name), the MS
  ADPCM decoder (`src/Adpcm.cpp`), an interpreter of that script subset (`src/Script.cpp`; anything else is an error
  with its line), the segment scheduler and the mixer (`src/Player.cpp`), API `include/u2music/u2music.h`
  (`FPlayer::Load/CallRoutine/Render/Render16/Advance/PopEvent/SetMasterVolume`): 44.1 kHz stereo pulled in blocks,
  events stamped with their output frame. Plain C++: no standard library (the stock-ABI build has none), no
  exceptions, no threads, no virtual tables; one thread at a time. Tools: `tools/u2music-render` (routine calls at
  times → WAV and event timeline), `tests/u2music-tests` (every routine of every script runs without a script error;
  the boundaries against DirectMusic's), `tests/adpcm-check.sh` (every wave against ffmpeg's decoder: 97 of 97 equal
  byte for byte), `tools/dmref` (the DirectMusic reference, below). XMP: no.
- Music: DirectMusic's behaviour, measured with Microsoft's own DLLs (the game's `directx9c/dxnt.cab`: dmscript,
  dmime, dmloader, dswave, dmusic, dmsynth... and dsound, since native dmime asks dsound for IDirectSoundPrivate, which
  wine's lacks) in a private wine prefix (`.cache/wine-music`), driven by `tools/dmref` (clang as Visual C++ against
  wine's headers, as build.py): it calls the routines through IDirectMusicScript::CallRoutine on a performance made as
  the stock engine makes it, logs notifications, lyrics (taken when due, as the engine's tool) and wave messages, and
  records what dsound sends to the device (dsound.dll's `waveOutWrite` import redirected, the blocks then silenced).
  What U2Music therefore does: a play or stop without a timing flag uses the segment's own default resolution
  (DMUS_SEGF_DEFAULT); AtMarker is the next play marker of the primary segment searched through its loop
  repetitions (Intro01 hands over at its loop end, the marker at 0 of the next repetition), and with no marker left the
  next measure (Angels has no markers at all); AtMeasure/AtBeat count from the time signature in the segment; a
  segment plays to its loop end, repeats (header count or for ever), then on to its length (in reference time when
  its header says so); "queue" script events fire the queue latency before their time, so that what they play
  "at once" starts at the event's time (Intro23_end's dmAllStop stops it exactly at 6144); a new primary segment ends
  the old one at its start and **its waves stop there even with NoCutOff** (in DirectMusic the flag keeps queued
  messages only; the capture shows Intro01's wave cut when IntroFadeout starts); a replaced pending segment gets an
  abort; music start/stop notifications as DirectMusic gives them; the level is DirectMusic's default for a wave, the
  pchannel's MIDI volume 100/127 through the DLS curve (-4.15 dB; measured -4.10). The script's `SetMasterVolume`
  changes neither the performance's master volume nor the buffer's (both logged): it is the audio path's volume, at
  most 0 dB (Body's `SetMasterVolume 100` changes nothing), faded like a MIDI volume curve: a level ramps linearly
  and the gain is its square (Body's `SetMasterVolume -10000, 3000` follows (1-t/3 s)^2 in the capture: -7 dB after a
  second, -19 after two); U2Music applies it so, as a gain of its own beside the master volume. Differences kept on
  purpose: U2Music mixes at 44.1 kHz (DirectMusic's synthesizer runs at its default 22.05 kHz and resamples the waves
  linearly), starts the first wave on time (DirectMusic starts a streamed wave it had no time to read ahead about
  0.5 s late: the first segment's lyrics come before its sound), and has no queue latency of its own (0; DirectMusic's
  was 0.33-0.46 s, `SetQueueLatency` sets one). XMP: no.
- Music: the comparison (`analysis/native-work/music/ref/`: `scenarios.txt` (15 scenarios, every container),
  `run-ref.sh`, `compare.py`, results `<name>.compare.txt`; captures in `.cache/music-cap/`), each later call made at
  the reference's distance from the first segment start and U2Music given a 0.35 s queue latency: segment starts,
  ends, aborts and loops, and all lyrics (Intro: 1,186), are at DirectMusic's times within 1 ms, except (a) where a
  call falls within a few tens of milliseconds of a boundary, DirectMusic's varying latency (0.0-0.46 s) picks the
  next one (M01 a beat, Sulferon a measure), or a segment started with nothing playing comes that much later, and
  (b) after a `Rand` (Angels, Body), where the two generators choose differently. The audio, rendered at 22.05 kHz,
  equals the capture to -60...-70 dB of residual over whole segments, after every switch, with the gain +0.05 dB;
  what differs is the first segment (DirectMusic's late first wave, 0.12-0.5 s), the second of each switch,
  sub-millisecond jitter and dropouts of the capture (a capture made while the machine was busy drifted: M08 was
  recorded again). The Angels and body2 captures could not be aligned by `compare.py` (repetitive music); their
  timelines match up to the random choices. Wine's own DirectMusic cannot be compared: its loader does not give the
  script (0x80004005), and its CallRoutine is a stub.
- Music, portability checked: the library and `u2music-render` build with g++ -m32 (x87) and 64-bit, with
  Emscripten (run under node) and with the Android NDK (arm64-v8a, armeabi-v7a, x86_64; no warnings); the native
  32-bit, 64-bit and wasm renders of the whole Intro are identical byte for byte (WAV and timeline). arm64: Player.cpp
  has one scalar `fcvtzs` (the emulator gap): the arm64 build's `-march=armv8-a+nosimd` covers it. The glue and the
  library compile with the native CMake build's own commands (32-bit: no diagnostics in these files; 64-bit: the
  glue only stops on the shared `UnTemplate.h` LP64 cast, S5) and with the stock-ABI flags (build.py, both settings
  of the switch).
- Music: the engine glue (`Engine/Src/Retail/UnMusicScript.cpp`, `#if U2_PORTABLE_MUSIC`; the DirectMusic code is the
  `#else`): the same entry points and stock behaviour (one script, `..\Music\<Container>.con`, DirectMusic shut down and
  started again for a new song, the volume from `[ALAudio.ALAudioSubsystem] MusicVolume` as Blend(-1500,100,V), lyric
  events only for "Intro" scripts, at most 16 a frame as the stock tool keeps). Output: natively the level's audio
  subsystem gets the player as its `FAudioStreamSource` (S4b's `SetMusicStream`; given again when the subsystem is
  made anew), and events go to the game when their frames have been played out (`StreamHeard`); the stock-ABI build
  plays through winmm's waveOut, 8 buffers of 2048 frames filled from `DMSendEvents` (no thread); with no output (no
  audio device, `-nosound`, a sink that stopped pulling for 0.5 s) the player is advanced by the clock without mixing,
  so the intro's events still come. Natively `windows.h` is no longer included (S0's "left" item). Switch:
  `U2_PORTABLE_MUSIC=1` on Engine in every native build (S1's CMake, when `Thirdparty/U2Music` is there); in the wine
  build `U2_PORTABLE_MUSIC=1 python3 tools/msvcabi/build.py --retail --out <its own folder> ...` links the `u2music`
  static library into Engine.dll (default: DirectMusic, as the stock), for an A/B in the game; a separate `--out`
  folder, because a define change does not make build.py recompile. Not done: no game run with either (no wine here);
  native link left to the build stages. XMP: no.
- HRTF (`Source/ALAudio/Src/ALAudioRetail.cpp`, native builds only: `UALAudioSubsystem::CreateContext`, which `Init`
  calls through `ALAUDIO_CREATE_CONTEXT`, the stock `alcCreateContext` in the stock-ABI build, whose ALAudio objects
  stay the same): `[ALAudio.ALAudioSubsystem] UseHRTF`, read from the ini (no property: the class keeps the stock
  one's), is asked of OpenAL Soft on or off where the library has `ALC_SOFT_HRTF`, with `ALC_STEREO_HRTF_SOFT` when
  on; for the frontend's "Headphone audio" switch, as engine-ut2004's. Check, native64 m01a with the null backend:
  `UseHRTF=True` logs "HRTF requested" and "HRTF is ACTIVE", without it "off" and "inactive". XMP: no.
- XMP's music: its ALAudio streams every `.ogg` (the songs, `SF_Streaming` sounds) through `GFileStream` as
  ST_Ogg/ST_OggLooping, and UnVcWin32.cpp has those cases for both games, but `UnUnix.cpp` had them for the retail
  game only (S4b), so natively XMP's songs could not be streamed. The Ogg cases (and the vorbis includes) are now
  the native streams' for both games (Core already links ogg and vorbis for both). Check, native64: the main menu
  opens `../Music/Resolution.ogg` and OpenAL Soft's wave backend records 30 s of the song in a real-time run.
  XMP: yes; retail: the same code.
- XMP: HRTF (the HRTF entry above) for XMP's subsystem. `UALAudioSubsystem::CreateContext` moved from
  `ALAudioRetail.cpp` to `ALAudioContext.h`, which each game's subsystem file includes where its OpenAL entry points
  are (the `ALFuncs.h` pointers are static to that file); XMP's class declares it and its `Init` makes the context
  through `ALAUDIO_CREATE_CONTEXT`, outside the stock-ABI build in both games now. `ALAudioWebProcAddress` is
  declared once, in `ALAudioSubsystem.h`. Check, native64 XMP-Garden: `UseHRTF=True` logs "HRTF requested" and "HRTF
  is ACTIVE"; the retail game's ALAudio builds natively as before.
- XMP: EAX on every platform, as engine-ut2004 has it. openal-soft, built with `ALSOFT_EAX` for Linux, Android and the
  web, answers the `EAX3.0` extension and `EAXSet`/`EAXGet`, so XMP's subsystem no longer limits EAX to Windows
  (`__EAX__`, `ALAudioSubsystem.cpp`). `Thirdparty/OpenAL/Inc/eax.h` spells its fields `int` where it had `long`: the
  structs cross into openal-soft's `EAXSet`, which reads 32-bit fields on every ABI, and an 8-byte `long` shifted every
  field after the first at 64 bits; the occlusion the subsystem sets is an `INT` for the same reason. The property-set
  GUIDs have internal linkage: the web links openal-soft statically, and it defines its own. `Init` logs why EAX is
  off. XMP's maps give no zone an effect (`ZoneInfo.ZoneEffect`), so EAX plays the generic room, with sounds out of
  sight occluded. `UseEAX=True` in XMP's default inis. Check, native64 XMP-Garden: "ALAudio: using EAX", openal-soft
  makes its four EAX effect slots and logs no error; the web logs the same line. XMP: yes; retail: its EAX stays
  Windows-only, where `eax.h` compiles to the same layout (natively only the unused EAX morph helper sees it).

## 64-bit (LP64)

- S0 (observation, nothing changed): with the stock-size asserts under `U2_STOCK_ABI`, the 64-bit GCC census of Core,
  Engine, Fire, Legend, ParticleSystems, UI, U2, U2AI, U2Dialog, feast has one error left besides UnMusicScript.cpp:
  `UnTemplate.h:2119` `TMapBase::FindRef`'s `return (TI) NULL;` with `TI=FString` is ambiguous where `NULL` is a
  `long` (UI, U2Dialog). Pointer truncations are only warnings under `-fpermissive` and were not counted. XMP: the same.
- S7 (observation, nothing changed): the NDK's clang at x86_64 (`-ferror-limit=0`, every engine source of the Android
  build) makes every pointer-to-smaller-integer cast an error (GCC's `-fpermissive` a warning; clang turns them into
  warnings only with `-fms-extensions`, which also makes `_rotl`/`_rotr` builtins and `__int64` a keyword, so it was not
  used). With the extra qualifications and `operator new( unsigned int )` fixed (Build system), these 32 sites are the
  only errors, 220 files failing because three are in Core headers: `Core/Inc/UnMem.h:39,47` (FMemStack alignment on
  a truncated pointer), `Core/Inc/UnTemplate.h:124` (`Align`), `STRUCT_OFFSET` (`UnTemplate.h:183`, as used at
  `Engine/Src/UnGame.cpp:1221-1224`, `UnStaticMesh.cpp:56,57`, `Fire/Src/UnFractal.cpp:3968,4052,4315,4508,4639`),
  `UI/Inc/UIComponents.h:51`, `UI/Inc/UnUIRenderTypes.h:160` (hashes), `Engine/Src/AStatLog.cpp:260,263`,
  `KPhysic.cpp:134`, `Retail/UnLegendMeshNatives.cpp:39`, `UnScript.cpp:3389`, `UnAudio.cpp:192`, `UnIn.cpp:78`,
  `UnSkeletalMesh.cpp:1058,1083`, `ParticleSystems/Src/SerializeParticles.cpp:22,57,97,121`, `UnForces.cpp:2886`,
  `UI/Src/UUIConsole.cpp:1051,1084` (STUDY C.7's list). Golem compiles at x86_64 as it is. The Android arm64-v8a and
  x86_64 builds wait for these (armeabi-v7a has none). XMP: the same sites, most of them.
- S5c (Golem at 64 bits; the changes: "Golem (GlmLib) and FEAST"): Golem itself has no 64-bit compile error, warning
  of a pointer truncation or known pointer-width assumption left (`-Werror=int-to-pointer-cast`; pointer-to-int
  narrowing is an error in C++). What the engine's side of Golem still assumes, for whoever builds the engine at 64
  bits (not changed here): `Engine/Inc/Retail/GlmLib.h`, the engine's own declaration of Golem's classes, has
  the 32-bit stock layouts in the classes the engine derives from
  (`RGemBoneHierarchyNode`, `REntPropertyObject`, `RKarmaSetupProp`, `RKarmaImpulseProp`, `RGemWorkspaceFolder`;
  `RetailUnknown`/`RetailSlot` placeholders); stock offsets into Golem objects: `(BYTE*)Blueprint + 0x90` (the
  blueprint as its entity factory) and `Model + 0x6c` (the model's attributes) in `Retail/UnLegendMesh.cpp`,
  `ImpulseProp + 0x14` in `KScript.cpp`; `LegendDatStringPrintf` (`Retail/UnLegendMeshRender.cpp`) passes
  `STR_Va` the place of its format on the stack (32-bit x86 only). The planned switch to Golem's own headers
  (Engine, S2 "not done") settles the declarations and layouts; the offsets become casts and members, and
  `LegendDatStringPrintf` must format with its own `va_list`. XMP: no.
- S5b (the pointers the engine and the game packages keep in integers; the changes: "Engine", "U2AI, U2Dialog and
  the game packages", "Golem", "Karma"). What a pointer in a 32-bit word became, by kind: a script int a native
  hands out and takes back (mesh nodes, the UI's key listeners, a spring's stiffness) holds a number given to the
  pointer (`Engine/Inc/UnPointerWords.h`); a script member that holds a C++ pointer (`KarmaData`, `KAng3`,
  `KConstraintData`, the actor tags, the stat log's archive and MD5 context, a dialog node's condition) is 8 bytes by
  Core's placeholder table, `PTRINT` in the generated headers (S5a); a pointer in an archive that only says "there is
  one" is Core's `AR_POINTER_WORD`, 4 bytes at every width; the particle archives' address keys are numbers; hashes
  and alignment keep using the low bits through `PTRINT`. Engine's view of Golem takes Golem's layouts and asks Golem
  for the two members it read at offsets. `LegendDatStringPrintf` (above) was settled by S7 (`vsnprintf` off 32-bit
  x86). The census tool: new `tools/dev/cast-census.py <build dir> <out> [gcc|clang]` (Validation, S5b). XMP: the
  same kinds of sites in its own packages.
- S5a: `Core/Inc/Core.h` defines `PLATFORM_64BITS` (x86_64, arm64, any LP64 or Win64 target: engine-uc2's test) or
  `PLATFORM_32BITS`. Before, `UnObjBas.h` tested `__x86_64__` alone, so arm64 would have written 8-byte pointers into
  the 4-byte bytecode slots. XMP: yes.
- S5a: object references in bytecode at 64 bits (`SERIAL_POINTER_INDEX`, every `PLATFORM_64BITS` target): the slots stay
  4 bytes (jump offsets count them) and hold the object's index in the object table, INDEX_NONE for None
  (`SerialPointerIndex`/`SerialIndexPointer`, `Core/Inc/UnObjBas.h`), as engine-uc2 and engine-ut2004 do. This replaces
  XMP's Linux table of serialized pointers (`GSerializedPointers`: 64K entries, searched linearly for every reference
  loaded). Readers: `FFrame::ReadObject`, the retail `ReadObjectPassive` (`UnScript.h`), `execBoolVariable`
  (`UnCorSc.cpp`), `SerializeExpr`'s `XFERPTR` and the retail disassembler (`UnClass.cpp`: `SCRIPT_OBJECT`,
  `DXFERPTR`). A native object waiting for registration keeps its name and the next object to register in
  `StateFrame`/`_Linker` (pointer-sized; `FName` and `_LinkerIndex` are 4 bytes), cleared by `Register`
  (`AUTOREGISTER_NAME`/`AUTOREGISTER_NEXT`, `UnObj.cpp`); at 32 bits the old members. XMP: yes.
- S5a: `UObjectProperty::Link` (`Core/Src/UnProp.cpp`) aligns an object reference to 4, not `sizeof(UObject*)`: the C++
  mirrors are `#pragma pack(4)`, so an 8-byte pointer sits on 4 there too (both references do the same). XMP: yes.
- S5a: native placeholders (engine-uc2's mechanism; `GNativePlaceholders`, end of `Core/Src/UnClass.cpp`, `#if
  !U2_STOCK_ABI`): a script `int` that stands in for C++ data of a pointer's size gets its C++ size when `UStruct::Link`
  links it (`LINKED_PROPERTY_SIZE`, `UnClass.h`): `PH_Member` advances the layout by that size, `PH_ArrayElement` makes
  it the element stride of an `array<int>` C++ fills with pointers; the property itself stays a 4-byte int. Entries
  (43): `Object.ObjectInternal` (the object header), `Subsystem.ExecVtbl`, `Player.vfOut`/`vfExec`, `Console.vtblOut`
  (secondary C++ bases); `Actor.CollisionTag`/`LightingTag`/`ActorTag`, `KarmaParams.KarmaData`/`KAng3`,
  `KConstraint.KConstraintData`, `StatLog.Context`, `StatLogFile.LogAr`, `ShadowBitmapMaterial.TextureInterfaces[2]`,
  `InternetLink.PrivateResolveInfo` (pointers in generated-header members: `PTRINT`, below); `Engine.Stats`,
  `Texture.RenderInterface`, `Cubemap.CubemapRenderInterface`, `Orientation.MA`, the `Ptr` of `ActorRenderDataPtr`,
  `LightRenderDataPtr`, `ProjectorRenderInfoPtr`, `StaticMeshProjectorRenderInfoPtr`, the `buffer` of `ComponentHandle`
  and `ParticleHandle`, `NotifyInfo.Target`/`NotifyFunc`, `ParticleTemplate.ParticleClass`, `DialogNode.Condition`,
  `UIConsole.InputActionListenerTable`, `WaterTexture.SourceFields`, `WetTexture.LocalSourceBitmap`,
  `IceTexture.LocalSource`, the UWeb maps `WebResponse.ReplacementMap[5]` and `WebRequest.VariableMap[5]` (sizeof the
  `TMap`) (pointers in hand-written declarations and typedef'd pointer structs); the seven `UIConsole` listener arrays
  (`PH_ArrayElement`); and `ActorBuffer.Padding`, a `byte` array of the 32-bit `sizeof(Actor)` that takes the C++ size
  of `AActor` (the stand-in copies of ParticleSprayerRI and Legend's render iterators). At 32 bits every size is the
  stand-in's own. XMP: yes, with its own entries (engine-uc2's list is a start).
- S5a: `PTRINT` in the generated headers: `tools/msvcabi/retail-ptrint.py`, a post-pass that `retail-dump.sh` runs after
  `retail-gccpack.py`, reads the table's C++ spellings (`CppType`) and writes `PTRINT` for `INT` in the members they
  name; run once on the current headers (11 members in `Retail/EngineClasses.h`, `PrivateResolveInfo` in
  `Retail/IpDrvClasses.h`; `--check` tells whether a header needs it). In the stock-ABI build `PTRINT` is `INT`
  (`Core/Inc/UnVcWin32.h`), so the code compiled against those members is the stock's; natively `unsigned long`. XMP:
  its exporter should read the table, as engine-uc2's does.
- S5a: the hand-written script mirrors were not `pack(4)` natively; at 32 bits that changes nothing, at 64 their 8-byte
  members (pointers, `DOUBLE`, `TArray`) moved off the script's offsets and their sizes got tail padding (`UPlayer`,
  `UCanvas`, `UConsole`, `UEngine`, `UGameEngine`, `FURL`, `FOrientation`, `AFluidSurfaceInfo`, `ATerrainInfo` and its
  layer structs, the mesh browser's property objects, the Fire textures, `UParticleSprayerRI`, the UWeb objects; found by
  `verifyclasses` and the DWARF check). Now `#pragma pack(push,4)`/`(pop)` under `#if !U2_STOCK_ABI` (Visual C++'s
  `/Zp4` already packs them) around the whole of `Engine/Inc/UnPlayer.h`, `UnCanvas.h`, `UnCon.h`, `UnEngine.h`,
  `UnGame.h`, `UnURL.h`, `UnFluidSurface.h`, `UnTerrain.h`, `Retail/UnRetailClasses.h`, `Fire/Inc/UnFractal.h`,
  `ParticleSystems/Inc/UParticleSprayerRI.h`, `UWeb/Inc/UWeb.h`, and around `FOrientation` in `Engine/Inc/Engine.h`, as
  engine-uc2 does; none of these headers has a `check()`, so no line number of a stock object moves. XMP: yes, for its
  own hand-written mirrors.
- S5a: the class-size check. `UStruct::Link` compared a native class's script size with the `PropertiesSize` the class
  arrived with, which was meant to be its C++ size; but a loaded native class has lost it by then (2,375 of 2,378 arrive
  with 0), so the check never fired, at 32 bits either. Natively the static constructor of `UStruct` records the C++
  size (`NATIVE_STRUCT_REGISTER`/`NATIVE_STRUCT_SIZE`, `UnClass.h`; under `U2_STOCK_ABI` the stock expression), and a
  mismatch stops the program at 64 bits (`NativeLayoutMismatch`, `appErrorf`) but under `ucc-bin verifyclasses`, which
  lists them all (`GLayoutWarnOnly`) and counts them; at 32 bits it stays a warning. XMP: yes.
- S5a: Core's own pointer-width code. `FMemStack::PushBytes` (`UnMem.h`) aligned a truncated pointer, `Align`
  (`UnTemplate.h`) cast a pointer to `DWORD`, `STRUCT_OFFSET` an address to `INT`: now through `PTRINT`. `TMap::FindRef`
  returned `(TI)NULL`, ambiguous for an `FString` value where `NULL` is a 64-bit `__null`: `(TI)0`, what Visual C++'s
  `NULL` gave (the `FString` "0"). A pointer archived as a 32-bit word that only says whether an object follows (`Ar <<
  *(DWORD*)&P` in `THashTable.h` and `FTimerManager.cpp`; S5b's UI and U2Dialog sites use it too) is `AR_POINTER_WORD`
  (`UnArc.h`): natively the word is the pointer's low 32 bits, 1 where those are 0, and a loaded word becomes the whole
  pointer, which the callers only test and replace; under `U2_STOCK_ABI` the stock statement. XMP: yes.
- S5a, the check: `ucc-bin verifyclasses` (`UCC/Src/UCCNative.h`) also compares every native class's recorded C++ size
  with its linked size, checks every placeholder entry (found in a loaded package, linked at its size, its `PTRINT`
  spelling the same size) and reads the bytecode of every loaded struct for references to a placeholder (script would
  see 4 bytes of 8): the only ones are Object.uc's `~ComponentHandle`/`~ParticleHandle` (`buffer!=0`), which test the
  pointer's low 4 bytes against 0 (wrong only for an object at an address whose low 32 bits are all 0): listed, not
  counted. `DUMP=` marks placeholders for `tools/dev/layout-check.py`. XMP: yes.
- S6: `Core/Inc/UnCorObj.h` whole under `#pragma pack(push,4)` natively (`#if !U2_STOCK_ABI`, as S5a's Engine headers
  and engine-uc2's `UnCorObj.h`): `UCommandlet` was 656 bytes at 64 bits, its script 652 (an `INT` bitfield after
  36 `FString`s, and GCC rounds a class with pointers up to 8), so S5b's `unreal2-bin` stopped at start on the size
  check (the `ucc-bin verifyclasses` log of that build has no such line; why was not looked into). Packed, it is 652; the other classes of the header keep their offsets
  (`USystem`'s two `INT`s before its strings, `UTextBuffer`, `UPackage`, `USubsystem` end on 8 anyway), and
  `UCommandlet_eventMain_Parms` is the script's 20 bytes. XMP: yes.
- S6: `Core/Src/UnObj.cpp` `FArchiveTagUsed::operator<<(UObject*&)` copied the object pointer in and out with
  `appMemcpy(..., sizeof(INT))` (a guard against misaligned pointers): 4 of 8 bytes, so the garbage collector followed
  a truncated pointer (S5b found it in `CollectGarbage` at m01a's load). `sizeof(UObject*)` now: the same 4 in the
  stock-ABI build. No census sees such a copy; a search of the engine for `memcpy`/`appMemcpy` with `sizeof(INT)` or
  `sizeof(DWORD)` finds no other pointer. XMP: yes.
- S6: a script struct whose member is a native placeholder (`ComponentHandle.buffer`, `ParticleHandle.buffer`,
  `NotifyInfo.Target`/`NotifyFunc`, the four render-data `Ptr`s, `Orientation.MA`, `ActorBuffer.Padding`) is linked at
  the C++ size, but copied member by member (`UStructProperty::CopySingleValue`, as the stock Core does), and the
  member's `UIntProperty` copies 4 bytes: every script copy of such a struct (a local, a parameter, `P_GET_STRUCT`'s
  read into an uninitialised C++ local) kept the destination's high half. That was S5b's "stale high half" of a
  `FComponentHandle` (`UUIConsole::execAddComponent`, `execSetOwner`: a UI component pointer 0x7fff5aef0688 over a
  0x5555... heap). Now `LinkedPropertySize` records each such placeholder of a script struct whose C++ size exceeds
  its property (none at 32 bits), and `UStructProperty::CopySingleValue` ends with `COPY_NATIVE_PLACEHOLDERS`
  (`UnClass.h`; `CopyNativePlaceholders`, `UnClass.cpp`), which copies those bytes whole for the struct and its
  super structs; in the stock-ABI build the macro is empty. Not changed: `UStructProperty::Identical` still compares
  the low 4 bytes (two handles 4 GB apart would compare equal), and `SerializeItem` writes 4 bytes (pointers in a save
  mean nothing, and the file stays the same at both widths). XMP: yes, for its own structs that hold pointers.
- XMP at 64 bits, first part: its bytecode object slots take the shared index scheme (UnClass.cpp kept the drop's own
  table of serialised pointers); the placeholder table gains XMP's pointer-holding script ints, as UT2004's headers
  declare them (Actor.OctreeNodes elements, FileLog.LogAr, KarmaParamsCollision.KarmaData, KarmaParams.KTriList,
  KRepulsor.KContact, SVehicleWheel.KContact), with each game's own entries inside its `U2_RETAIL` block;
  `retail-ptrint.py --xmp` reads the table as XMP sees it and `xmp-dump.sh` runs it, so XMP's generated headers say
  `PTRINT` for them (and for the shared entries: CollisionTag, KAng3, KConstraintData, TextureInterfaces,
  PrivateResolveInfo). Core and Engine compile at 64 bits; IpDrv, UI, ParticleSystems and Editor still have casts.
  XMP: in progress; retail: no change (its table view and headers are the same).
- XMP at 64 bits, second part: every package compiles and links (`native64` with `U2_GAME=xmp`), and the Community
  Edition's packages link at their C++ layouts: `ucc-bin verifyclasses` (Engine, Fire, IpDrv, UWeb, Legend,
  ParticleSystems, UI, U2) finds no class linked at another size and no placeholder problem, and
  `tools/dev/layout-check.py` against the program's DWARF finds only `Object.Alignment` (4 bytes in script, 2 in C++,
  as at 32 bits and in the stock DLLs). What it took:
  pointers in script ints: placeholders for MasterServerLink.LinkPtr and MasterServerClient.MSLinkPtr (`PTRINT`, as
  UT2004's headers), Canvas.pCanvasUtil, HardwareShader.PixelShader and VertexShader, MotionBlur.RenderTargets and
  Movie.FMovie (hand-written declarations); the `(INT)` casts that stored Karma, octree and file-log pointers in
  `PTRINT` members became `(PTRINT)`; the retail-only placeholder entries (NotifyInfo, ActorBuffer, Engine.Stats,
  DialogNode) moved into the table's `U2_RETAIL` blocks;
  pointers handed to script: `UnPointerWords.cpp` left `Src/Retail` and Engine.h includes its header for both games:
  the UI's key listeners, the spring's stiffness, and the UI monkeys' list data (U2.cpp's natives give the address
  of an array's first entry, UMultiColumnList takes it back with `ScriptIntToPointer`);
  archives: XMP's UI pointers go through `AR_POINTER_WORD`, and its particle archives take the retail game's native
  keys (a number per object, the same file format) in place of the address;
  4-byte packing: the hand-written script mirrors that the retail work had packed only in the retail game's view
  (UnCanvas.h, UnCon.h, UnEngine.h, UnFluidSurface.h, UnGame.h, UnPlayer.h, UnTerrain.h, UnURL.h, UnFractal.h,
  UWeb.h, FOrientation) are packed natively in both; UnMaterial.h and UnCameraEffects.h (whole, as UT2004's), UClient,
  and XMP's hand-written copies of exported script structs (EngineStructs.h's server reports: FServerResponseLine
  was 128 bytes in C++ and 120 in script; IpDrv's FQueryData and FMD5UpdateData; the particle FTConnectionInfo and
  FProjSettings) are packed too, as the generated headers pack theirs;
  code the retail work had fixed for 64 bits only in its own branch: the key aliases' struct (`sizeof(FAlias)`, S5b:
  the 64-bit game crashed on its first key press), the sample-loop search's pointer compare, the pointer hashes;
  Karma's farfield keyed a pair of models by its two pointers in a QWORD: `KModelPairType` (UT2004's name) is that
  QWORD at 32 bits and both pointers at 64 (UT2004's 64-bit key keeps the low halves only and can collide);
  `FMallocAnsi` at 64 bits never returns an address whose low 32 bits are 0, so script's handle validity operators
  (the retail game's `~`, XMP's `?` and `!` on ComponentHandle and ParticleHandle), which compare the low 4 bytes of
  the pointer with 0, are exact; `verifyclasses` lists them;
  verify: XMP's `verifyclasses` loads Fire and UWeb too and counts the link-time size warnings and the placeholder
  problems (`UCCVerifyNativeExtras`, which also writes `DUMP=`); UCC.cpp keeps its line count;
  Editor: the poly texture command parses a QWORD at 64 bits; `Min((INT)1024,(INT)...)` as UT2004.
  The scripted drive on XMP-Garden (deploy, the bay's Raptor into the wall, `-TESTRUN`) at 64 bits repeats itself
  line for line and matches the 32-bit SSE build (`native-sse`, same sources, same window size) in every pawn and
  camera line to the end, and in the random state up to tick 2100, where two runs of the 32-bit SSE build already
  part from each other (something tied to the wall clock draws numbers there).
  XMP: yes; retail: its views of the changed files are the same but for the natively shared packing and allocator.
- With the test runs' viewport clock fixed ("Validation": the coronas' random numbers), the Raptor drive on
  XMP-Garden agrees between the 32-bit SSE build and the 64-bit build to the last tick: every test line (pawn,
  random state, use) and the final random number, 11510 on both. XMP: yes.
- XMP's `ScriptedTexture.RenderTarget`, a script `int` in which C++ keeps its `FScriptedRenderTarget*`, joins the native
  placeholders (`PTRINT`, `UnClass.cpp`; `retail-ptrint.py --xmp` writes it into `EngineClasses.h`). At 64 bits the
  pointer stored through `&RenderTarget` covered half of `RenderViewport`, and the first frame of a map with a scripted
  texture crashed in `SetRenderTarget` (BSE RaptorRace 2004's XMP-BSE-Morolod). Check: `ucc-bin verifyclasses` matches
  every layout; Morolod runs and draws at 64 bits. XMP: yes; retail: its Engine has no ScriptedTexture.
- The parameters C++ hands a script function. `ULegendMeshInstance::GetEntity` (`Retail/UnLegendMesh.cpp`) calls
  `PulseLineGenerator.SetMeshOwner( int i, Actor A )` on the particle generators a mesh carries with a frame it
  declared as `struct { INT; AActor*; }`: natively at 64 bits the pointer went to 8, while script frames align every
  parameter to 4 (`PROPERTY_ALIGNMENT`, and `UObjectProperty::Link` as above), so `A` was read from 4 to 11 and
  `MeshOwner` got the actor's low 32 bits in its high half. The leech gun's mesh carries four of these generators
  (M09E: `PulseLineGenerator4`-`7`, `MeshOwner` 0x5b5da39000000000 with `weaponInvLeechGun0` at 0x55555b5da390), and
  the first full `ULevel::CleanupDestroyed` after them (128 destroyed actors, a save, `OBJCLEAN`), which walks every
  object outside the transient package, stopped in `UObject::IsValid` (a player's report: M09E, killing a
  mercenary). Now the frame is `APulseLineGenerator_eventSetMeshOwner_Parms`, `#pragma pack(4)`, which
  `tools/dev/layout-check.py` compares with the script function like the generated event frames. The other frames
  written by hand for `ProcessEvent` (Conform, SetAttachment, Trigger, HurtRadius, NotifyStateChange, the particle
  forces' templates, UCC's script commands, UI's key events) have every member where the script frame has it at 32
  and 64 bits. 32-bit targets (x86, armeabi-v7a, wasm32) were not affected; the stock-ABI object is unchanged. XMP:
  no (the file is the retail game's alone); retail: yes.

## Android (Gradle project, JNI bridge, emulator)

- S7: `Android/` copied from engine-ut2004's (the owner's choice, STUDY A.8: an FPS touch overlay, gyro aiming and
  mouse-driven menus, as Unreal II needs) without its nine vendored `org/libsdl/app/*.java`; unchanged: `gradlew`,
  `gradlew.bat`, the wrapper (Gradle 9.6.0), `gradle/gradle-daemon-jvm.properties` (JDK 17), root `build.gradle` (AGP
  9.4.0), `gradle.properties`, `.gitignore`, the seven `touch_overlay/*.png`, the manifest's structure. Renamed:
  application id and namespace `com.unreal2.android` (package folder `java/com/unreal2/android`, every `package` line
  and intent extra `com.unreal2.android.*`), `rootProject.name 'Unreal2'`, `app_name` "Unreal II", log tag `Unreal2`
  (`GameActivity`, `MainActivity`, `GyroAim`, `Storage`), the game folder `Unreal2` (internal
  `files/Unreal2`, `/sdcard/Unreal2`, `Android/data/com.unreal2.android/files/Unreal2`, an SD card's `Unreal2`; still
  recognised by `System/Core.u`), the settings the launcher copies back `System/Unreal2.ini`, `System/User.ini`,
  `Save`, the title "UNREAL II", `getLibraries()` `{"SDL2","Unreal2"}`, the overlay class `TouchOverlayView`. Logic
  unchanged (`CPUSPEED=3000`, the ARGS extra first). Why: the APK (owner's goals 2 and 3). XMP: the same app under
  its own id.
- S7: `Android/app/build.gradle` from engine-ut2004's with engine-uc2's two pieces: SDL's Java classes compiled from
  the SDL checkout the C library is built from (`sourceSets.main.java.srcDir`, `-Psdl2Dir`, else
  `<repo>/../deps/SDL2`, else a clone into `Android/build/SDL2`; also passed as `FETCHCONTENT_SOURCE_DIR_SDL2`) and the
  engine `RelWithDebInfo` in every variant (`-PnativeDebug` opts out). New: `-PabiOnly=<abi>[,...]` (one ABI while
  porting), `-PnativeJobs=<n>` (a Ninja job pool: the machine runs several builds), `-Parm64Simd` (below, "ARM");
  `-PkarmaDir`, `-Pgl4esDir`, `-Px86abi` kept; `-PnoKarma` dropped (the root CMake has no Karma switch). Targets
  `SDLLaunch u2_android_bridge OpenAL`; task `u2SystemOverlay` puts `Engine/Config/android/{Default,DefUser}.ini` into
  the APK's assets (`system/`), which `Storage.installSystemFiles` installs into the game folder's `System/` before
  each start. Version 0.1.0 (100). Signing unchanged on purpose: `ueAndroidSigning` / `UE_ANDROID_SIGNING`, the one key
  of every port, kept outside the repositories. XMP: the same.
- S7: the JNI bridge `Android/app/src/main/cpp/android_bridge.cpp` (UT2004's, renamed):
  `Java_com_unreal2_android_GameActivity_nativePrepareProcess` makes `Cache/ Save/ Logs/`, sets `HOME`,
  `U2_ANDROID_DATA`, `U2_ANDROID_BASEDIR=<root>/System` and changes directory there; log tag `Unreal2Bridge`; library
  `libu2_android_bridge.so`. `Core/Src/UnUnix.cpp` `appBaseDir()` (its `__ANDROID__` branch from the engine-uc2 merge)
  reads `U2_ANDROID_BASEDIR` (was UT2004's name). XMP: the same.
- S7: Core's other Android pieces (all `#if defined(__ANDROID__)` or non-x86, the wine build unchanged):
  `Core/Inc/FOutputDeviceFile.h` writes every log line to logcat too (tag `Unreal2`, `WriteLogcat`, long lines split
  over entries; engine-ut2004's), which the emulator test reads; `Core/Src/UnUnix.cpp`: the system property
  `debug.unreal2.nofault` (was `debug.ut2004.nofault`) leaves hardware faults to Android's crash reporter, and its
  `<sys/system_properties.h>` include moved from the `_WIN32` branch (a merge slip) to the POSIX one;
  `Core/Src/UnAnsi.cpp`: no `<execinfo.h>`/`backtrace()` on Android (bionic has it from API 33; minSdk is 24), so
  `-TESTRANDTRACE` is a no-op there; `Core/Src/UnCorSc.cpp`: the retail script cycle clock
  (`ClockScriptCycles`) reads `__builtin_ia32_rdtsc` only on x86, `appCycles()` elsewhere (lines move only after the
  file's last `check()`, so the stock-ABI object should be unchanged; checked under "Validation"). The `setpwent` and `backtrace_symbols` cases were
  already guarded (`FFileManagerUnix.h`, `UnUnix.cpp`). XMP: the same pieces.
- S7: `Source/SDLLaunch/Src/SDLLaunchAndroid.cpp` (new, all `#if defined(__ANDROID__)`): `extern "C" SDL_main`, which
  SDLActivity looks up in `libUnreal2.so`, sends stdout and stderr to logcat (tag `Unreal2-stdio`, a pipe and a reader
  thread: engine-ut2004's) and calls the launcher's `main` (`SDLLaunch.cpp`, not edited). XMP: the same.
- S7: `Source/GL4ESDrv` (new package, `GL4ESDrv.GL4ESRenderDevice`): engine-uc2's pattern, a subclass of
  `UOpenGLRenderDevice` that changes only the binding, through the device's existing virtuals: `Init` marks the GL
  library loaded (SDL loads EGL/GLES with the window; no `libGL.so.1`), `SetRes` asks SDL for an OpenGL ES 2.0 context
  before the base class's mode set, `MakeCurrent` initialises gl4es once the first context is current (its `LIBGL_*`
  environment as engine-ut2004's GL4ESDrv and engine-uc2 set it: real VBOs, no batching, no shader archive, no FBO
  unbind; `LIBGL_NOBGRA` on the emulator), `FindProc` takes every entry point from `gl4es_GetProcAddress`. Compiled
  default `NumAASamples=0`. OpenGLDrv is not edited (the client worker owns it). XMP: the same if its OpenGLDrv keeps
  those virtuals.
- S7: the launcher's renderer selection (`MainActivity.RENDERERS`, the one change of the Java files beyond names):
  engine-ut2004's entries are its own `-GL4ESRENDERER`/`-NULLRENDERER` switches, which this engine does not have (and
  the retail engine has no NullRenderDevice); here "GL4ES" adds
  `-ini:System:[Engine.Engine]:RenderDevice=GL4ESDrv.GL4ESRenderDevice`, which the launcher (`SDLLaunch.cpp`) applies
  before its device replacement. XMP: the same.
- S7, open (other workers' areas; in `analysis/native-work/S4-STATE.md`): the launcher's device replacement maps
  `D3DDrv` to OpenGLDrv, which cannot run on Android (map to `GL4ESDrv.GL4ESRenderDevice` there; until then a game
  folder with the retail `Unreal2.ini` needs it removed, which the emulator test does); the touch overlay's natives
  (`nativeIsMenuVisible`, `nativeTouchAxis`, `nativeTouchLook`, `nativeTouchButton`, `nativeGyroLook`, engine-ut2004's
  SDL2Viewport.cpp) are not in SDL2Drv; ALAudio's `AL_DLL` is `libopenal.so.1`, the APK has `libopenal.so`.
- S7: `tools/test/android-emu-test.sh <game folder> <abi> [seconds] [map] [switches]` (from the work folder's
  template of the other ports): package `com.unreal2.android`, folder `/sdcard/Unreal2` pushed once from the given
  game folder without `directx9c/` and without the player's `System/Unreal2.ini`/`User.ini` (the engine makes them
  from the APK's Android inis), room on `/sdcard` checked first, log tag `Unreal2`, default map `TutA`, logs and
  screenshots in `<work>/run/android-emu/`. Not run yet (no emulator in this stage). XMP: the same with its folder.
- S8 (x86_64 on the emulator): the x86_64 APK builds from the tree as it is (`./gradlew :app:assembleRelease
  -PabiOnly=x86_64`): the LP64 work left no clang error. What the first runs on the emulator needed, in order:
- S8: `Core/Src/UnUnix.cpp` `appGetDllHandle`: on Android the engine is the app's shared library (`libUnreal2.so`,
  loaded by `System.loadLibrary`), so `dlopen(NULL)` is `app_process` and its `dlsym` finds no `GLoaded<Package>`; a
  package without a `.u` file (SDL2Drv, the first the engine binds) stopped the start with "Can't find file for package
  'SDL2Drv'". Under `__ANDROID__` a `dlsym(RTLD_DEFAULT, ...)` (bionic searches the calling library too) now answers
  "in the program" ((void*)-1), as engine-ut2004 does. Native only (UnUnix.cpp is not in the stock-ABI build). XMP:
  the same.
- S8: the recovered Karma's `CxSmallSort::New` at LP64 (patch 0005, "Karma"): the first level with Karma actors
  (TutA) faulted at its load in `McdSpaceFreezeModel` under the NDK's clang. XMP: the same patch.
- S8: `SDL2Drv/Src/SDL2Viewport.cpp` `ResizeViewport`, engine-ut2004's three Android pieces (all `__ANDROID__`): the
  orientation hint `LandscapeLeft LandscapeRight` before `SDL_CreateWindow` (SDLActivity took the activity's
  orientation from the window's shape: a portrait screen with the game's picture in a band across it and the
  overlay laid out for portrait), `SDL_WINDOW_FULLSCREEN_DESKTOP` always (immersive: no status or navigation bar), and
  the viewport at the drawable's size (`SDL_GL_GetDrawableSize`; the surface is the screen whatever size the ini
  asks for). XMP: the same.
- S8: `SDLLaunch/Src/SDLLaunchAndroid.cpp`: SDLActivity passes the program name `app_process`, and the launcher names
  the ini and the log after the program (`appPackage`), so the game wrote `System/app_process.ini` and
  `app_process.log` and never `Unreal2.ini` (which MainActivity's "Copy settings and saves" copies back). `SDL_main`
  hands the launcher a copy of the arguments with `Unreal2` first: a copy, because SDL frees its own strings after
  `SDL_main` returns (writing into its array made scudo abort the process at every exit, "corrupted chunk header").
  XMP: the same with its own name.
- S8: `SDL2Drv/Src/SDL2Viewport.cpp` `USDL2Viewport::Destroy` (every native build): the render device leaves the
  viewport (`Exit`, and is deleted unless it is the engine's) before `CloseWindow`; `UViewport::Destroy` (stock
  0x10372e90) closes the window first and makes the device leave after. Exit deletes textures through GL: gl4es looks
  `glDeleteTextures` up through SDL at its first call, which after `SDL_DestroyWindow` (EGL unloaded) gives NULL, so
  every exit on Android ended in SIGSEGV (`gles_glDeleteTextures is NULL`); desktop GL ignores calls without a context.
  The device's `Exit` is the same call either way, so `UViewport::Destroy` finds no device left. XMP: the same.
- S8: the touch overlay's natives (S7's open point), `SDL2Drv/Src/SDL2Viewport.cpp` under `__ANDROID__`, from
  engine-ut2004's: `Java_com_unreal2_android_GameActivity_nativeIsMenuVisible`, `nativeTouchAxis`, `nativeTouchLook`,
  `nativeTouchButton`, `nativeGyroLook`. They store what the UI thread asks for under an SDL spin lock (no
  `<atomic>`/`<mutex>`, whose headers meet UnFile.h's `clock` macro) and the end of the retail `UpdateInput` applies it
  once a tick, adapted to this game: the stick is added to the player's `aStrafe` and `aBaseY` as the strafe and
  move keys held at its tilt (`Axis ... Speed=300` for the tick; the retail `DefUser.ini` binds no joystick axis, and
  this needs no ini change), the drag is `IK_MouseX`/`IK_MouseY` as the mouse, FIRE/ALTFIRE/JUMP/CROUCH are the keys
  the retail `DefUser.ini` binds (left and right mouse, Space, C), NEXTWEAPON is `]` (`NextWeapon | ZoomOut`; the
  wheel is not bound), MENU is Escape (`SendEvent ShowMenus`) and its typed character, the gyro is whole rotation
  units of `aTurn`/`aLookUp` with retail PlayerInput's 0.24 scale. A menu is up while the console does not draw the
  world (`UConsole::bNoDrawWorld`, which the menus' CodeMonkey `Pause` sets; the attract mode's main menu does not
  pause the level), the level is paused, or `bShowWindowsMouse`. On a menu the touches reach SDL as mouse events, and
  the menu's cursor, which takes the Windows mouse's place while the mouse is not captured
  (`UMouseCursor::GetScreenCoordsI`), is put under the finger: the mouse is released on a menu (SDL's relative mode
  drops a touch's position: x and y 0), a touch's motion sets `WindowsMouseX/Y`, and its press and release are held
  back one tick (the UI finds what is under its cursor in its own tick, after the touch moved it). XMP: the natives,
  with its own bindings and menus.
- S8: `Core/Src/UnAnsi.cpp`: `-TESTRANDTRACE` on Android, with `_Unwind_Backtrace` and each caller as an offset in
  its library (`dladdr`), for `llvm-symbolizer --obj=<unstripped libUnreal2.so>`, plus the script's own lines; it found
  where the emulator's TutA run left the Linux one (Validation, S8). The stock-ABI object is unchanged. XMP: the same.
- S8: `tools/test/android-emu-test.sh` counts the engine's own signal handler ("Signal: SIG...", which leaves the
  process cleanly) as a fault.
- S8, seen and not changed (the renderer's): gl4es exports `GL_ARB_vertex_array_bgra` only with `LIBGL_VABGRA=1`,
  so OpenGLDrv warns "no BGRA vertex arrays: vertex colours are drawn with red and blue exchanged" and does: TutA's
  terrain lit by the sunset has its rock bluish. `LIBGL_VABGRA=1` in GL4ESDrv fixed the terrain but broke the control
  room's glass (panes missing or opaque: gl4es's BGRA conversion of buffer-object colours), so it was not kept; the
  fix belongs in OpenGLDrv (colours swizzled where the device has no BGRA arrays) or in gl4es.
- S9: the emulator tools in the repository (S8's were in its scratch folder), all on the work folder's emulator:
  `tools/test/android-emu-env.sh` (sourced: `ANDROID_AVD_HOME` `<work>/.cache/android-avd`, `ANDROID_USER_HOME` and
  `ANDROID_EMULATOR_HOME` `.cache/android-user`, `ANDROID_TMP`/`TMPDIR` `.cache/android-tmp`, `ANDROID_SERIAL`
  `emulator-5582`; `U2_EMU_AVD`, `U2_EMU_PORT`, `U2_EMU_DISPLAY`, `U2_EMU_CORES` change them),
  `android-emu-start.sh [stop|status]` (writes the AVD `u2-x86_64` when it is missing, with S8's settings on the SDK's
  `system-images;android-30;google_apis;x86_64`; gives the emulator the running adb server's public key; starts it on a
  private rootful Xwayland through `private-display.sh`, `-gpu host`, and waits for `sys.boot_completed`; `stop` is
  `adb emu kill`, then the display), `android-emu-run.sh <name> <max s> <args>` (S8's `emu-run.sh`: one run until
  "TestRun: tick N exit", the log, the `-TESTSHOTS` pictures as PNG and a summary in `<work>/run/android-emu/<name>/`),
  `android-scenario.py` (S8's `emu-scenario.py`: scenario.py's steps through adb, plus `tap` and `swipe`; `WAIT_SCALE`
  stretches the waits for an ARM library) with `tools/test/scenarios/u2-goals-android.scn` (S8's goals by touch and
  keys; goal 1 waits 40 s after CS_Intro, S8's open point) and `u2-touch-android.scn` (the move stick, FIRE and MENU
  in m01a). `android-emu-test.sh` sources the environment, so adb reaches that emulator alone. BUILD.md "Android" and
  its prerequisites (the emulator package, the image) describe them. XMP: the same with its package and folder.
- Android recheck (the tree after the web build, the Karma changes, main's maps fixes and the exit-signal fix): the
  `:game` process outlived the game. After the menu's QUIT or the console's `quit` the engine logged "Exiting.",
  `SDL_main` returned and SDLActivity finished `GameActivity` ("Finished main function", `onDestroy`, "SDLActivity
  thread ends"), but nothing ended the process: Android kept it cached, the stdio reader thread of
  `SDLLaunchAndroid.cpp` blocked in `read`. The next Start game ran `SDL_main` again in that process, with
  `libUnreal2.so` still loaded and the first run's globals (the log showed the first run's command line), and it died
  after "Object subsystem initialized" (SIGSEGV, the engine's handler). `GameActivity.onDestroy` (engine-uc2's) now
  ends the process after SDLActivity's own `onDestroy` has waited for `SDL_main`, when the activity is finishing (not
  for a configuration change). Check on the emulator (x86_64): before, the console's `quit` (`-TESTEXEC=60:quit`) left
  the process alive two minutes later and the second start faulted; after, "Process com.unreal2.android:game ... has
  died" a second after "Finished main function", a second start ran in a new process, reached m01a and ended the
  same way, and the main menu's QUIT from the attract mode (it quits without a question) ended the process and
  showed the launcher. XMP: the same (the activity is the port's).
- Android recheck, seen and not changed (the emulator, not the app): the emulator console's `event send
  EV_KEY:...` (android-scenario.py's `keydown`/`keyup`) reached no input device of the AVD (`getevent` shows nothing;
  `event text` arrives on the `qwerty2` keyboard; `sendevent` is refused by SELinux), so the goals' W held for 2 s
  did not walk; `input keyevent` keys (Escape, 1) and the touches did their part. After key events the device leaves
  touch mode and the launcher's countdown does not run (`MainActivity` stops it when touch mode is left), so a
  scripted `am start` waits until a touch (a tap on the home screen first) or Start game.
- XMP on Android. The Gradle project built the root CMakeLists' game (xmp on this branch) inside the retail game's
  app: the game now picks the app (`-Pu2Game`, default the CMakeLists' `U2_GAME`): XMP is `com.unreal2.xmp`, its
  folder and log tag `U2XMP` (`U2_GAME_NAME`, `BuildConfig.GAME_NAME`), its settings to copy back `U2XMP.ini`,
  `User.ini`, `MyU2XMP.ini`, `MyUser.ini`, its inis `Engine/Config/xmp/android/`; the Java classes keep the
  namespace `com.unreal2.android`, so both apps install side by side. The NDK's clang refused three XMP-only
  pointer-to-DWORD casts at 64 bits (the stats constructors' block sizes, the Karma debug colours), now PTRINT.
  The emulator tools take the game too (`android-emu-env.sh`), and the test pushes a game folder of links (the
  web's stage) as one tar with its links followed: adb push recreates a folder's links on the device, which shared
  storage refuses. Check: an x86_64 APK (`-PabiOnly=x86_64`) on the android-30 x86_64 emulator brings XMP-Garden
  up for play, GL4ES on the emulator's GL translator, HRTF and the bicubic lightmap filter reporting, still running
  after 120 s (`android-emu-test.sh`); the Community Edition's first start asks about the master server list, as
  on Windows. The ARM ABIs: XMP's IpDrv cast its socket lengths through `DWORD*` (`GCC_OPT_INT_CAST`), which is
  glibc's `socklen_t` but not 32-bit bionic's (`int`): the retail branch's `SOCKLEN*` for both games now, the same
  type on Linux. Check: one APK with the three ABIs (`-Parm64NoSimd`, no AdvSIMD scalar conversions in any arm64
  library) brings XMP-Garden up for play as armeabi-v7a and as arm64-v8a under the emulator's ARM translation,
  still running after 300 s.

## ARM (armeabi-v7a, arm64-v8a) and the emulator's missing instructions

- S7: `UE_ANDROID_ARM64_NOSIMD` (root `CMakeLists.txt`, default OFF; the Gradle build passes ON unless `-Parm64Simd`):
  for arm64-v8a `-march=armv8-a+nosimd` goes into `CMAKE_C_FLAGS`/`CMAKE_CXX_FLAGS` before the fetched libraries,
  so SDL2, OpenAL Soft, gl4es and Karma get it too. Why: the emulator's ARM translation (`libndk_translation` 0.2.2)
  dies on the AdvSIMD scalar `fcvtzs Sd, Sn` clang emits for float round trips (STUDY A.7); `+nosimd` keeps the FP unit
  and the ABI and removes AdvSIMD. Two dependencies include `<arm_neon.h>` by `__aarch64__` rather than `__ARM_NEON`
  (`arm_neon.h` then stops the build): astc-encoder (gl4es's texture transcoder, `astcenc_mathlib.h`) and OpenAL
  Soft's `common/pffft.cpp`; the same block passes `-DASTCENC_NEON=0 -DPFFFT_SIMD_DISABLE` (their scalar code).
  etcpak and OpenAL Soft's mixers test `__ARM_NEON` or its CMake probe. armeabi-v7a needs nothing (VFP conversions).
  XMP: the same.
- S9: both ARM ABIs run on the emulator's translation (`libndk_translation` of the Android 11 x86_64 image) from the
  tree as it is: no source or flag change. armeabi-v7a (`-PabiOnly=armeabi-v7a`, a fresh configure) and arm64-v8a
  with `UE_ANDROID_ARM64_NOSIMD` (the Gradle default) build; arm64's five libraries have no AdvSIMD `fcvt` (scalar or
  vector), and no instruction the translation lacks was met: no SIGILL in any run (TutA, m01a to tick 1805, a touch
  session in m01a, the menus). The recovered Karma with the build's patches (`patches/metoolkit-karma-decomp`, the LP64
  ones among them) runs at arm64 as at x86_64 (m01a's Karma actors, the same random number). A run takes about 2.4 (armeabi-v7a) and 3.9 (arm64-v8a) times as long as
  the x86_64 one, most visibly at a level's start: with the Android inis m01a stays on its "INITIALIZING" screen for
  minutes, so the scenarios need `WAIT_SCALE`. Seen, not changed: the log says "OS Type=x86 Linux" on ARM
  (`Core/Src/UnUnix.cpp` `appPlatformPreInit` labels every Linux build but x86_64 so, `GRunningOS` `OS_LINUX_X86`).
  Numbers under "Validation". XMP: the same.
- The emulator's exception is opt-in. Owner: these flags are exceptions for the emulator; the final build is properly
  optimised.
  - A device build of arm64-v8a is the NDK's `armv8-a` with AdvSIMD: astc-encoder and pffft take their NEON code.
  - `-Parm64NoSimd` (Gradle) passes `UE_ANDROID_ARM64_NOSIMD=ON`, S7's flags, and adds `-arm64nosimd` to the version
    name. Gradle always passes the option, so a configure cache never keeps the other setting. `-Parm64Simd` is gone.
  - `tools/test/android-emu-test.sh` refuses an arm64-v8a run from an APK without that version name.
  - Both built (`-PabiOnly=arm64-v8a`):
    - The device APK: `libUnreal2.so` has 16986 AdvSIMD vector instructions and 32 scalar SIMD `fcvt`, `libSDL2.so`
      5419 and `libopenal.so` 3660 vector instructions; version name `0.1.0`.
    - The emulator APK: no scalar SIMD `fcvt` in any library; version name `0.1.0-arm64nosimd`.
  - On the emulator, the test refuses the device APK, and the emulator APK is still running TutA at 300 s. XMP: the same.
- Android recheck: `Engine/Inc/UnLaunchTest.h`, the test run's log of the x87 control word (`-TESTPROBE`, from main's
  maps fixes), read it with `fnstcw` under `__clang__` or `__GNUC__` alone, which stopped the armeabi-v7a build
  ("invalid instruction"; the NDK's aarch64 clang and Emscripten's refuse it too). It is now x86 only (`__i386__` or
  `__x86_64__`). The stock-ABI target (`i686-pc-windows-msvc`) defines `__i386__`: `build.py --retail --files
  Launch.cpp Launch` before and after gives the same object but the COFF time stamp. XMP: the same.

## Web (Emscripten: the browser, through the frontend's page)

The web build is the frontend's (`unreal-frontend-arch-private`, target `unreal2`): a bare loader the page hosts, its
glue injected on `Module.UE` (the frontend's `docs/02`, `docs/05`, `docs/10`). Reference: engine-ut2004's web build
(the same engine generation), engine-uc2's, engine-ut3's page tools.

- WEB: presets `wasm` (-O2 with DWARF and assertions: the everyday build and the page's `-debug` engine),
  `wasm-debug` (-O0; gl4es stays at -O2, whose ARB program generator has too many locals for a browser at -O0 with
  Asyncify) and `wasm-perf` (-O3, no assertions, a side symbol map), with Emscripten 5.0.7's toolchain file from
  `$EMSDK` (`CMakePresets.json`). Root `CMakeLists.txt`, `if(EMSCRIPTEN)` arms (engine-ut2004's): clang's leniency
  flags as on Android; `-pthread` on every object (the engine runs on a pthread, and a shared-memory link needs the
  atomics feature in every object, the fetched libraries' too); `-fno-lifetime-dse` (clang's spelling of the flag
  GCC gets: the engine reads members of objects it has destroyed, engine-uc2's finding); one `-O` per mode (the
  configuration's own flags blanked); SDL2 is Emscripten's port (`-sUSE_SDL=2`, an interface target named
  `SDL2::SDL2-static`); openal-soft static with its `web` backend (an AudioWorklet fed by a mixer pthread), compiled
  C++20 with exceptions and its SSE mixers through Emscripten's SIMD headers (`-msimd128 -msse4.1`); GL4ESDrv built
  and linked first; no `ucc-bin`. XMP: the same arms.
- WEB: exceptions. Emscripten compiles C++ without landing pads unless `-fexceptions` (JavaScript exceptions; wasm
  exceptions fail Binaryen's Asyncify pass), and a call made from a function with a landing pad goes through a
  JavaScript trampoline. The engine's guards are plain blocks natively, so the only `catch` blocks are the ones that
  catch a throw as part of their work: the package loader and the linker (`appThrowf` for a missing or broken package,
  a missing import), the map load, the sound table, FEAST's lexer and parser, Golem's agent compiler and the GL
  renderer's draw guard. Those eight files are compiled with `-fexceptions` (root `CMakeLists.txt`, `_u2_web_eh`)
  and the link enables catching; every other object has no landing pads. A throw from any frame then reaches them as
  natively (the frames between run no destructors). Without it the first boot aborted on the startup URL's caught
  "Can't find file". engine-uc2 and engine-ut2004 instead make the loaders fail soft under `__EMSCRIPTEN__`. XMP: the
  same file list plus its own catching files.
- WEB: `Core/Inc/Core.h` (at its end, macros only: the files that use them keep their lines, so the stock-ABI objects
  are unchanged): `APP_THROWF_ECHO` (`Src/UnMisc.cpp` `appThrowf`: on the web "[appThrowf] <reason>" on the console
  before the throw, so a throw nothing catches still names its cause; the UI's menus throw and catch about a hundred
  "Failed to find object 'Enum UI.EAlignment'" while they load, as natively) and `TAG_USED_*` (`Src/UnObj.cpp`
  `FArchiveTagUsed`, the garbage collector's reachability walk: on the web a worklist instead of recursion down the
  object graph, as engine-ut2004 has it; CS_Intro's first collection overflowed the worker's stack, "RangeError:
  Maximum call stack size exceeded"). XMP: the same.
- WEB: wasm checks a call through a function pointer against the callee's signature, where x86 ignores a return value
  nobody reads. Engine's view of Golem (`Engine/Inc/Retail/GlmLib.h`) declared four virtuals `void` that Golem's own
  headers return `bool`: `IEntAgent::AgentUpdate`, `REntEntity::EntitySetOriginCoords`, `EntityLoadState`,
  `EntitySaveState` ("function signature mismatch" in `AParticleRadiator::ParticleTick` in the attract mode). Now
  `bool` as Golem's; the callers ignore the value, so the code is the same where it ran. Found by comparing every
  virtual both headers name (a script over the declarations; virtuals the two name differently are not covered).
  XMP: no (Golem is retail).
- WEB: `Source/SDLLaunch` (web arms, `#if defined(__EMSCRIPTEN__)`): the main loop yields once a frame
  (`ufront_wait_frame`, an `EM_ASYNC_JS`: the worker's OffscreenCanvas is presented and the browser's events and the
  page's console commands are dispatched between tasks) at the next display frame, at the frame cap's next due time
  (`[Engine.Engine] FrameRateCap`, logged as "ufront: client frame rate cap N fps"), from timers in a test run
  (`-TESTRUN`) or with `-TIMERFRAMES`; the listener is muted while the tab is hidden; `ue_exec_command` (the ABI's
  one export: the launcher's commands, then the engine's, then the first viewport's, output captured); the device
  replacement gives `GL4ESDrv.GL4ESRenderDevice` for an ini naming D3DDrv or OpenGLDrv, as on Android; the log file is
  flushed line by line (the page reads it while the game runs). Every native build: `-GL4ESRENDERER` (Android, web)
  or `-OPENGLRENDERER` (Linux) selects that device for the run ("-<SWITCH> selects render device <class>"), the
  frontend's renderer choice; `SDLLaunchCommands.cpp` (new): the frontend engines' console commands `WHEREAMI`,
  `TELEPORT <x> <y> <z> [<yaw> [<pitch>]]` (engine-ut2004's `UnCheats.cpp`, guarded for the local player of a
  standalone game or listen server) and `FPSLOG [<seconds>]` with `[Engine.GameEngine] FpsLogSeconds` (its
  `UnFpsLog.cpp`), in the launcher, so no package changes. XMP: the same.
- WEB: `Source/SDLLaunch/CMakeLists.txt` web arm: the bare loader `SDLLaunch.{js,wasm,data}` in
  `build-<preset>/Source/SDLLaunch/` with engine-ut2004's link (WasmFS with the page's JS backend, `-pthread
  -sPROXY_TO_PTHREAD`, the canvas transferred to the engine's thread, Asyncify, `FULL_ES2`, WebGL 1 and 2, memory
  growth from 256 MB, the retail game's 2 MB stack, the ABI's exports), `vendor/glue`'s shims as `--js-library`, the
  web inis preloaded as `/System/Default.ini` and `DefUser.ini`, the temporary vertex buffers raised to 16 MB (checked),
  and `meta.json` (`tools/web/emit-artifact-meta.mjs`: target `unreal2`, ABI version from `vendor/glue/ue_abi.h`,
  checksums, the fetched libraries from `cmake/ArtifactDeps.cmake`). `vendor/glue/` is the frontend's, written by its
  `packages/glue/bin/vendor-engine.mjs` (ABI 2, no optional module). XMP: the same with its target.
- WEB: `Engine/Config/web/` (`tools/dev/sync-web-ini.py`, `--check`): the native inis with the GL4ES render devices
  and `StartupFullscreen=False` (a browser grants fullscreen to a gesture only). XMP: its own set.
- WEB: GL4ESDrv on the web (`Source/GL4ESDrv`): gl4es resolves WebGL through `emscripten_webgl_get_proc_address` (the
  context is the viewport's, made on the worker by `SDL2Viewport.cpp`, not SDL's), runs its OpenGL ES 3 back end on
  WebGL 2, and `Present` is `emscripten_webgl_commit_frame` (explicit swap control). `SDL2Viewport.cpp`'s web context
  asks for antialiasing only when the render device's `NumAASamples` says so, 0 when the ini has no key (GL4ESDrv's
  compiled default; engine-ut2004's GL4ESDrv defaults to 4). OpenGLDrv names no GL library on the web (`GL_DLL`).
  Vertex colours take the S9 path (red and blue exchanged at upload): the main menu's "BACK" is gold. XMP: the same.
- WEB: ALAudio on the web (`Source/ALAudio`): openal-soft is in the program, so `FindProc` binds every entry point
  from the library's own `alGetProcAddress`/`alcGetProcAddress` (`Src/ALAudioWeb.cpp`, a file of its own: OpenAL's
  headers declare the names `ALAudioRetail.cpp` gives its pointers). U2Music's stream reaches it as natively. XMP: its
  ALAudio the same.
- WEB: `Core/Inc/FOutputDeviceFile.h`: on the web every log line also goes to stdout, which the page shows in its
  console (the frontend's milestones read either). XMP: the same.
- WEB: `Engine/Inc/UnLaunchTest.h`: natively `-TESTEXEC` takes `;` between its commands as well as `|` (the web
  launcher's engine options keep no `|`); the stock-ABI launcher's parse is unchanged. XMP: the same.
- WEB: `tools/web/` (engine-ut3's page tools): `page-assemble.sh` (the game's files staged as links in
  `<work>/web-assets/unreal2`, the frontend's manifests, bundles and app, the served root `serve-web-unreal2`),
  `page-serve.sh`, `page-boot.cjs` (a boot in headless Chromium on the GPU with scripted steps, for bring-up).

- WEB: the deleting destructor of Golem's entities, in Engine's view (`Engine/Inc/Retail/GlmLib.h` `REntEntity`):
  natively it is declared as the Itanium one, without an argument, and `ULegendMeshInstance::SetEntity`
  (`Src/Retail/UnLegendMesh.cpp`) deletes through `GLM_DELETE_ENTITY`, which passes the stock flags (1) under
  `U2_STOCK_ABI` only (the same tokens there). The call with a flag the callee does not take trapped on wasm at the
  first destroyed Golem mesh. XMP: no.
- WEB: Asyncify instruments only the frame yield's path (`-sASYNCIFY_ONLY`: the pthread's start through `dynCall_ii`,
  `_main_thread`, `__main_void` and `main`, into which the launcher's `MainLoop` is inlined): with every function
  that may make an indirect call instrumented, frames grew enough that U2Dialog's recursive import of a level's
  conversations (`ImportDialog` and `ADialogNode::Import`, m01a's) overflowed the browser thread's stack, and the
  wasm was a fifth larger. Ignoring indirect calls instead (`-sASYNCIFY_IGNORE_INDIRECT`) is not enough: the
  pthread's start is itself an indirect call (`dynCall_ii`), and the first yield's rewind trapped. `appSleep`
  (`Core/Src/UnUnix.cpp`, `__EMSCRIPTEN__ && U2_RETAIL`) blocks the engine's thread instead of yielding, and the
  launcher sets `SDL_HINT_EMSCRIPTEN_ASYNCIFY` off so that SDL's waits block too: nothing but the launcher's loop
  suspends. XMP: the same (engine-uc2's appSleep yields).
- WEB, the recovered Karma's (fixed in its generator): wasm checks every indirect call's signature, and the recovered
  C called through untyped function pointers (`code`, `int ()`, kd_compat.h). At 8690c34 `CxSmallSort::Delete`
  (`McdCommon/CxSmallSort.c`) called slot 0 of the table, `_ZN11CxSmallSortD1Ev (CxSmallSort*, int)`, with one
  argument and an `int` result expected, so the first `McdSpaceDestroy` (`KTermLevelKarma`, leaving CS_Intro)
  trapped; `McdBatchIntersectBucket` (`McdFrame/McdBatch.c`) called `McdInteractions.intersectFn` (`McdIntersectFn`,
  two arguments) with four, so a ragdoll's first collision test trapped (the m01a combat run, a Skaarj killed at tick
  1810). The generator's fix (metoolkit-karma-decomp 9e2d523) types every call through `code` by its callee's type,
  and the Karma project's gate runs them on wasm32. XMP: the same.
- WEB: SHOT reads the frame when the viewport's next frame is finished (`USDL2Viewport::Exec` keeps the request,
  `USDL2Viewport::Unlock` takes it, `SDL2Drv/Src/SDL2Viewport.cpp`): the engine's SHOT reads the back buffer at once,
  between frames, and a browser clears a WebGL drawing buffer once it has shown it, so the shot was black. Natively a
  shot is read as before. XMP: the same (engine-ut2004 defers its shots the same way).
- WEB: the program's name is `Unreal2` on the web (`SDLLaunch.cpp`): Emscripten names the program `this.program`, so
  the engine kept `this.ini` and `this.log`, which neither the frontend's target data (`System/Unreal2.ini`) nor the
  game's own files name. XMP: no.
- WEB, found and left: the fixed-tick run of TutA (1024x768, the native run tree's settings) ends on 9509 on the web
  and on 6876 natively (2340x1080: 8355 and 13159; native64 and the Android x86_64 build agree). The random-number
  traces of both (`-TESTRANDTRACE`, the web's with the callers' names from the call stack) hold the same 166,700
  draws in the same order, from the same callers, to tick 760; then the web plays a footstep (the movement sound
  `TextureHelperGeneric` plays from a Golem animation notification: a script `Rand` and two
  `Util.PerturbFloatPercent`) about six ticks before the native game does. Not the cause: the shots, the canvas's
  first size, the ini values of the native tree, the optimiser (-O2 and -O3), float-to-int conversions
  (`-mno-nontrapping-fptoint`, x86's result for an out-of-range value: still 9509). Left to find: the float
  computation that differs, a libm function (musl's against glibc's and bionic's) the likeliest. m01a, M08A2 and the
  m01a combat with a Golem ragdoll end on the native numbers. XMP: no.
- WEB: the launcher's `FLUSHCONFIG` (`SDLLaunchCommands.cpp`, the frontend engines' command) writes the inis out when
  the page asks, before it keeps them (a tab is closed, never shut down); and the launcher sets `[Engine.Engine]
  Language` again after the `-ini:` overrides (appInit reads it before them) and logs `Language: <ext>`, the line the
  frontend reads (every native build too). XMP: no.
- WEB: TutA's fixed-tick run parted from the native one (9509 against 6876) at a Golem walk cycle's start frame: a
  sequence that keeps step with a channel starts at that channel's Golem process frame, which follows the channel's
  ticker only when the pose is refreshed, once a tick and only when something needs it, else when the mesh is drawn.
  Natively three marines' meshes are drawn into their shadow bitmaps every tick; the page had 3 shadow bitmaps in its
  pool (the default inis' `[Engine.LevelInfo] ObjectPoolPrecacheList`, `NumObjects=3`), the native run tree the retail
  game's 16, so the marines got the fallback shadow and were not drawn. With 3 natively the native run is the page's,
  state for state. The page's engine options keep no parentheses or quotes, so it cannot be given the struct: the
  native reference runs of the frontend's determinism spec take the page's 3
  (`-ini:System:[Engine.LevelInfo]:ObjectPoolPrecacheList=(ObjectClass=Class'Engine.ShadowBitmapMaterial',NumObjects=3)`).
  XMP: no.

- WEB: the web log echoed every `appThrowf`, the caught ones too: a boot printed about 11,000 `[appThrowf] Failed to
  find object` lines, the UI's own lookups that the loader catches and the native build throws silently. Now only a
  throw nothing catches prints its line (the frontend's contract for the crash reason: `lib/appthrowf-test.js`). Each
  try block that can take an `appThrowf` in the files compiled with exceptions counts itself open while it runs
  (`APP_THROWF_CATCHER` on its opening brace: `UnObj.cpp` six, `UnLinker.cpp` two, `UnGame.cpp`'s map load,
  `USoundTable.cpp`, the GL draw guard), `APP_THROWF_ECHO` prints only when none is, and the linker's rethrow goes
  through `APP_THROWF_RETHROW`, which prints when no other handler is open (`Core/Inc/Core.h`; the macros are empty
  or the old statement elsewhere, so the stock-ABI objects are the same but their time stamps). XMP: the same.
- The launcher's commands (`WHEREAMI`, `TELEPORT`, `FPSLOG`, `FLUSHCONFIG`) answered only the page's
  `ue_exec_command` and the test run: a line typed on the game's console goes to the viewport (`Player->Exec`) and
  never reached them. SDL2Drv's viewport now asks the program first through `GSDL2ProgramExec` (`SDL2Drv.h`), which
  the launcher sets once the engine exists (`SDLLaunch.cpp` `ProgramExec`); `ucc-bin` sets none. Every native target
  and the web. XMP: the same.
- WEB: the file streaming thread read through the page's file layer beside the engine thread. Core's
  `FileStreamingThread` (`UnUnix.cpp`, the PC design) reads the Ogg chunks of streamed music and speech on its own
  pthread, and every pthread that touches WasmFS builds its file backend from the same bootstrap message, so both
  threads called the same read channel, which takes one call at a time (the frontend's `sync-channel.js`). Two reads
  at once could take each other's bytes or leave one waiting for an answer the other took: a cut-scene's music
  starting while the engine read a file over the network made `Cutscene.ui` parse without its sections ("UI Class not
  found: CutsceneText", every run once the title music was on the device ahead of its cut-scene), and a thread left
  waiting is a load that never ends. The web runs no streaming thread now: ALAudio's `Update` reads the requested
  chunks on the engine thread (`appServiceFileStreams`) and `FFileStream::Destroy` closes the streams itself
  (`FILE_STREAM_WAIT_THREAD`, `Core/Inc/Core.h`; the stock-ABI build keeps its wait loop, the same tokens), as
  engine-ut2004 pumps its stream manager from its audio `Update`. XMP: the same.

- The default inis start the options menus at their highest where the retail file has less
  (`Engine/Config/Default.ini`, and the Android and web sets made from it): 16 shadow bitmaps in `[Engine.LevelInfo]
  ObjectPoolPrecacheList` (Max Visible Shadows), `[SDL2Drv.SDL2Client]` `ShadowResolution=512`,
  `ShadowCullDistance=4096`, `ShadowTraceDistance=2048`, `LightSourceShadows=True`, and `[U2.U2GameInfo]`
  `RagdollDetailLevel=3`, `MaxRagdollDeaths=5`. The page's game has the native reference tree's pool of 16 now, so the
  frontend's determinism spec runs both with it, with no pool switch: TutA ends on 6876, the stock's, and m01a, M08A2
  and the combat run keep their numbers. XMP: no.
- XMP for the web, the engine side: the `wasm` preset builds and links XMP (its default `U2_GAME`) once XMP's
  code takes what the web needs: `appSleep` blocks on the engine's pthread for both games (the `emscripten_sleep`
  form was engine-uc2's single-thread design, which this link's Asyncify does not instrument); XMP's ALAudio binds
  OpenAL through `ALAudioWebProcAddress` and reads its streams' chunks in `Update` (`appServiceFileStreams`: the
  web runs no file streaming thread), as the retail ALAudio does; clang's "extra qualification on member" in
  `AUtil.h` and `UnStatGraph.h` (GCC's `-fpermissive` let them through); `meta.json` names the frontend target
  (`--target`: `xmp` for XMP). XMP reads no `Default.ini`/`DefUser.ini` (the Community Edition ships `U2XMP.ini`
  and `User.ini` themselves, and a player's changes go to `MyU2XMP.ini`/`MyUser.ini`), so its page serves the
  game's own inis. XMP: yes; retail: the window position change only (now also XMP's).
- XMP's default inis: `Engine/Config/xmp/` holds the Community Edition's `U2XMP.ini` and `User.ini` as
  `Default.ini` and `DefUser.ini` with the native devices (the README lists the differences), and the Android and
  web sets generated from them (`sync-android-ini.py`/`sync-web-ini.py --game xmp`; XMP's ini names one render
  device). XMP's `appInit` makes a missing `U2XMP.ini` from `Default.ini` and a missing `User.ini` from
  `DefUser.ini` (a Community Edition install always has its own; the web's game folder has neither), so the web
  link preloads `xmp/web/` for XMP and its page can leave the game folder's inis out, as Unreal II's does. Check,
  native64: a run tree with only `Default.ini` and `DefUser.ini` starts on OpenGL and its new `U2XMP.ini` is
  `Default.ini`. XMP: yes; retail: no change.
- XMP in the browser: `tools/web/page-assemble.sh` takes `U2_TARGET=xmp` (the frontend's new target `xmp`): it
  stages the Community Edition's game folder with the bot package over it as links, and a `System/Packages.md5`
  (the packages' checksums XMP's `UGameEngine::Init` stops without, which CE's installer writes) made by a native
  `ucc-bin mastermd5` over the staged packages. XMP's web `Default.ini` answers the first start's question about
  updating the master server list (`[Intro.MegaMonkey] RunOnce=True`: a browser cannot reach them;
  `sync-web-ini.py`'s `ADDITIONS`). Check: the page boots in headless Chromium on the GPU (`page-boot.cjs`),
  travels to `XMP-GardenBotsB3` with the bot game and shows the deployment screen with the HUD. XMP: yes;
  retail: no change (its page and inis are the same).
- XMP online between browsers: engine-ut2004's `Source/WebRTCDrv` (the driver, the connection, the discovery
  rows), built for XMP's web build only (`build.py` `NATIVE`, root `CMakeLists.txt`). What XMP's engine needed of it:
  the peer prefix `xmp` (the frontend target's `network.peerPrefix`); XMP's `[IpDrv.TcpNetDriver]` values for the
  config properties an ini leaves at zero (`MaxClientRate` 20000); a server row without UT2004's `Flags` and
  `SkillLevel`; no `emscripten_sleep` in `TickDispatch` (this link's Asyncify instruments only the frame yield's path,
  and the WebRTC handshake runs on the page's main thread, its packets reaching the engine's thread through shared
  rings); `GUfrontLog` as Core's global, engine-ut2004's (`appInit` reads `-UFRONTLOG`), which OpenGLDrv's and the
  HUD's own readers of the switch now use; `GEngineForExec` exported from `SDLLaunch.cpp` for the listen server's
  status. The web `Default.ini` names the driver with its section (`sync-web-ini.py`, whose `ADDITIONS` now take
  several keys of one section), and the launcher switches an ini's `IpDrv.TcpNetDriver` to it
  (`ReplaceNetworkDevice`). `Browse` takes `<room>_<slug>?connect` as a network URL with that host, and `OPEN` sends
  such a URL as an absolute travel (engine-ut2004's). `MasterServerUplink`'s `Reconnect` does nothing on the web: its
  link casts the level's driver to `UTcpNetDriver` (a listen server stopped on `check(NetDriver)`). Two teardown
  gaps, found with the frontend's net spec: XMP's `?disconnect` (and `?closed`, `?failed`) returns to Entry and keeps
  the level it left until a garbage collection, with its net driver, whose pipe stayed open and whose session kept
  reconnecting to the host; on the web the level's driver is now deleted once the viewports have their actors in
  Entry, as LoadMap's `ExitLevel` does. And a guest the host's game drops (it left, timed out, was kicked) kept its
  pipe on the host; `UWebRTCConnection::Destroy` now closes it (engine-ut3's `CleanUp`). Check: the frontend's
  `xmp-wasm-net.spec.js` (a listen host on XMP-Garden and a guest from its invite on two pages: the guest is welcomed
  with the host's level, the host's game lets it in, both run on; `disconnect` takes the guest's driver with the level
  and the host closes its pipe) and the invite join's happy path. XMP: yes; retail: no change (no net driver on its
  web build).
- XMP's server browser on the web: the menus' Online tab (`U2.BrowserMonkey`, a `MasterServerClient`) asks the
  master server for a list and pings each server over UDP, the LAN tab (`U2.NetMonkey`, a `LANQueryClient`)
  broadcasts; a browser does neither. `MasterServerClient.cpp` (web, XMP): the query starts the glue's discovery of
  this browser's room and gives its rows as the master server's list (`OnReceivedServer`, then `OnQueryFinished`), the
  broadcast gives them as LAN replies, and a ping to a row's address is answered from the row after the row's own ping
  time (a rules query with the address rule the stock reply adds, a players query with none). The rows carry the
  listen-server flag above `MaxPlayers`' low byte, where XMP's master server puts the server flags. engine-ut2004's
  hooks are the model (its Internet tab and LAN broadcast); XMP's delegates name the query a reply answers. Opening
  PLAY ONLINE stopped the game on the web before any of this: the browser's query client binds a UDP link, and
  `FUdpLink::BindPort` ends in `appErrorf` when `setsockopt` fails, as it does with no BSD sockets. On the web a UDP
  link now has no socket: it binds nothing, sends and receives nothing (`InternetLink.cpp`, engine-ut2004's). Check: the
  frontend's `server-browser-join` (a guest at the title screen opens PLAY ONLINE with the pointer; the Online tab lists
  the host with its map, ping and players, read by OCR; a double click on the row joins it and the host lets it in) and
  the touch tests' menu tap (a tap on PLAY ONLINE opens the browser). XMP: yes; retail: no change.
- XMP's fixed-tick runs on the web drew another sequence of random numbers than the native 64-bit build's from the
  first particle: `VRand() * InitialSpeed.GetRand()` (UParticleTemplate::InitParticle) has no order of its own, and
  where x86-64 clang (FVector returned in registers) draws the speed first, as the stock code does, wasm32 clang (an
  sret return) draws the direction first, whose loop draws a varying number of numbers. XMP's branch now draws the
  speed first in two steps, as the retail branch did already, and the triangle templates' two-step form is both games'
  (it was the retail branch's). The web's `-TESTRANDTRACE` writes the scripts' notes and a line per number (wasm has
  no return address to name), which `tools/test/randtrace.py` compares with a native trace. Check: the frontend's
  `xmp-wasm-determinism.spec.js` (XMP-Garden, 1800 ticks: the native run's number, 12854, and its four checkpoints).
  Open: the bot game (XMP-GardenBotsB3 with XMPBots' game) parts at tick 1901, where a bot picks another path on the
  web (its own state and its pawn's identical at tick 1900). XMP: yes; retail: no change.
- On the entry above: the native 64-bit build is GCC's (the preset's `cc`), not clang's. GCC draws the speed first, as
  the stock MSVC code does; clang, the web's and the Android NDK's, draws the direction first, on every target. The bot
  game's split at tick 1901 (a bot's latent MoveToward ends there natively, `Roaming` to `RestFormation`, and goes on
  on the web, the bot turning back to its path node) may be another difference between the two compilers (an order of
  evaluation, or undefined behaviour) rather than wasm's: a clang build of the native preset would show it natively. A
  scripted drive of Garden's Raptor (Karma) ends on the native number in the browser (the frontend's determinism spec).
- XMP's default inis start at the options' highest: `[OpenGLDrv.OpenGLRenderDevice]` `LevelOfAnisotropy=16` and
  `DetailTexMipBias=0` (the Community Edition's 1 and 0.8, which the web's and Android's GL4ES device took over too,
  having no section of its own: the page logged anisotropy 1), `[Engine.LevelInfo] PhysicsDetailLevel=PDL_High`,
  `[ALAudio.ALAudioSubsystem] UseEAX=True`, and the options menu's master detail at its top preset
  (`[UI.CodeMonkey] MasterDetail=6`, the settings the inis already had). XMP-Garden's fixed-tick run ends on the same
  number with `PDL_High`. XMP: yes; retail: no.
- WEB: the page is WebGL 2 only (engine-u2's change on this branch). The viewport asks for WebGL 2 and nothing else,
  GL4ESDrv always runs gl4es's OpenGL ES 3 back end (`LIBGL_ES=3`), and the link has no WebGL 1 path
  (`-sMIN_WEBGL_VERSION=2`); `[SDL2Drv.SDL2Client] WebGLVersion` and `-WEBGL=` are gone (a saved `MyU2XMP.ini` or
  `Unreal2.ini` may still hold `WebGLVersion=1`, read by nothing). Without WebGL 2 the viewport logs `Could not create
  WebGL 2 context on the worker` and no render device starts. Native GL and GLES contexts are unchanged. XMP: yes;
  retail: yes.
- WEB: async shader compilation as a setting, off by default (engine-u2's). gl4es's `LIBGL_ASYNCPROGRAMS` (our fork's
  `ufront`) builds a new fixed-function program in the background and skips the draws that need it until it is
  built (a fence after the link: WebGL 2). `GL4ESDrv.cpp` reads `[GL4ESDrv.GL4ESRenderDevice] AsyncShaders` (False
  when absent; no shipped ini names it) at its start, sets `LIBGL_ASYNCPROGRAMS` from it and logs
  `GL4ESDrv: async shader compilation on` or `off`; the launcher's Advanced "Async shader compilation" (ufront target
  data `asyncShaders`) seeds the key. Off by default: with it on, a lit weapon's draws are skipped while the programs
  of its new light sets build (it blinks). XMP: yes; retail: yes.
- WEB: ALAudio's function table (`ALAudio/Inc/ALFuncs.h`, Epic's, from OpenAL 1.0) declared `alcCloseDevice` `void`;
  OpenAL Soft's, OpenAL 1.1's, returns `ALCboolean`. The call through the pointer trapped ("function signature
  mismatch") in `UALAudioSubsystem::Destroy` when the player quit and the engine's shutdown reached the audio
  subsystem before the page left, and in `ShutdownAfterError` on an engine error, where the trap took the place of the
  error itself (`debug crash` showed it). Now `ALboolean`; the callers ignore the value. XMP: yes; retail: yes.

## Validation: how each target was checked

- S0 (GCC hygiene), 2026-11-25. Census: `g++ -fsyntax-only -m32` of every retail source set as build.py lists it
  (STUDY.md appendix script, plus `-ftemplate-depth=8192`; it also counts "fatal error:", which the appendix's regex
  misses): Core, Engine, Fire, Legend, ParticleSystems, UI, U2, U2AI, U2Dialog, feast 0 errors, except
  `Engine/Src/Retail/UnMusicScript.cpp` (DirectMusic, `windows.h`), left to the music work. Wine build: built before
  and after (`build.py --retail`, all 12 targets link); 293 of 296 objects byte-identical, `UnMisc.cpp`/`UnCamera.cpp`
  differ only by `__TIME__`, `KarmaSupport.cpp` by the declared-virtual call (`EntitySetChannelProcess` gets
  `Which!=0` as its bool) and a `check()` text; every DLL/EXE but Engine.dll identical apart from the clock; Engine.dll's
  code addresses unchanged (only .rdata shifts after the shorter `check()` text). `exports.py` of every DLL against the
  stock one, `--vtables` and `--layout` of every package: unchanged.
- S4c (OpenGLDrv on the retail interface), 2026-11-25. Compile only, no game run: the six OpenGLDrv sources with the
  census flags (`g++ -m32`, `U2_RETAIL=1`, no `U2_STOCK_ABI`): 76 errors before, 0 after; again with the CMake
  `native` build's own compile commands (`build-native/compile_commands.json`, -O2, objects written outside the tree):
  0 errors; no symbol of the driver referenced and undefined across its objects (`nm`). The shared `Retail/GlmLib.h`
  edit: `UnActor.cpp` and `Retail/UnLegendMeshRender.cpp` syntax-checked with GCC (native) and with the wine build's
  clang/MSVC-ABI flags: 0 errors (the wine build itself not rebuilt by S4c). The picture check (Golem characters
  in the game) waits for the client link: what to look at is in `analysis/native-work/S4c-STATE.md`.
- S2 (Golem portable, 32 bits), 2026-11-25. Native: `g++ -m32 -fsyntax-only` of the native Golem set, 0 errors also
  without `-fpermissive`; `Source/GlmLib/test` (glmdump, FEAST, portable Karma) links and runs; native against wine
  glmdump: see "Golem (GlmLib) and FEAST". Wine build (`build.py --retail GlmLib GlmLibSA Engine`, before = HEAD):
  every GlmLib/GlmLibSA object byte-identical (the two new files compile to empty objects there), both DLLs identical
  but the clock; Engine: every object identical to the baseline's but `UnCamera.cpp` (clock), and the Golem users
  (`UnLegendMesh*.cpp`, `KScript.cpp`, `KarmaSupport.cpp`, `UnPhysicRetail.cpp`, `UnActor.cpp`) plus controls
  compiled from HEAD's sources (`-fno-file-reproducible -fmacro-prefix-map` so that `__FILE__` texts agree)
  byte-identical, which covers S4c's `Retail/GlmLib.h` edit too; `Engine.dll` differs only in 67 bytes from the
  clock text's literal; Engine.dll's 79 imports from GlmLib.dll the same names. `exports.py` GlmLibSA against the
  stock GlmLib.dll: 2838, 0 missing (18 extra, as before); `checkhooks.py` of the hybrid: 1971 hooks, 0 wrong;
  `--namespace GLM --vtables GlmLib.h` (GlmLib and GlmLibSA: 102 as the stock, 3 differ, the window classes) and
  Engine's view (`--namespace GLM --vtables Engine.h <stock GlmLib.dll> Fire`: 8 as the stock, 6 differ) print
  the same text as from HEAD's sources.
- S1 (CMake for the retail game), 2026-11-25. `cmake --preset native`, `native64` and `native-sse` configure with
  the network cut off (`unshare -rn`), every fetched library from `/home/ion/WorkUnreal2/deps`. `make -k all` of
  `native`: every package compiles at 32 bits (Feast, GlmLib, Core, Engine, Fire, IpDrv, UWeb, Legend,
  ParticleSystems, UI, U2, U2AI, U2Dialog, u2music, SDL2Drv, OpenGLDrv, ALAudio, SDL2, OpenAL Soft, the recovered
  Karma), and `unreal2-bin` and `ucc-bin` link (ELF i386; no undefined symbol; `GLoaded<Package>` of every package
  exported; `libopenal.so`/`.so.1` beside them), with the other workers' Golem and drivers as of 16:20. gl4es is
  not built (out of `all`). build.py's lists: every package's list from HEAD's build.py and the new one identical in
  both modes but IpDrv's retail list (not built by the wine build). Wine build (`build.py --retail ... UCC Launch
  GlmLibSA` into `build-retail-s1`, all 12 link) against S0's `build-retail`: UI.dll and U2Dialog.dll (DataType.h,
  ImportDialog.cpp) and every other image identical but the clock; Engine.dll differs only in UnCamera.cpp's
  `__TIME__`/`__DATE__` literals changing places (25 bytes); `exports.py --list` of every DLL/EXE: the same text as
  S0's `build-retail/exports.txt`.
- S5c (Golem at 64 bits), 2026-11-25. `Source/GlmLib/test` built four ways with GCC 15 (own build folders):
  native32 (x87), native-sse (32-bit, SSE math), native64, native64 under AddressSanitizer and UBSan (`-fsanitize=
  address,undefined`, no vptr). glmdump of the 718 blueprints: native32 before and after the change: all 8337 lines
  equal; native64 = native-sse, all 8337 lines, and `glmdump -v -r` (every point and normal of every evaluation,
  %.9g, and a random draw after each blueprint) byte-identical; native64 against native32: 8317 equal, 14 within one
  unit, 6 differ, all the Point Plumper lines (x87 against SSE: native-sse differs from native32 the same way);
  native32 against the wine build of S2: as S2 (8320, 8, 9). No "Unable to locate", no load warning; the data's own
  "Could not locate bone Dummy23" 16 times in every build. Under the sanitizers: before the fixes a heap over-read in
  FEAST's parser generation (at start-up) and misaligned packed-rotation loads; after them the run is clean (nothing
  on stderr) and its output equals native64's. Before the 64-bit fixes native64 crashed in the entity's property
  list (`FromLink`) and in the skin's frame -1. FEAST's own test (`analysis/feast-work/test/run.sh`, run on a copy
  with `FEAST_SRC` the worktree): every group of ours32 and ours64 the same as the stock library.
  Wine build (`build.py --retail --out build-retail-s5c GlmLib GlmLibSA Engine`, all three link; before =
  `build-retail-s5c-before`, HEAD's Golem): the 48 GlmLib, 48 GlmLibSA and 3 FEAST objects byte-identical but the
  COFF time stamp, both DLLs but the PE time stamp; `exports.py` GlmLibSA against the stock GlmLib.dll: 2838, 0
  missing (18 extra, as before); `checkhooks.py` (on the worktree's sources): 1971 hooks, 0 wrong; `--namespace GLM
  --vtables GlmLib.h` of GlmLib and GlmLibSA: the same text as S2's (102 as the stock, 3 differ, the window
  classes). The engine's view of Golem (`Retail/GlmLib.h`, the 10 declarations): Engine rebuilt, its 107 objects
  identical but the COFF time stamp and `UnCamera.cpp`'s `__TIME__`; natively `UnLegendMesh*.cpp` and `KScript.cpp`
  compile at 32 bits (`build-native`'s commands, `-fsyntax-only`) and at 64 bits stop only on Core's known LP64
  casts (`UnMem.h`, `UnTemplate.h`). The main CMake build's Golem (`cmake --preset native64`, target `GlmLib`): 40
  objects, 0 errors, no truncation warning.
- S3 (headless engine, 32 bits), 2026-11-25. Native `ucc-bin` (`build-native-s3`, preset `native`) in a run tree of the
  retail game (`tools/dev/mkrun-u2.sh`, `run/u2-native-s3`). `ucc-bin verifyclasses`: every game package loads (Engine,
  Fire, IpDrv, UWeb, Legend, ParticleSystems, UI, U2, Golem, U2Dialog, U2AI, U2AIOld, U2Weapons, U2Pawns, U2Vehicles,
  U2Decorations, Environment); 3138 checks of the generated headers' classes (261 sizes, 2171 member offsets, 706
  bitfields), 0 mismatches; 408 native classes, 2 without C++ (`Legend.StreakRI`, `Legend.MaxDecalsRI`, for which the
  stock Legend.dll exports no `autoclass` either). DWARF cross-check (`verifyclasses DUMP=`, `tools/dev/dwarf-layouts.py`,
  `tools/dev/layout-check.py`): 406 classes, 77 script structs, 96 event parameter structs, 3892 properties; before the
  other worker's `GCC_PACK(4)` on first members (`tools/msvcabi/retail-gccpack.py`) 273 mismatches, all a narrow first
  member in the base class's tail bytes; after it 1: `Core.Object.Alignment` is 4 bytes in script and `FAlignment` 2 in
  C++, as in the stock DLLs (MSVC gives 2 too). `ucc-bin layoutdump` of the same packages and Core against
  `analysis/layout/layout-retail.txt`: every script class and struct the same; what differs is C++-only classes and
  C++-registered properties, each explained under "Core" and "IpDrv" (bool masks, ULinker, member-function pointers,
  ANSI buffers, XMP's TcpNetDriver), the Windows classes (WinDrv, Window) against SDL2Drv, and the Editor package, not
  loaded (`Editor.u` imports the C++-only `Editor.TransBuffer`; without the Editor's C++ a NULL class crashes
  `UObjectProperty::Link`). `ucc-bin u2sdump` = `analysis/u2ai/u2s-ours.txt` = `u2s-stock.txt` byte for byte (1027
  scripts, 31118 commands; after the stricmp and appStrcpy fixes). `ucc-bin nativedump` against the stock dump
  (`analysis/layout/natives-retail.txt` named from `retail/System`'s exports with `tools/re/natives.py --compare`): 4096
  numbers, 3 differ: 67-69, the delegate tokens our Core has in both builds. FEAST: `analysis/feast-work/test/run.sh`
  with `FEAST_SRC=<wt-native>`: every group of ours32 and ours64 the same as the stock library. Wine build:
  `build.py --retail --out build-retail-s3 Core ParticleSystems UCC` links; `exports.py --list` of Core.dll,
  ParticleSystems.dll, UCC.exe the same text as S1's `build-retail-s1`; every object of the three (45) compiled again
  from copies with S3's edits undone (`-fno-file-reproducible -fmacro-prefix-map`): identical but the COFF time stamp
  and UnMisc.cpp's `__TIME__`.
- S3b (the level export natively), 2026-11-25. `ucc-bin batchexport ..\Maps\<Map>.un2 level t3d` with the native
  Editor subset, all 47 retail maps (`tools/test/maps-export-native.sh u2-native-s3`) against the stock game's exports
  (`run/stock/export-<Map>`, `tools/test/t3d-compare.py`): Entry byte for byte; every other map the same but for the C
  runtime's float printing (Core "not done"): 2,838,174 lines identical, 29,664 differ only in it (a NaN spelled
  `-1.#IND00`/`-nan`, padded with zeros or spaces; a halfway value rounded up or to even), 0 other differences. Run
  again after the last Core and Editor edits: `verifyclasses` 0 mismatches, `u2sdump` = stock, `nativedump` 3 (the
  delegate tokens), TutA as above; `layoutdump` with the Editor: Editor's script classes the same (40), its 21 C++-only
  classes not built, `Editor.TransBuffer` 80 bytes natively against the stock 84 (XMP's `UTransBuffer`). Wine build
  after `UnObj.cpp`: Core links, `exports.py --list` as S1's, `UnObj.cpp.obj` identical to the before-copy but the
  time stamp.
- S4 check (the first native run of the game, 32 bits), 2026-11-25. `cmake --preset native -B build-native-s4`, target
  `SDLLaunch` (`unreal2-bin`); run tree `tools/dev/mkrun-u2.sh build-native-s4 native-s4`; Xvfb 1024x768, Mesa
  llvmpipe (OpenGL 4.5 compatibility profile: every extension OpenGLDrv asks for is there; no multisample visual,
  so no antialiasing, which the run turns off anyway). The first run stopped four times, each fixed above: loading
  CS_Intro (`AFluidSurfaceInfo::Init`: GCC tail padding), starting the UI console (FEAST instances shared by UI and
  U2Dialog), leaving CS_Intro (the recovered Karma's McdSpace double free), and the TutA cutscene drew its characters
  in the letterbox's lower band (the viewport flip after a shadow). Then `tools/test/scenario.py run/native-s4/System
  unreal2-bin <out> tools/test/scenarios/u2-goals.scn -- -windowed -nosound -FLUSHLOG
  -ini:System:[SDL2Drv.SDL2Client]:WindowedOffsetX=4 -ini:System:[SDL2Drv.SDL2Client]:WindowedOffsetY=22` against
  `run/stock/goals-ref` (`tools/test/goals-compare.py`, limit 8 %): goal1 1.74 %, goal2 1.73 % and 1.81 %, goal3
  4.93 %, goal4 6.12 % and 6.31 %, goal5 6.05 % and 12.38 % (the picture after the scripted movement: accepted, the
  view moved 21.5 % against the reference's 21.1 %); no "Critical" in the log. The window offset puts the picture
  where wine's frame puts the stock one (best alignment of goal2's menu with the reference: 4,22); without it the
  same build gives goal1 1.27, goal2 2.90 and 3.20, goal3 7.49, goal4 14.0 and 13.8, goal5 13.5 and 13.6 % (and
  before the Golem material fix the characters were lit by a stale emission). The menu cursor follows the mouse as
  the stock one does (both clicks of the scenario hit New Game and the difficulty). The music: "Initializing
  DirectMusic (U2Music)", "Loading DirectMusic Script: Intro.Script1" in the attract mode, shut down for CS_Titles, as
  the stock log. Speed on llvmpipe with the machine loaded: 4 to 9 ticks a second in TutA's cutscene
  (`-LOGTICKRATE`), above the 2.5 under which the level's time would fall behind.
  TutA in the test run (`TutA.un2 -TESTRUN -TESTSHOTS=150,450,900,1800 -TESTEXIT=1805`, pictures by the game's own
  `shot`) against the stock game's under wine (`tools/test/map-ab.sh`'s stock arm, `run/maps-ab/TutA/stock`, copied
  to `run/native-s4-out/tuta-stock-ref`): 5 s 0.67 %, 15 s 0.96 %, 30 s 1.09 %, 60 s 2.32 %. What differs: the Golem
  characters are darker natively (faces about 0.7 of the stock brightness), static meshes are a little cooler (red
  0.83, blue 1.23 of the stock in the consoles), light-mapped BSP is the same; the animation pose differs slightly
  (the exit's random number: stock 9509, native 6876, so the random draws parted somewhere: Golem's generator now
  draws from the engine's, the stock one from MSVCR70's, and GCC's x87 code rounds differently from Visual C++'s).
  Wine build: every object the shared edits touch, compiled from copies before and after them with
  `-fno-file-reproducible -fmacro-prefix-map` (KarmaSupport.cpp, KUtils.cpp, UnFluidSurface.cpp, UnActor.cpp,
  UnLegendMesh.cpp, UnLegendMeshRender.cpp, ActionEvents.cpp, UIComponents.cpp, DialogCondition.cpp, U2AI.cpp,
  UnForces.cpp): identical but the COFF time stamp.
- S7 (repository layout, the Android project), 2026-11-25. Docs: every repository path the new docs name exists (a
  script over their backticked paths; the rest are work-folder, device or game-folder paths);
  `tools/dev/sync-android-ini.py --check` passes. Android, NDK r28c, no emulator run: (1) x86_64 straight from the tree (CMake
  with the NDK toolchain, `ninja -k 0`, `-ferror-limit=0`): every error is one of the 32 pointer-to-integer
  truncation sites listed under "64-bit" (Golem compiled). (2) A measurement copy of the tree (outside the
  repository's files, `build-android-s7-measure/`) with those 32 sites cast through `PTRINT` and Engine's five
  Golem declarations given Golem's 32-bit type at LP64: `./gradlew :app:assembleRelease -PabiOnly=x86_64`, then all
  three ABIs, BUILD SUCCESSFUL (17 MB, signed with the ports' key); `libUnreal2.so` of each ABI exports `SDL_main`
  (`llvm-nm -D`); the APK holds `assets/system/Default.ini`/`DefUser.ini`. arm64-v8a with `UE_ANDROID_ARM64_NOSIMD`:
  `llvm-objdump -d` of every `.so` in the APK (libUnreal2, libSDL2, libopenal, libc++_shared, the bridge) finds 0
  AdvSIMD scalar float-to-integer conversions (`fcvt[zmnpa][su] [sd]N, [sd]N`) and 0 vector ones (libUnreal2.so has
  1,487 general-register conversions, so the search sees the code); 43 integer vector instructions remain, all in the
  NDK's prebuilt compiler-rt (`__init_cpu_features_constructor`, `__addtf3`) and libunwind. The measurement found the
  NEON includes of astc-encoder and pffft, the ARM `va_list` in UnLegendMeshRender.cpp and bionic's `socklen_t`, all
  fixed in the tree (above). (3) The tree itself, `./gradlew :app:assembleRelease -PabiOnly=armeabi-v7a`: BUILD
  SUCCESSFUL (5.8 MB, signed with the ports' key, `SDL_main` exported, the Android inis in its assets; two earlier
  runs stopped on other workers' files caught mid-edit). Wine build (`build.py --retail --files`, copies before and after S7's hunks with
  `-fno-file-reproducible -fmacro-prefix-map`): Core `UnCorSc.cpp`, `UnObj.cpp`, `FTimerManager.cpp`, `UnAnsi.cpp`,
  Engine `AUtil.cpp`, `UnActor.cpp`, `UnLegendMesh.cpp`, `UnLegendMeshRender.cpp` identical but the COFF time stamp
  (`IpDrv` and `FOutputDeviceFile.h`'s Android part are not in the stock-ABI build).
  Later the same day, after the BGRA vertex colours and `GL_NORMALIZE`: TutA test run 0.82 / 0.75 / 0.97 / 2.26 %,
  the static meshes now the stock's colour (consoles 0.98 of the stock in red, green and blue; before: 0.83, 1.01,
  1.23); the Golem characters still about 0.65-0.7 of the stock brightness (cause not found: every Golem batch of
  TutA takes the Unreal-material path, `...Final` FinalBlend/Shader skins, lit with lighting on, ambient 17 or 50,
  no 2x; the light-map BSP around them is the same). A second five-goals run made while the machine was loaded
  (load 38 on 14 cores: TutA ran below 2.5 ticks a second for 61 of 119 seconds, so the cutscene fell behind the
  clock) failed goal3/goal4 (11.2, 18.3, 16.1 %; goal1 1.23, goal2 1.74/1.81, goal5 6.01/12.10 accepted): the
  scenario's fixed waits need the game to keep up with real time, which software GL on a busy machine does not
  always do. Wine build after all the edits: `build.py --retail --out build-retail-s4 Engine UI U2Dialog U2AI
  ParticleSystems Fire Legend U2` links; `exports.py` of each DLL against `retail/System` gives the same counts as S1's
  `build-retail-s1`.
  With sound (the same scenario without `-nosound`; OpenAL Soft's null backend under scenario.py), on the final build:
  goal1 1.06 %, goal2 1.74 and 1.80 %, goal3 5.93 %, goal4 6.05 and 6.58 %, goal5 6.07 and 12.18 % (accepted), all
  under the limit; no "Critical"; "ALAudio: subsystem initialized", "ALAudio: music stream at 44100 Hz" (U2Music's
  Intro.Script1 through ALAudio's stream), four "audio buffer underrun" lines (the stream is refilled on the game
  thread, which runs at 3-9 ticks a second on llvmpipe and stops while a level loads).
- BRIGHT (Golem brightness; the random numbers against the stock), 2026-11-25. Build `build-native-bright` (preset
  `native`), run trees `run/native-bright*` (`tools/dev/mkrun-u2.sh`), Xvfb, `TutA.un2 -TESTRUN
  -TESTSHOTS=150,450,900,1800 -TESTEXIT=1805`, against the stock game's run of the same (`run/native-s4-out/
  tuta-stock-ref`). Brightness, measured on the characters: in the 60 s picture (the cutscene's Sector Commander and
  Dalton) the skin pixels of each face, the native picture aligned to the stock one by correlation, mean luminance
  native/stock: before 0.600 and 0.735; with the spot lights and `GL_NORMALIZE` 0.662 and 0.719; with the attenuation's
  factor 4 1.013 and 0.997 (red, green, blue 1.004/1.018/1.032 and 0.998/0.997/1.000). Before, the ratio fell from
  0.87 on the faces' shadowed pixels to 0.62 on the lit ones: the ambient was right and the dynamic light half.
  `-GLGOLEMDEBUG` at the shot: both characters take the Unreal-material path (one-stage and five-stage `...Final`
  skins, MODULATE x1 under lighting without 2x), lit by up to four point lights (one within 100 units) and three spot
  lights that point down past them, with ambient 17 and 50. `goals-compare.py` of the four pictures: 0.63, 0.73, 0.97, 2.09 %
  (before 0.82, 0.75, 0.97, 2.26 %; the 5 s picture is the sea, whose texture moves by real time). What is left in the 15 and 30 s pictures are dashed lines along every edge: the
  whole stock picture sits a fraction of a pixel off (Direct3D's pixel centres, which wined3d keeps), a renderer
  matter, not the simulation.
- S5b/S5d (pointers in integers at 64 bits; Karma at LP64), 2026-11-25. Builds of the worktree at 19:00 with GCC 15:
  `cmake --preset native64 -B build-native64-s5b` and `--preset native -B build-native-s5b`, `make -k -j4`: both link
  `unreal2-bin` and `ucc-bin` (S5a's Core work in progress at the time). Engine's view of Golem: a probe printing
  `sizeof`/`offsetof` of every Golem member the engine uses (37 values: the classes it allocates, derives from or reads
  into, `CEntVertexEval`, `CGemRefString`, the tree links, the workspace's clock, the ragdoll's setup and impulses), from
  Golem's own headers and from `Retail/GlmLib.h`, compiled at -m32 and -m64: before, every value equal at 32 bits and 30
  different at 64; after (43 values), all equal at both but the two the engine now asks Golem for (the blueprint's
  factory and the model's attributes). Wine build: `tools/msvcabi/build.py --retail` of Core Engine Fire Legend ParticleSystems UI U2 U2AI
  U2Dialog UCC Launch GlmLib GlmLibSA from two copies of the worktree taken at one moment, one with these edits undone,
  both with `-fno-file-reproducible -fmacro-prefix-map` (and `SOURCE_DATE_EPOCH` for `UnCamera.cpp`'s `__TIME__`): all
  13 images link; the 346 objects both have are identical; the one new object (`Retail/UnPointerWords.cpp`) is empty
  there; every image is identical, or identical but for its PE time stamp and `__TIME__` strings; `exports.py` of each
  DLL against `retail/System` prints the same report from both (the later `UnGame.cpp` and `UnIn.cpp` edits compiled
  into the same comparison: Engine.dll still identical). The first native ragdoll (m01a in the test run,
  `-ini:User:[Engine.PlayerController]:bCheatsEnabled=True`, `Summon U2Pawns.U2SkaarjLight`, `SetHealth 1`,
  `Damage 10`, `Where` every 10 ticks): native32 faults in the recovered Karma's `MdtUpdatePartitions` (Karma, S5d
  check). A measurement build only (not the product; scratch): the same `unreal2-bin` relinked with that one line of
  `MdtPartition.c` as Ghidra's dump has it: the Skaarj's ragdoll falls about 45 units down the slope and comes to rest
  (the level's triangle-list model, the engine's contact callbacks and Golem's joints in one world), no fault.
  Cast census (`tools/dev/cast-census.py`, syntax-only over `build-native64-s5b`'s compile commands, every engine source
  under `Source/`): before these edits GCC reported pointer-width casts on 50 source lines (4 in Core's headers, S5a's;
  46 in Engine, ParticleSystems and UI; the drivers could not be checked yet); after them and S5a's, GCC 0 sites in 275
  files, and clang (which refuses a pointer cast to a narrower integer) 0 errors in the same 275 files, the client
  drivers, `SDLLaunch` and `UCC` included. Control: clang on the old `UnScript.cpp` stops at line 3389 ("cast from
  pointer to smaller type 'INT'").
  The ragdoll at 32 and 64 bits (the check "a ragdoll plus a KActor in one map"): no retail map has a KActor (`grep
  -a` of `Maps/*.un2`) and the build-829 engine runs no `PHYS_Karma` ("This physics type is obsolete in U2 829"); the
  engine's Karma in the game is the level's world, space, bridge and triangle-list model with its contact callbacks,
  which Golem's ragdolls are put into, so the scene is a Golem ragdoll on the level's geometry. Measurement builds
  only (scratch `kfix.sh`: the product's `unreal2-bin` relinked with the three recovered-Karma lines above as they
  should read; at 64 bits also with Core's `FArchiveTagUsed` copying the whole pointer and the layout check as a
  warning, S5a's then): m01a, the Skaarj's position every 10 ticks for 400 ticks: 32 and 64 bits agree to 0.001 and
  0.008 units in the first two samples, then part by the float arithmetic (x87 against SSE) by at most 24.5 units;
  both fall about 46 units and come to rest, both ragdolls end without fault, and both runs end with the same random
  number (3732): the game around the ragdoll ran the same. With the product's Karma native32 faults at the ragdoll's
  first step (the second defect); at 64 bits, with that line fixed, the ragdoll's end faulted on the third defect,
  then, with it fixed too, on the fourth.
  Saved games across widths (`tools/test/save-native-ab.sh`, new: the native form of `save-ab.sh`; m01a, QuickSave at
  tick 1800; each save loaded by each build, saved again at tick 90 after the load, left at 160), the same measurement
  builds plus the load URL fix above: both builds save 8894355 bytes with the run's last random number 31756 (as the
  wine runs of `analysis/engine-work/maps/STATE.md`); all four loads (32 by 32, 32 by 64, 64 by 32, 64 by 64) load
  m01a, save again and end with the random number 10518 (the stock and wine loads' number there); pictures after
  loading within 0.58 % of the save's own build (the 32/64 rendering difference: the pictures before saving differ by
  as much). `pkg-diff.py` of the two fresh saves and of each save's two re-saved files: the same names, imports and
  exports in another order, so the byte comparison shows the indexes that moved (and float last places); nothing
  missing or extra. Before the URL fix no build loaded a save (all four "loads" were the intro map). Each 64-bit run
  then aborted at exit in `UInput::~UInput` (the alias struct above; with it fixed the 64-bit game exits cleanly).
- BRIGHT, the random numbers against the stock (TutA in the test run: stock 9509, native 6876). The native number is
  the same in every run (S4's three and those here, with and without the changes tried), so nothing real-time decides
  it; and the 32-bit SSE build (`native-sse`, same sources) gives the same state at every 10-tick mark and the same
  6876, also under `-TESTRANDCHECK` (4753 both): TutA's draws do not depend on how the floats are rounded. The
  exit number depends only on how many numbers were drawn (one MSVC LCG from the seed 0): native draws 205,611 up to
  the exit; the nearest place in that sequence whose number is 9509 is 358 draws earlier (the next ones are more than
  15,000 away), so the stock most likely draws about 358 fewer. With `-TESTRANDCHECK` and `-TESTRANDTRACE` (every
  draw's callers, symbolized with addr2line, the run under `setarch -R`) ticks 1-10 draw as the stock does (the wine
  relay trace of the stock from the maps work: 5134 draws; Golem 2133, the fluid surface 936, particles 2044, script
  10, ShowControllers 10); for later ticks no stock trace of TutA exists. Ruled out, each by runs whose every 10-tick
  state equals the old one's: the main tree's uncommitted stock-matching fixes made after this branch's base (maps
  fixes 15-18: PSRound, the scene manager, VRand at 53 bits; copied in for the test and taken out again, they come
  with the next merge of main), the Visual C++ `qsort` (kept, see Core), libm (glibc against the x87 instructions on
  a million float arguments: equal after rounding to float), the order of evaluation (GCC evaluates call and
  constructor arguments right to left at 32 bits, as Visual C++; the statements with two draws are the beam
  templates, PlaySound's arguments, `FVector( X.GetRand(), ... )`, none of them drawing in TutA). Where TutA's draws
  come from natively: particles 135,000 (some 65,000 from generators attached to Golem meshes, ticked inside
  `ULegendMeshInstance::Render`: what is drawn decides them too), the fluid surface 37,000, the AI's sight checks
  25,000, Golem's agents 5,000; at 800x600 instead of 1024x768 every 10-tick state is the same (6876). M01d, which has stock and wine-build `-TESTRANDCHECK` logs: native = the wine build's
  run in every 10-tick interval to tick 960 (both differ from the stock from 641-650, the maps work's open case), then
  961-970 native 143 draws against 145; there the SSE build has 145 and stays with the wine build to 1050. The first
  differing draw (both native runs traced and compared draw by draw): at tick 961 the x87 game calls `FDecision` in an `&&`, then
  `RandRange` for a latent `Sleep`, and the SSE one does not: `U2AI.U2NPCControllerBase`'s `WanderingState` after
  `MoveToPoint` (maybe turn away, `ShouldWanderPause`), i.e. an NPC's move ends on another tick: a float-dependent
  branch of movement, where GCC's x87 code keeps precision in other places than Visual C++'s and clang's (all three
  at 53 bits; the stock rounds where it stores). Not fixed: it is one of many such branches in movement, and TutA,
  the aim, does not depend on rounding at all. What TutA needs next is the stock's draws by 10-tick interval
  (`-TESTRANDCHECK` on the stock run, with the maps work's snoop of who calls the generator), to put the ~358 draws.
  Wine build for these BRIGHT edits: OpenGLDrv is not in it; `Core/Src/UnAnsi.cpp` (the qsort, in the `!_MSC_VER`
  branch) compiled by `build.py --retail` from two copies of the worktree, before and after, through a prefix-mapping
  clang: the objects are identical but the COFF time stamp; `build.py --retail --out build-retail-bright Core` links,
  and `exports.py --list` of its Core.dll against `retail/System` prints the same as S3's `build-retail-s3`.
- S5a (Core at 64 bits), 2026-11-25. Builds with GCC 15 of the worktree at 20:30: `native64` (`build-native64-s5a`),
  `native` (`build-native-s5a`), `native-sse` (`build-native-sse-s5a`, the control), each in a run tree of its own
  (`tools/dev/mkrun-u2.sh`: `run/u2-native64-s5a`, `u2-native32-s5a`, `u2-nativesse-s5a`). `ucc-bin verifyclasses` at 64
  bits: 3138 checks of the generated headers' classes, 0 mismatches; the new native size check 433 classes, 0
  mismatches (7 before the Fire and ParticleSprayerRI fixes, 111 before the Engine ones, a crash loading U2 before
  those: AActor read through two layouts); 43 placeholders found and linked at their size, 8269 scripts' bytecode
  read, 0 references but the two explained `~` operators; the same at 32 bits. DWARF check at 64 bits
  (`verifyclasses DUMP=`, `tools/dev/dwarf-layouts.py`, `tools/dev/layout-check.py`): 1 line, `Core.Object.Alignment`
  4 bytes in script and 2 in C++, the line it has at 32 bits and in the stock DLLs. `ucc-bin u2sdump` at 64 bits:
  equal to `analysis/u2ai/u2s-ours.txt` and `u2s-stock.txt` (once the dump itself read a command's index at
  `sizeof(FString)`, not at the 32-bit 12: `UCC/Src/UCC.cpp`, the same line and code in the stock-ABI UCC.exe).
  `ucc-bin nativedump` at 64 bits against the stock: 4096 numbers, 3 differ (67-69, the delegate tokens), the same text
  as S3's 32-bit dump. Level export of all 47 maps (`tools/test/maps-export-native.sh`, `t3d-compare.py`) against the
  stock exports: native32 47 of 47 byte for byte (S3: 1 of 47, the other 46 differing in float printing only);
  native64 43 byte for byte, and 4 (M08B 2 lines, m06_acheron 12, m06_obolus 6, mm_marsh 5) differing in the terrain
  layers' `TerrainMatrix` (`WPlane` X/Y/Z in the last printed places, computed at load by `ATerrainInfo::UpdateLayers`
  from rotations and matrix products): the native-sse exports of those 4 maps are byte for byte the native64 ones, so
  it is x87 against SSE arithmetic, not the pointer width. The formatter: a scratch harness of `appFormatMsvc` against
  glibc on 200,000 random floats with `%f` differs on 1,737, all exact halfway values; NaN, infinity, padding, `%e`,
  `%g` cases as in the Core entry.
  Stock-ABI build: `build.py --retail` of Core Engine Fire Legend ParticleSystems UI U2 U2AI U2Dialog UCC Launch from two
  copies of the worktree at 20:30, after (into `build-retail-s5a`; every target links) and before (S5a's edits taken
  out, but `PTRINT` and `AR_POINTER_WORD`, which other workers' edits already use), through a clang that maps each copy's
  path to one prefix: 249 of 251 objects identical but the COFF time stamp, the other two `UnMisc.cpp` and
  `UnCamera.cpp` (their `__TIME__`); the DLLs and EXEs differ in the PE time stamp and those texts only;
  `exports.py --list` of every DLL and EXE against `retail/System`: the same text before and after (Core, Fire,
  Legend, U2, U2AI, U2Dialog, UCC.exe, Unreal2.exe 0 missing; Engine 10, ParticleSystems 34, UI 58 missing in both:
  function-local statics and their guards, `__FUNC_NAME__`s).
- S6 (owner goal 1: the 64-bit build validated), 2026-11-25. Builds with GCC 15 of the worktree with S6's changes
  (Karma patches, Core fixes; "Karma" and "64-bit" above): `native64` (`build-native64-s6`), `native` (`build-native-s6`),
  `native-sse` (`build-native-sse-s6`), each configure applying the four Karma patches to its own copy; run trees made
  by `tools/dev/mkrun-u2.sh --link`, one game per run tree at a time (two games sharing a tree share `Unreal2.log`, the
  pictures and the inis: a first goals run that shared one with an A/B read the other game's log). Displays on the GPU
  (rootful Xwayland) unless "soft" (Xvfb, llvmpipe). `ucc-bin verifyclasses` at 64 bits: 433 classes, 0 mismatches;
  43 placeholders, 0 problems (gdb: `sizeof(UCommandlet)` 652).
  Golem ragdoll with the product's Karma (S5b's test: m01a, a `U2SkaarjLight` summoned at tick 1200, killed, its
  position every 10 ticks to 1620): native64 and native32 both fall about 47 units and rest, no fault, both end on the
  random number 3732 (S5b's measurement builds' number); the rest positions part by x87 against SSE (-13536,3326,914
  and -13520,3310,913). Before the patches native32 faulted at the ragdoll's first step and native64 at its end.
  Deterministic A/B, native64 against native-sse (`tools/test/ab.py`, `-TESTRUN`, 1805 ticks, pictures at ticks 150,
  450, 900, 1800, compared reduced four times): TutA random 6876 both, pictures 0.23, 0.01, 0.00, 0.03 % (the 5 s
  picture is the sea, which moves by real time); m01a 27828 both (the stock game's number in the maps A/B), 0.00 %;
  M08A2 9310 both (the stock's), 0.00 %; M03A1 17009 both, at most 0.02 %; M01d 25357 both, 0.00 %. Combat and a
  ragdoll (m01a, cheats on: a `U2SkaarjMedium` summoned at 1200 fights the player, who fires every 2 s, killed at
  1810, its position every 20 ticks to 2380; pictures at 1230, 1500, 1790, 1830, 1900, 2390): random 10832 both, every
  picture 0.00 %, the position lines identical. So the 64-bit build simulates tick for tick what the 32-bit SSE build
  does; what remains between native64 and native32 (x87) is the float rounding the S5a exports showed.
  Five goals, GPU display, against the software-GL reference `run/stock/goals-ref` (limit 8 %): native64 without
  sound goal1 1.08 %, goal2 1.75 and 1.81 %, goal3 5.34 %, goal4 5.93 and 6.19 %, goal5 5.92 % before the movement,
  after it 20.20 % (the view turned 18.3 % against the reference's 21.1 %: not accepted); with sound 1.07, 1.76,
  1.81, 4.50, 5.90, 6.18, 5.98 %, after 21.00 % (17.1 %). native32 on the same display: 1.21, 1.76, 1.80, 5.30, 6.03,
  6.15, 5.98 %, after 20.16 % (17.6 %): the last picture fails the same way at both widths (the turn's mouse motion on
  the rootful Xwayland, not the build). native64 against native32, both on the GPU: 0.34, 0.01, 0.03, 0.79, 0.30, 0.30,
  0.42 % (with sound 0.32, 0.00, 0.02, 1.74, 0.43, 0.26, 0.15 %), after the movement 16.6 % (view 18.3 against 17.6 %)
  and 15.9 % (17.1 %, accepted). No "Critical" in any log; with sound ALAudio and the music stream run.
  Saves (`tools/test/save-native-ab.sh --save 1800 native32-s6sv native64-s6sv m01a`): both builds' runs end on
  31756; all four loads (32 by 32, 32 by 64, 64 by 32, 64 by 64) load m01a, save again and end on 10518 (the stock's
  number there), the four re-saved files 8894648 bytes each, pictures after loading within 0.01 % of the save's own
  build. The fresh saves are 8894352 bytes (native32; native-sse too) and 8894355 (native64; the stock's and S5b's
  size): `Light6.PrimaryStaticLight` (`SunLight1`) is set in the 64-bit save only. It is set when the actor is drawn
  (`UnRender.cpp`, Legend's primary lights), from the lights `GetRelevantLights` (`UnRenderVisibility.cpp`, stock code)
  keeps for it, whose static-light visibility is traced every 0.35 s of the viewport's real time and sorted by
  `SortKey` with a comparison that overflows for sun lights; which light wins depends on the heap: native32 with
  `GLIBC_TUNABLES=glibc.malloc.tcache_count=0` saves 8894355 bytes too (with another `mmap_threshold`, 8894352), and
  the soft display gives the same sizes as the GPU. Not changed (stock behaviour). The other differences between the
  native64 and native-sse saves are what a pointer in an integer becomes (`SpoolNode`: the mesh-node handle 2 against
  a 32-bit address; the script never uses it after `PreBeginPlay`, its use is commented out), the `MA` stand-in of
  `CamOrientation` (a pointer either way), the save date, and the lazy arrays' file positions moved by those 3 bytes.
  Stock-ABI build: `build.py --retail --llvm <prefix-mapping clang> --jobs 4 Core Engine` from a copy of HEAD and a
  copy of the worktree (`SOURCE_DATE_EPOCH` set), into `build-retail-s6-before` and `-after`: both link; the 158
  objects identical but the COFF time stamp; `Core.dll` and `Engine.dll` byte for byte the same; `exports.py` against
  `retail/System` prints the same report from both (Core 0 missing; Engine 10, the function-local statics).
  Five goals under Xvfb (software GL, as the reference was made; `-LOGTICKRATE`): native64 without sound goal1
  1.06 %, goal2 1.74 and 1.78 %, goal3 4.95 %, goal4 5.84 and 6.52 %, goal5 6.45 % before and 12.50 % after the
  movement (view 22.0 % against 21.1 %: accepted), all under the limit; with sound 1.09, 1.74, 1.80, 4.77, 5.91,
  6.18, 5.99 and 12.48 % (22.2 %, accepted), no buffer underrun; no "Critical" in either. A first run without sound,
  made while the AddressSanitizer build compiled (load 16), failed goal3 and goal4 (11.3, 18.5, 18.4 %): TutA's cutscene
  fell behind the clock (ten seconds under 2.5 ticks a second), as S4's loaded run did; the reruns had two and one.
  AddressSanitizer at 64 bits (`cmake --preset native64 -B build-native64-asan-s6` with `CMAKE_C_FLAGS` and
  `CMAKE_CXX_FLAGS` `-fsanitize=address -fno-omit-frame-pointer` and the linker flags `-fsanitize=address`; the engine's
  allocator is `FMallocAnsi`, so every engine allocation goes through the sanitizer's malloc; `ASAN_OPTIONS=
  detect_leaks=0:halt_on_error=1`): `ucc-bin verifyclasses` (every game package loaded) clean; a long test run of
  m01a, 9000 ticks (five minutes of game time, 283 s), god mode, eight waves of enemies summoned in front of the player
  (`U2SkaarjLight`, `U2MercJapLight`, `U2SkaarjMedium`, `U2AraknidLight`), the player firing every 2 s, six waves killed
  into Golem ragdolls after 15 s (the last two, named otherwise after the load, fought to the end), a quick save at
  tick 4500 and a quick load at 4650 (Entry, then m01a again), then the
  game leaving by itself: no error, the same final random number as the run without the sanitizer (10764), a clean
  exit; the five-goals scenario with sound on the GPU (menus, the UI console, the cutscene, the dialogue choice,
  control): no error (its goal3 picture is late by the sanitizer's slowness). The only sanitizer output, once per run:
  "unexpected format specifier in printf interceptor: %hs" (Karma's message handlers in `KUtils.cpp` format the
  library's text with `%hs`, which reaches glibc's `vsnprintf`, where `h` is ignored for `%s`: the text is right).
- S8 (owner goal 2: Android x86_64 on the emulator), 2026-11-25. Build: `./gradlew :app:assembleRelease
  -PabiOnly=x86_64 -PnativeJobs=4` (NDK r28c), BUILD SUCCESSFUL from the tree with no change (the LP64 work removed
  every clang error); APK 6.7 MB signed with the ports' key, `SDL_main` exported, the five touch natives exported once
  written. Emulator: an AVD of the work folder's own (`<work>/.cache/android-avd`, `u2-x86_64`: the
  `android-30/google_apis/x86_64` image with ARM translation, pixel_5, 4 GB, 4 cores, an 8 GB data partition, cold
  boots), `-gpu host` (the machine's GPU) on a private rootful Xwayland, `-audio none` (the guest keeps its audio
  device; nothing plays on the host), the retail game pushed to `/sdcard/Unreal2` (2.0 GB). The first runs stopped on
  the package lookup, then on Karma at TutA's load, then drew in portrait, wrote `app_process.ini`, and faulted at every
  exit; the fixes are under "Android" and "Karma". `tools/test/android-emu-test.sh <retail> x86_64 120`: PASS, TutA up,
  the cutscene drawn landscape on the whole screen.
  Determinism against native64 (`build-native64-s8`, the worktree with S8's changes; `-TESTRUN`, 1805 ticks, pictures
  at 150, 450, 900, 1800): the random number of a run depends on the viewport's size, so native64 ran at the
  emulator's 2340x1080 (`-ini:System:[SDL2Drv.SDL2Client]:WindowedViewportX=2340`, `Y=1080`), and the emulator with
  the native run tree's `Unreal2.ini` and `User.ini` (its `[OpenGLDrv.OpenGLRenderDevice]` options copied to
  `[GL4ESDrv.GL4ESRenderDevice]`). TutA 13159 both, m01a 27828 both, M08A2 9310 both, the combat and ragdoll run of
  m01a (S6's: a Skaarj summoned, fought and killed into a Golem ragdoll) 10832 both with the same ragdoll positions to
  the thousandth; m01a and M08A2 end on S6's numbers at 1024x768 too. TutA at 1024x768 is 6876 natively (S6's number;
  the same with patch 0005), and at 2340x1080 13159: Android's `-TESTRANDTRACE` (Android section) against the Linux
  one put the first difference at ticks 531-540, between two `Util.PerturbFloatPercent` script draws, 6111 engine
  draws natively at 1024x768 against 5082 (particle systems draw what is in view). With the Android inis instead
  (other detail settings) TutA ends on 8355. Pictures, same size, mean difference reduced four times: TutA 0.32, 0.44,
  0.50, 0.58 %; m01a 0.49, 0.62, 0.53, 0.57 %; M08A2 0.58-0.59 %; the combat run 0.48-0.66 %: the same frames, gl4es's
  rendering apart (falling snow at other places; TutA's sunset-lit terrain with red and blue exchanged, "Android").
  Five goals on the emulator, the scenario's steps driven through adb (a driver in the worker's scratch: `waitlog`
  reads logcat, `key` is `input keyevent`, `keydown`/`keyup` the emulator console's keyboard, the menu clicks are
  taps, `rel` a drag on the right half), from no map: goal 1 the attract mode ("PRESS ESCAPE TO BEGIN", 25 s after
  CS_Intro: the emulator loads more slowly than the 10 s the scenario waits), goal 2 Escape and the main menu, New
  Game and Normal tapped, CS_Titles, then TutA; goal 3 the cutscene; goal 4 the choice "training run or back to your
  ship", key 1; goal 5 W held 2 s walked, a drag turned the view, the touch stick walked. Judged by eye (2340x1080
  against 1024x768 references). Touch in m01a: FIRE held a second fired seven rounds (75 to 68), MENU opened the
  in-game menu and the overlay stood aside; no UnsatisfiedLinkError. Sound (attract mode and TutA without `-nosound`):
  OpenAL Soft 1.25.2 on its OpenSL ES back end, "ALAudio: subsystem initialized", "Initializing DirectMusic
  (U2Music)", `Intro.Script1`, "ALAudio: music stream at 44100 Hz", no error from either. Saves (m01a, quick save at
  tick 1800, the same inis and size): both runs end on 31756 and save 8894346 bytes; all four loads (each save by each
  build, quick save again at 90) end on 10518 and save 8894648 bytes (S6's numbers), pictures after loading within
  0.57-0.67 % of native64's; the two fresh saves differ in 9 of 2023 exports: the machine's name, the save date,
  `Light6.PrimaryStaticLight` (S6: heap-dependent), a particle system's render time and box, the `CamOrientation`
  pointer stand-ins and the BSP model's render data. Stock-ABI build: of the files S8 changed only `Core/Src/UnAnsi.cpp`
  is in it, and its object (copies before and after, `-fno-file-reproducible -fmacro-prefix-map`) is identical but
  the COFF time stamp; the rest are native or Android only (`build.py`'s `NATIVE` table, `UnUnix.cpp`, the Karma
  patch) and docs. Native64 builds and runs with the changes (TutA 6876, a clean exit).
- S9 (ARM on the emulator; vertex colours without BGRA arrays), 2026-11-26. The emulator: S8's AVD through
  `tools/test/android-emu-start.sh` (it found the AVD and booted it in about a minute; its AVD writer, run into a
  scratch folder, gives an AVD the emulator lists and S8's configuration in every key it writes; `stop` left no
  process and no display), the retail game already in `/sdcard/Unreal2`. armeabi-v7a: a fresh configure (`-PabiOnly=armeabi-v7a -PnativeJobs=4`), BUILD SUCCESSFUL in
  3 min 38 s, APK 5.8 MB; `android-emu-test.sh ../retail armeabi-v7a 240`: PASS (TutA up, its cutscene drawn, alive
  at 240 s, startup 76 s). arm64-v8a with `UE_ANDROID_ARM64_NOSIMD`: BUILD SUCCESSFUL in 4 min 17 s, APK 6.2 MB, S7's
  check 0 scalar and 0 vector AdvSIMD `fcvt` in its five libraries, `SDL_main` exported; PASS at 300 s (TutA's
  flyby drawn, startup 71 s), no SIGILL. Determinism (S8's method: the native tree's inis with their
  `[GL4ESDrv.GL4ESRenderDevice]` copy pushed, `m01a.un2 -nosound -TESTRUN -TESTEXIT=1805
  -TESTSHOTS=150,450,900,1800`, `android-emu-run.sh`): armeabi-v7a 27828 in 217 s, arm64-v8a 27828 in 359 s, native64's
  number at 2340x1080 (x86_64 on the emulator: 92 s); pictures against native64's (S8's measure, reduced four times)
  0.49-0.62 % for armeabi-v7a (S8's x86_64 figures to the hundredth: the APK before the colour fix) and 0.39-0.48 % for
  arm64-v8a (with it). Touch (`android-scenario.py`, `u2-touch-android.scn`, `WAIT_SCALE=8`, the Android inis): on
  both ABIs the move stick walked the player off m01a's ledge onto the snow below, FIRE held a second fired five
  (armeabi-v7a, 75 to 70) and six (arm64-v8a, 75 to 69) rounds, MENU opened the menu; no fatal signal, no Java
  exception.
  The colour fix ("Rendering", S9) on Linux: native64 in `build-native64-s9` against S8's binary (`build-native64-s8`,
  copied into a run tree of its own), both with those inis at 2340x1080. TutA to tick 1805: 13159 before, after, and
  after with `UseBGRAVertexArrays=False` (the exchange forced; the log says which path). Two runs of one binary
  already differ in their pictures (animated materials: the sea, the consoles' screens; up to 15 % of the pixels,
  by up to 236): outside the pixels where two runs before differ, after differs from before in 8, 2, 17 and 1593
  pixels at the four ticks, and a third run before differs from the first in 8, 4, 1 and 1442 (the consoles'
  screens); S8's measure before against after 0.00-0.05 %, and the forced exchange differs from the default path as
  two runs of one binary do. The menu (m01a, Escape at tick 600 by `-TESTEXEC=600:KEY 27`, a picture at 700): from
  before to after only "BACK" changes (249 pixels), from (91, 161, 198) to (212, 193, 134) (the stock game's
  (217, 196, 134) at 1024x768); the forced exchange gives the same picture to the pixel. In play at tick 300, 375
  pixels change by more than 16: small particle sprites, bluish before. On the emulator (x86_64 APK with the fix,
  the same inis): TutA 13159, pictures 0.09-0.25 % from native64's after (S8's APK before the fix: 0.32-1.26 % from the
  same pictures); the sunset-lit rock at tick 450 has the mean colour (112.1, 122.4, 110.1) against native64's
  (112.4, 122.6, 110.3) and S8's (97.4, 122.4, 122.8); the control-room glass at tick 900 is whole as natively (S8's
  `LIBGL_VABGRA` run lost panes); m01a's menu 0.04 % from native64's, "BACK" (212, 193, 133); the ARM touch sessions'
  menus show the gold "BACK" too. `u2-goals-android.scn` on the x86_64 APK: goal 1 ("PRESS ESCAPE TO BEGIN" 40 s
  after CS_Intro), goal 2 (the main menu and the difficulty page by taps) and goal 3 (TutA's cutscene) as S8's; the
  machine was loaded meanwhile (load average 20: other projects' builds and the map sweep), the cutscene ran late
  and the dialogue choice came after the scenario's fixed waits (its pictures of goals 4 and 5 show the cutscene,
  then the choice at the last): timing, no fault in the log.
  Stock-ABI build: none of its inputs changed (OpenGLDrv and GL4ESDrv are in `build.py`'s `NATIVE` table and no
  retail package includes their headers; `build.py --retail --list` of the twelve packages names neither; the rest
  are tools and docs), so its objects are the same files.
- Web: the `wasm-perf` engine (the page's; `wasm`'s as its `-debug` engine) in the frontend's page
  (`unreal-frontend-arch-private`, target `unreal2`, `tools/web/page-assemble.sh`), headless Chromium on the GPU
  (ANGLE on Vulkan, Quadro P620), the frontend's E2E, the recovered Karma at 9e2d523. The five goals
  (`unreal2-wasm-goals`): the attract mode, the main menu by the mouse to New Game and Normal, CS_Titles and TutA,
  the dialogue's choice by 1, the player walking (about 450 units in a few seconds of W) and turning by the mouse.
  Fixed-tick runs against native64 (`unreal2-wasm-determinism`, 1024x768, the native tree's settings): m01a 27828,
  M08A2 9310 and the m01a combat with a Golem ragdoll 16182 (native64 at 09aa4b7, the normal-force friction model;
  10832 before it) equal the native numbers with every 10-tick state; TutA 9509 against 6876 ("Web", found and left).
  Saves (a save and the quick save stored, a reload, the save loaded where it was made), travel (CS_Titles to TutA by
  its script; `open` m01a to m01b), render (Golem meshes drawn; the menus' gold), audio (U2Music's music and the
  sounds heard), boot (first light, the launcher, config written and kept, Clear User Data, the stall budget), the
  shared objectives (cheats, FPSLOG, liveness, the language, log parity, SHOT against the canvas, antialiasing,
  render scale, the boot precache, the download-failure dialog, a missing map at launch and from a level) and the
  offline shell pass; the game pad, portrait, bicubic-lightmap, second-renderer and whole-game tests are not this
  target's.
  Native: native64 with these changes builds (`build-native64-web`) and runs m01a, M08A2, TutA and the combat to the
  numbers above. Stock-ABI build: `build.py --retail --llvm` of Core, Engine, ParticleSystems, GlmLib, U2, UCC and
  Launch from HEAD and from the working tree, every object, DLL and EXE equal byte for byte but the COFF and PE time
  stamps (269 files): the shared changes are macros (`Core.h`), lines kept (`UnObj.cpp`, `UnMisc.cpp`) or code under
  `__EMSCRIPTEN__` or `!U2_STOCK_ABI`.
- Android recheck (the native tree after the web build, the Karma changes and main's maps fixes: e8180ff, then the
  exit-signal fix edf7b28), 2026-11-26, on a loaded machine (load average 20 to 30). Builds (NDK r28c, the ports'
  key, `-PnativeJobs=4`): x86_64 BUILD SUCCESSFUL (6.6 MB), armeabi-v7a after the `UnLaunchTest.h` guard ("ARM";
  5.8 MB), arm64-v8a with `-Parm64NoSimd` (6.2 MB, no AdvSIMD `fcvt` in its five libraries); `SDL_main` exported in
  each. Emulator (S9's AVD and tools): `android-emu-test.sh` PASS for x86_64 (240 s; at 120 s TutA was still loading,
  the startup took 179 s beside the builds), armeabi-v7a (720 s, startup 130 s, TutA's cutscene to the dialogue
  choice) and arm64-v8a (720 s, startup 153 s), no SIGILL or other signal. Fixed ticks (S8's method: the native
  tree's inis with their `[GL4ESDrv.GL4ESRenderDevice]` copy pushed fresh before each run, `-TESTRUN -TESTEXIT=1805
  -TESTSHOTS=150,450,900,1800`) against native64 built from the same tree: native64 at 1024x768 TutA 23807, m01a
  27827, M08A2 9310; at the emulator's 2340x1080 TutA 22532, m01a 27827, M08A2 9310; x86_64 on the emulator 22532,
  27827 and 9310. Pictures against native64's at 2340x1080 (S8's measure, reduced four times): TutA 0.09-0.28 %, m01a
  0.34-0.46 % (falling snow elsewhere), M08A2 0.06 %; the sunset-lit rock, the control room's glass and the Golem
  meshes as natively. `u2-goals-android.scn` (`WAIT_SCALE=1.5`, the inis made from the APK's): goal 1 the attract
  mode, goal 2 the main menu and the difficulty page by taps, goal 3 TutA's cutscene, goal 4 the choice answered by 1,
  goal 5 the drag-look turn and the move stick (W by the console's `event send` did not reach the device: "Android").
  Touch in m01a: the stick walked off the ledge onto the snow, FIRE held a second fired ten rounds (75 to 65), MENU
  opened the in-game menu. The exit (`GameActivity.onDestroy`, "Android"): the console's `quit`, a second start and
  the main menu's QUIT each end the `:game` process.
- MAPS A/B (the stock-ABI build of every part against the stock DLLs, both under our launcher in wine, on the GPU
  display). Method: `tools/test/map-ab.sh` (60 s, pictures at 5, 15, 30 and 60 s, the exit's random
  number), `-TESTRANDCHECK` for the first differing ten ticks, then `-TESTRANDTICKS`, `-TESTPROBE` and `-TESTTRACE`
  on the same actors in both runs, and the stock traced under winedbg's gdb proxy where a stored value had to be seen
  (`APawn::stepUp`). Only all-stock or all-ours sets compare: a mixed set runs two C runtimes (MSVCR70 and msvcrt). The
  plain run's random state is the C runtime's in both (the launcher recovers it from three draws), so plain runs
  compare ten ticks at a time. All 47 maps with every part ours (the engine entries "MAPS A/B" and Core's
  DETERMINISM): 46 end on the stock's random number with every ten-tick state equal: Atlantis 4600, CS_Intro 3197,
  CS_Outro 27567, CS_Titles 28590, Entry 30095, TutA 9509, TutB 15382, m01a 27828, m01b 20346, M01d 30923, M03A1 32515,
  M03A2 11432, M03A3 11510, M03B1 31034, M03B2 9769, M03B3 2128, M03B4 23592, M03B5 22502, m06_acheron 3647, m06_obolus
  25406, M08A1 16544, M08A2 9310, M08B 21284, M09A 10376, M09B 22303, M09D 21936, M09E 23463, M09F 15669, M10_Avalon
  15952, M11 30416, M12 884, MM_Sulferon_Defend 25933, MM_sulferon_Assault 18285, mm_marsh 5195, mm_waterfront 8205,
  PA_Acheron 4572, PA_AvalonB 21611, PA_Hell 9009, PA_Janus 21821, PA_Sanctuary 30184, PD_Acheron 3708, PD_Avalon
  14102, PD_Hell 18804, PD_NaKoja 18279, PD_Sanctuary 30276, PD_Sulferon 26271; pictures within 1 % but CS_Titles' (3 %,
  its clouds) and M08A1's (1.9 %). M03A3, m06_acheron and m06_obolus vary from run to run in the stock itself; these
  runs happened to agree. m01c (stock 6722, ours 9609) is equal to tick 1147: at 1148 a death becomes a ragdoll, whose
  step runs the retail Karma's own functions (`MdtKeaAddConstraintForces`, `MdtKeaIntegrateSystem`, the LCP's
  pivoting, the triangle-list intersections), which the SDK's libraries do not have (Karma, left by decision). The
  m01a scripted fight (a Skaarj summoned at tick 1200, shot every 2 s, killed into a ragdoll at 1810, to 2400) ends on
  the stock's 314 with all 240 ten-tick states equal. Native64 (1024x768, the native run tree's settings and the
  page's shadow bitmap pool of 3): m01a 27828, TutA 9509 and M08A2 9310, the stock's, with every ten-tick state; the
  fight 22582: the stock's Golem processes follow their channels only when the mesh is drawn, the native also draws
  the Skaarj into its shadow bitmap every tick, and under wine the stock's shadow render targets fail for good at
  41 s (`UShadowBitmapMaterial::Get` falls back to the blob shadow); natively skipping those refreshes after 41 s
  (an experiment, not kept) gives the stock's 314 with every state. Stock-ABI build: `exports.py` as before (Core,
  Fire, Legend, U2, U2AI, U2Dialog none missing; Engine 10, ParticleSystems 34, UI 58, the known lists),
  `--vtables` Engine.h 280 and Core.h 52 as the DLLs, `--layout` Engine.h 237 laid out as the game.
- XMP: `U2_DISPLAY=egl` (`tools/test/private-display.sh`, `xrun.sh`): no X display, the native program draws on the
  GPU through EGL's device platform (`SDL_VIDEODRIVER=offscreen`; NVIDIA's 32-bit `libEGL_nvidia`). On a machine
  whose KWin has no output (no monitor), a rootful Xwayland presents about one frame a second and a test run crawls
  (the game waits in `SDL_GL_SwapWindow`); offscreen, XMP-Garden's 310 fixed ticks take five seconds. For X clients
  (wine, the scenarios' xdotool) `U2_DISPLAY=kwin` (the default without a Wayland session): `tools/test/kwin-display.py`
  starts `kwin_wayland --virtual --xwayland` with the X display's listening sockets made beforehand
  (`--xwayland-fd`, `--xwayland-display`), so the caller's `:N` is a GPU display with a virtual output's pacing
  (the same 310 ticks: ten seconds, the same random number as offscreen). XMP: yes.
- Test runs: `-TESTEXEC` takes `KEYDOWN <n>`/`KEYUP <n>` (a held key, as a player holds one) and `AXIS <n> <delta>`
  (a mouse or stick axis) besides `KEY <n>`; XMP's deploy screen and walking answer to them, and a scripted drive of
  XMP's vehicles needs them (a console `fire` does not reach the deploy screen's state). `-TESTRANDTRACE` also runs on
  XMP's stock-layout build: each draw's module and offset (`appRandTraceLine`, UnVcWin32.cpp; the build's `.map` files
  name them), and the script natives `Rand` and `FRand` write a note of the script and object before they draw on
  every build; `tools/test/randtrace.py` compares two traces. Found with them: XMP-Garden on CE's content, native and
  stock-layout build no longer agree (3239 did): the stock-layout build draws 775 numbers before the first tick, the
  native 739, all in particle spawning; open. (The stock-layout build's logged state can differ in its top bit alone:
  bit 31 of Visual C++'s generator reaches no output, so three draws cannot recover it.) XMP: yes.
- Test runs drive XMP's vehicles: `-TESTEXEC`'s `USE <Class>` does what PlayerController.TargetUse does with the
  nearest actor of that class (the pawn's NotifyUse, the actor's OnUse), so a script enters a vehicle through its cab
  (`USE XMPVehicleCab`) without aiming at it; on Windows `KEYDOWN`/`KEYUP` also set the system's keyboard state, which
  WinDrv's input update reads (it releases every key that state has up, so an injected key was let go at once and a
  stock-layout or stock build never drove). `mkrun-xmp.sh` answers the first-run prompt in a new tree's
  `MyU2XMP.ini` (`[Intro.MegaMonkey] RunOnce=True`): unanswered, it held the menus over the map and no deploy
  happened. Found with them: the Community Edition's own DLLs (`mkrun-xmp.sh <tree> swap U2XMP.exe`) and ours agree
  on a Raptor's drive to 1e-4 until it meets a wall at 1,500 u/s, where CE's stops and ours (native and the
  stock-layout build with MathEngine's libraries alike) is thrown upwards: the engine's code, not Karma's. XMP: yes.
- Test runs in a network game: `-TESTREALTIME` (native) keeps a test run's fixed ticks to the wall clock's pace, so
  scripted clients play on a real-time server, and `USE <Class>` from a network client turns the player to the
  actor and uses it as the console does (the server uses what it sees the player look at). Found with them: in a
  network game a player deploys only with a deploy point locked (FIRE on the deploy screen), and a client entering
  the bay's Raptor through a native dedicated server drives it into the wall and stops as in a standalone game.
  XMP: yes.
- XMP: every function of CE's Engine.dll, exported or not, matched against 3239's (`analysis/7710/internal/ifuncdiff.py`:
  by export, guard text, strings, callees and table slots; 6,140 non-exported pairs) and the differences written from
  CE's code: Karma's tick (one step at the frame's time capped at 0.04 s, then 1 to 4 sub-steps from
  `appCeil(DeltaSeconds*40)`, epsilon set each tick; play-only mode no longer stops Karma), impact events for any
  vehicle (SVehicles' head-on or glancing ones, `KPerContactCB`), rag-dolls in the safe-time sweep, model pairs
  dropped when an actor gains or loses its body, contacts disabled only when enabled, no file asked for during a
  garbage purge (`UNetPendingLevel::ReceiveNextFile`), and a projector that does not project on actors kept off the
  vehicle group that owns it (`RenderActor`). At the 1/30 s test step the Raptor's wall drive is unchanged. XMP:
  yes; retail: no change.
- XMP: the same comparison for U2, IpDrv, UI, Core, ParticleSystems, Fire, Legend and UWeb, and every export of these
  and Engine re-verdicted (nfuncdiff.py's masking hid offset changes): the only change left was UI's object
  references in compiled UI files (class path, then object path: `LoadUI`/`SaveUI`, CE 0x10079180/0x10079350);
  four small UI functions (log lines, a helper call) are listed in `analysis/7710/internal/` unread. XMP: yes.
- XMP's HUD radar drew a flat grey ellipse where the Community Edition draws the map's radar picture: CE changed
  `UImageComponent::GetImage` (CE UI.dll 0x10003fd0), which the exported-function list marked as differing but
  the port had kept as 3239's. CE's asks the component's accessor every frame for the material of its image (the
  radar's `Image=RadarMaskTexture` with `Access=CodeMonkey,GetRadarTexture`: the level's `RadarImage`, a
  FinalBlend of the mask and the map, turned and zoomed by the UI's texture hooks), and gives a component without
  an image none; 3239's asked only when the component had no image, so the radar kept its mask. The radar is the
  only image component of CE's `.ui` files with such an accessor. Check, native 32-bit at XMP-Garden with
  `-TESTREALTIME` against CE's DLLs under wine: the radar's interior within 2 of CE's average colour (it was 4
  times as bright). XMP: yes; retail: no change.
- The UI work list's other functions marked as differing with no port (58): each of 3239's and CE's UI.dll bodies
  compared instruction by instruction (`analysis/7710/ui/sweep.md`). One behaves differently:
  `UTextField::SetEnabledI` (CE UI.dll 0x100066ea) deselects a field it disables applying its text, so a focused
  `AutoSet` field sends its text as Enter does; CE's join-password dialog relies on it (its OK button only resets
  the menus). The other 57 are 3239's code built against the ported headers (accessor and lock bits, the
  serializer's checks, the renderer's extra arguments, default properties). Check: the UI.dll swapped into CE under
  wine exports XMP-Garden as CE's and draws the same HUD. XMP: yes; retail: no change.
- The four UI functions the internal comparison left unread: `FArchiveUI::Fixup` (CE UI.dll 0x1007c6d0) adds a
  loaded UI file's event scopes to the ones other files registered (3239's emptied the table first); a scoped
  event whose scope is not registered stops the game, naming the rest of its line (`ImportUI.h`, CE 0x10059a60:
  "Cannot find scope for Event!"); UMoveHandle's class factory (CE 0x100a9d70) is CE's compiler not inlining the
  same `CreateComponent`; the expression evaluators' "Unknown node type" warning (nine handlers in CE's UI.dll) is
  a log line of FEAST's grammar code, not ported. Check: CE's menus and HUD load natively without the error, and
  the Raptor drive ends where it did. XMP: yes; retail: no change.
- XMP's fixed-tick test runs did not repeat themselves on a slower build (two 32-bit SSE runs of the Raptor drive
  parted at a tick near 2100): the random number traces (`-TESTRANDTRACE`) part in `FCoronaRender::IsOccluded`,
  whose re-trace test draws a number for each listed corona, and the coronas fade by the viewport's clock, the wall
  clock in XMP's `UViewport::Lock` (CE's code), so how many stay listed followed the frame rate. In a test run
  (`-TESTRUN`) XMP's viewport clock starts at 0 and advances 1/30 s a frame, as CE's benchmark mode moves it
  (`UnCamera.cpp`; a check of the command line, so a launcher on CE's DLLs needs nothing new). Check: two SSE runs
  of the drive are the same in every test line and the final random state. XMP: yes; retail: no change (its
  coronas draw no random numbers).
- XMP: the rest of CE's binaries compared with 3239's the same way (ALAudio, D3DDrv, WinDrv, Editor, `U2XMP.exe`,
  `UCC.exe`), and CE's Vehicles.dll, which 3239 does not have, against `ASCar.cpp` function by function (constants
  and x87 operation order included). ALAudio's differences are the music streams' larger buffers (ported), D3DDrv's
  the ini named in a display-mode error, WinDrv's its `Exec` (SDL2Drv has CE's commands), the executables' the
  generic file copy opening its files through `GFileManager` (the same object in every build here), the script
  compiler's only short strings the linker pooled elsewhere. The Editor's font import gives a font's pages the
  interface's detail (`LODSET_Interface`) and one mip (`UFontFactory::FactoryCreateBinary`, CE Editor.dll
  0x10244500; the TrueType factory, 0x10210120). Not ported: CE's Editor adds Epic's release commandlets `master`,
  `updateumod` and `checksumpackage` (`UMasterCommandlet.cpp` with the Setup package's helpers), which build and
  patch Windows installers. XMP: yes; retail: no change.
- XMP's UI accessors started from what the stack held: one that asks the player's pawn writes nothing while there
  is none (the deployment screen, the menus' level), and the component took the uninitialised value. The flashbang
  overlay (`UUIConsole::AddFlashbang`: a 4096 by 4096 `White` image, `FlashbangEnabled` and `FlashbangAlpha`) was
  then on with an alpha of whatever was there: 0 in the 32-bit and Linux builds by chance, about 220 in the Windows
  x86_64 build, which washed the whole view white. The XMP accessor macros (`UComponent.h`) zero the result first,
  as the retail game's do. Check: under wine on a GPU at XMP-Garden, the Windows x86_64 build's pictures have the
  32-bit build's mean colour (they had been washed to about 228 of 255). XMP: yes; retail: no change.
