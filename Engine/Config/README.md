# Engine/Config: the default inis

| File | What |
|---|---|
| `Default.ini`, `DefUser.ini` | the native set: the retail game's own `System/Default.ini` and `DefUser.ini` with the native devices and the options menus' highest settings (below), LF line endings |
| `android/Default.ini`, `android/DefUser.ini` | the Android set, generated from the native set by `tools/dev/sync-android-ini.py` (`--check` fails when they are not what it writes): the render device is `GL4ESDrv.GL4ESRenderDevice` |
| `web/Default.ini`, `web/DefUser.ini` | the web set, generated from the native set by `tools/dev/sync-web-ini.py` (`--check`): the render device is `GL4ESDrv.GL4ESRenderDevice`, and `[SDL2Drv.SDL2Client] StartupFullscreen=False` (a browser gives fullscreen to a player's gesture only) |
| `xmp/Default.ini`, `xmp/DefUser.ini` | XMP's native set: the Community Edition's `System/U2XMP.ini` and `User.ini` (build 7710), LF, with the native devices and the game pad's bindings (below) |
| `xmp/android/`, `xmp/web/` | XMP's Android and web sets, generated from `xmp/` by the same scripts with `--game xmp` (XMP's ini names one render device, `RenderDevice`) |
| the rest (`U2XMP.ini`, `User.ini`, `UnrealEd.ini`, `UDNHelpTopics.ini`, `UnrealEdTips.ini`, the `.int` files) | the XMP source drop's, as imported; no build of the retail game reads them |

## How a game gets them

The engine makes a missing `Unreal2.ini` from `Default.ini` and a missing `User.ini` from `DefUser.ini`, both read
from the game's `System/` (`Source/Core/Src/UnMisc.cpp`). So:

- **Android:** the APK carries `android/` (`Android/app/build.gradle`, task `u2SystemOverlay`) and installs both files
  into the game folder's `System/` before every start, each only where it differs (`Storage.installSystemFiles`).
  `Unreal2.ini` and `User.ini` are never installed: on a folder without them the engine derives them from these, and
  ones that exist keep the player's settings.
- **Web:** the web link preloads `web/` into the program's `/System` (`Source/SDLLaunch/CMakeLists.txt`); on a first
  start the engine makes `Unreal2.ini` and `User.ini` from them, and the frontend's page keeps those in the browser
  (its descriptor leaves the game folder's own inis out of what it serves).
- **Native:** a run tree links the game's own `System/` files and copies its inis (`tools/dev/mkrun-u2.sh`), and the
  launcher replaces the Windows devices its inis name (`Source/SDLLaunch/Src/SDLLaunch.cpp`: `WinDrv.*` becomes
  `SDL2Drv.SDL2Client`, `D3DDrv.*` `OpenGLDrv.OpenGLRenderDevice`; `-NoReplaceViewport`, `-NoReplaceRenderDevice` keep
  the ini's). `Default.ini` here is that replacement written out: copied into a game's `System/` with `Unreal2.ini`
  removed, the engine starts from it.

XMP (`U2_GAME=xmp`) keeps a player's changes in `MyU2XMP.ini` and `MyUser.ini` beside the game's own inis, which
the Community Edition ships as its defaults; a game folder without `U2XMP.ini` or `User.ini` (the web's, a fresh
Android one) gets them made from `Default.ini` and `DefUser.ini` on a first start (`Source/Core/Src/UnMisc.cpp`).
The web link preloads `xmp/web/` for XMP, whose `Default.ini` names the WebRTC driver
(`[Engine.Engine] NetworkDevice=WebRTCDrv.WebRTCNetDriver`, and its section `[WebRTCDrv.WebRTCNetDriver]`: no rate
limit, downloads allowed) and answers the first start's question about the master servers
(`[Intro.MegaMonkey] RunOnce=True`). `xmp/Default.ini` differs from the Community Edition's `U2XMP.ini` in
`[Engine.Engine]` `RenderDevice` (`OpenGLDrv.OpenGLRenderDevice`) and `ViewportManager` (`SDL2Drv.SDL2Client`),
`[WinDrv.WindowsClient]` as `[SDL2Drv.SDL2Client]` without DirectInput's `UseJoystick`, and
`[D3DDrv.D3DRenderDevice]` as `[OpenGLDrv.OpenGLRenderDevice]` with the options the shipped section sets
(`DetailTextures`, `HighDetailActors`, `SuperHighDetailActors`, `UseTrilinear`, `UseCompressedLightmaps` True,
`UseVSync` False) at the highest detail (`LevelOfAnisotropy` 16, `DetailTexMipBias` 0; the shipped 1 and 0.8), the
driver's antialiasing off (`NumAASamples=0`) and its cubic lightmap filter on (`UseBicubicLightmaps=True`, the driver's
default; `tools/dev/mkrun-xmp.sh` turns it off in run trees, which are compared with the Community Edition's
Direct3D), and every other option the device reads, its own and `URenderDevice`'s, at its compiled default
(`UseStencil`, `Use16bit`, `Use16bitTextures`, `LowQualityTerrain`, `SkyboxHack`, `ReduceMouseLag`,
`ForceCompression`, `UsePixelShaders`, `UseHardwareGamma` False; `UseVBO`, `UseRenderTargets` True; `TerrainLOD` 0,
`MaxTextureUnits` 8, `AppleVA` 1, `VARSize` 32, `DesiredRefreshRate` 0, `MultisampleHint` 2),
`[ALAudio.ALAudioSubsystem] UseEAX=True` (openal-soft's EAX, every platform), `[Engine.LevelInfo]
PhysicsDetailLevel=PDL_High`, and `[ufront.AutoFOV]` as `Default.ini` has it. The GL4ES device of the web and Android
inis takes the `[OpenGLDrv.OpenGLRenderDevice]` values it has no section of its own for. The other options of the
menus (texture detail, particle density, player and vehicle shadows, detail textures) are at their highest in the
shipped file already.
`xmp/DefUser.ini` is the Community Edition's `User.ini` with LF line endings, the options menu's master detail at
its highest (`[UI.CodeMonkey] MasterDetail=6`, the preset the settings above are), and the game pad's bindings in
`[Engine.Input]` in place of its DirectInput joystick's: `Joy5` to `Joy9`, `Joy11`, `Joy12`, `JoyX`, `JoyY`, `JoyU`,
`JoyV`, and `JoySlider1` empty (BUILD.md "Game pads").

## What differs from the retail game's files

`Default.ini`:

- `[Engine.Engine]`: `RenderDevice`, `GameRenderDevice`, `WindowedRenderDevice` and `Editor3DRenderDevice` are
  `OpenGLDrv.OpenGLRenderDevice` (Android: the first three `GL4ESDrv.GL4ESRenderDevice`); `ViewportManager` is
  `SDL2Drv.SDL2Client`.
- `[WinDrv.WindowsClient]` is `[SDL2Drv.SDL2Client]`, without the DirectInput joystick settings (`UseJoystick`,
  `DeadZoneXYZ`, `DeadZoneRUV`, `InvertVertical`, `ScaleXYZ`, `ScaleRUV`), which SDL2Drv does not have.
  `[SDL2Drv.SDL2Client]` also reads `BorderlessFullscreen` (compiled default True), and the
  game pad's `UseGamepad`, `PadCursorSeconds`, `PadTiltSpeed` and `PadWalkTilt` (True, 2.0, True, 0.5;
  `Source/SDL2Drv/Src/SDL2Client.cpp`, BUILD.md "Game pads"). `WebGLVersion` is read by nothing: an ini the client
  saved (`Unreal2.ini`, XMP's `MyU2XMP.ini`; web or native) may still hold `WebGLVersion=1`.
- `[ufront.AutoFOV]` is the engine's own (`Source/Engine/Src/UnRender.cpp`): `AutoFOV` 0 draws every view with the
  FOV it is given, 1 Hor+ (the horizontal FOV widened or narrowed so the view shows the height of a view of
  `ReferenceAspect`), 2 Hor+ only for viewports wider than `ReferenceAspect` (the default); `ReferenceAspect`
  1.333333. The world and an actor with its own FOV (the first-person weapon and its effects) are widened alike: the
  weapon's effects drawn with the world's FOV are placed by the two FOVs' proportion. An ini without the section runs
  on these values; `-ini:System:[ufront.AutoFOV]:AutoFOV=0` turns it off for one start. With `-UFRONTLOG` the log
  has the mode and a `[AutoFOV]` line for each viewport size and FOV drawn.
- The options menus' settings start at their highest where the retail file has less (the menus: `UIScripts/U2Menus.ui`,
  their setters `U2.CodeMonkey`): `[Engine.LevelInfo] ObjectPoolPrecacheList` has 16 shadow bitmaps (Max Visible
  Shadows); `[SDL2Drv.SDL2Client]` `ShadowResolution=512` (Ultra High), `ShadowCullDistance=4096`,
  `ShadowTraceDistance=2048`, `LightSourceShadows=True`; `[U2.U2GameInfo]` `RagdollDetailLevel=3` (Ragdoll Hits
  Detail High), `MaxRagdollDeaths=5`. `MasterShadowDetail` stays 255 (Custom): the menu's High preset is 3 shadows of
  256 at 1024 and 512. The rest of the two pages (gore, fluid surfaces, actor detail, particle and deco-layer density,
  texture and skin detail, blur shadows) is at its highest in the retail file already.
- `[D3DDrv.D3DRenderDevice]` is left out. The render devices run on their compiled defaults, which an ini section
  `[OpenGLDrv.OpenGLRenderDevice]` or `[GL4ESDrv.GL4ESRenderDevice]` overrides key by key
  (`Source/OpenGLDrv/Src/OpenGLRenderDevice.cpp`, `StaticConstructor`): `UseVBO`, `UseTrilinear`,
  `UseRenderTargets`, `UseBicubicLightmaps` True; `MaxTextureUnits` 8; `LevelOfAnisotropy` 16; `NumAASamples` 4
  (GL4ESDrv 0); `UseBGRAVertexArrays` True (GL4ESDrv False: the driver exchanges red and blue of vertex colours at
  upload, as on a context without BGRA vertex arrays); `UseVSync` False (GL4ESDrv True: no frames the screen never
  shows, on a phone); `UsePixelShaders`, `ForceCompression`, `ReduceMouseLag`, `UseHardwareGamma` False. `UseVSync`
  (the options' VSync box) is the swap interval natively, through SDL, at every mode set; the page paces the web's
  frames. On the web gl4es always builds new fixed-function programs in the
  background, with stand-in programs meanwhile (both games, `Source/GL4ESDrv/Src/GL4ESDrv.cpp`); no ini key reads it.
  `[OpenGL4Drv.OpenGL4RenderDevice]` is the same for that device (`Source/OpenGL4Drv/Src/OpenGL4RenderDevice.cpp`),
  whose `UseOpenGLES=True` asks for an OpenGL ES 3.0 context on the desktop, whose `UseGeneralShader=True` draws every
  pass with the general program and builds no other, and whose `ReduceMouseLag=True` lets every frame wait for the GPU
  before it is shown; its `UseVSync` is True on Android. XMP's set has the section.

`DefUser.ini` is the retail game's file (LF line endings) with the game pad's bindings in `[Engine.Input]` in place of
the retail file's commented-out joystick lines: `Joy1` to `Joy9`, `Joy11`, `Joy12`, `JoyX`, `JoyY`, `JoyU`, `JoyV`
(BUILD.md "Game pads"). The launcher adds those of them a `User.ini` does not have (`Source/SDLLaunch/Src/SDLLaunch.cpp`),
so a game folder whose `User.ini` was made before them gets them, where its `DefUser.ini` is this one (Android, the web).

## Changing them

Edit the native files, then run `tools/dev/sync-android-ini.py` and `tools/dev/sync-web-ini.py`; a difference the
Android or web set needs goes into that script's `DELTAS` (a section the native file does not have: the web
script's `ADDITIONS`). Keep LF line endings (the script refuses a CR) and the files' Latin-1 bytes.
