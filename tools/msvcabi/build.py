#!/usr/bin/env python3
"""The Visual C++ ABI build: the game's DLLs as Visual C++ 7 made them, built with clang.

Each package is its own DLL again (Core.dll, Engine.dll, ...), UNICODE, 4-byte packing, the Microsoft C++ ABI
and the exported names of the original binaries, so a DLL built here can stand in for the shipped one and the
shipped ones (the libraries that exist only as binaries) can load beside it.

  build.py [--llvm <bin dir>] [--out <dir>] [--jobs N] [package ...]

Needs: an LLVM with the x86 target (clang, clang++, lld, llvm-ar, llvm-rc) in --llvm, $U2_LLVM_BIN or PATH; wine's
development files (the Windows and C runtime headers and the i386 import libraries; Ubuntu: libwine-dev).
$U2_WINE_INCLUDE and $U2_WINE_LIB override where those are looked for. No Visual C++, no Windows SDK.

Output: <out>/<Package>.dll and .lib (default out: build-msvcabi). tools/msvcabi/exports.py compares a DLL's
exports with the original's.
"""
import argparse, concurrent.futures, glob, os, re, shutil, subprocess, sys

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
S = lambda *p: os.path.join(REPO, *p)

# name: sources (globs under the repo), includes, defines, the packages it imports from, system import libraries,
# static libraries of this build, image base (the original project's).
# The original MSVC static libraries of the source drop (Karma, FEAST, RoQ, ...): they exist only as binaries, so
# they are read from the drop, $U2_XMP_SOURCES or <work folder>/source-drops/U2XMP_all/depot.
DROP = os.environ.get('U2_XMP_SOURCES', os.path.join(REPO, '..', 'source-drops', 'U2XMP_all', 'depot'))
KARMA = ['Mdt', 'MdtKea', 'MdtBcl', 'Mst', 'McdFrame', 'McdCommon', 'McdPrimitives', 'McdConvex', 'McdConvexCreateHull',
         'MeGlobals', 'MeAssetFactory', 'MeAssetDB', 'MeAssetDBXMLIO', 'MeXML']
ENGINE_INC = ['Source/Core/Inc', 'Source/Engine/Inc', 'Thirdparty/metoolkit/include']

# name: sources (a Visual Studio project's file list, or globs under the repo), includes, defines, the packages it
# imports from, system import libraries, static libraries of this build, libraries of the drop, image base (the
# original project's).
#
# The lists are also the native (CMake) build's: CMakeLists.txt reads them through `build.py --list <Package>`
# (package_sources(..., native=True)), the retail set with 'native_exclude' (file name patterns) taken out and
# 'native_src' (globs) added. NATIVE holds the packages only the native build has.
PACKAGES = {
    'Core': dict(
        vcproj='Source/Core/Src/Core.vcproj',
        retail_src=['Source/Core/Src/UnRetail.cpp'],
        # (natively the POSIX platform layer instead of the Win32 one, and the Unix GUIDs)
        native_exclude=['UnVcWin32.cpp'], native_src=['Source/Core/Src/UnUnix.cpp', 'Source/Core/Src/UnGUID.cpp'],
        inc=['Source/Core/Inc', 'Source/Core/Src', 'Thirdparty/Vorbis/ogg/include', 'Thirdparty/Vorbis/vorbis/include'],
        deps=[], syslibs=['winmm', 'shell32', 'ole32', 'advapi32', 'user32'], static=['vorbis'], base='0x10100000'),
    'Engine': dict(
        vcproj='Source/Engine/Src/Engine.vcproj',
        # XMP's files for classes the retail game does not have (see analysis/layout: no SVehicle, MovieTexture,
        # camera effects, Security, FileLog, GameStats), and its collision octree: retail has the older hash.
        retail_exclude=['UnSVehicle.cpp', 'UnMovie.cpp', 'UnCameraEffects.cpp', 'UnSecurity.cpp', 'AFileLog.cpp',
                        'AGameStats.cpp', 'UnOctree.cpp',
                        # (no stat graphs and no MD5 package checks either: the stock DLL exports neither)
                        'UnStatGraph.cpp', 'UnPackageCheckInfo.cpp',
                        # (the retail ScriptedTexture is a script class: the stock DLL has not even the name)
                        'UnScriptedTexture.cpp',
                        # (no force feedback: the stock DLL imports no IFC23.dll, which the retail game does not ship)
                        'xForceFeedback.cpp',
                        # (no Heckbert quantiser: nothing in the stock DLL calls or exports HeckbertQuantize, and its
                        # allocation tags "Histogram8888"... are not in the stock DLL - the linker dropped it)
                        'palette.cpp',
                        # (no CD key hash: the retail net code has no CD key challenge, and the stock DLL neither
                        # exports GetCDKeyHash/GetCDKeyResponse nor holds their key text; XMP's IpDrv calls them)
                        'UnCDKey.cpp',
                        # (XMP's Community Edition's box against triangle list test, Epic's UT2004 file: the retail
                        # Karma collision is the library's)
                        'KIntersectFunctions.cpp'],
        # (Libraries the XMP Engine links that the retail one does not: Immersion force feedback, RoQ movies.)
        retail_drop_droplibs=['RoQ/Lib/roq.lib', 'IFC/Release/IFC23.lib'],
        # (Sources of what only the retail game has - render iterators, Golem meshes, the old terrain - are in Src/Retail.)
        retail_src=['Source/Engine/Src/Retail/*.cpp'],
        inc=['Source/Engine/Src'] + ENGINE_INC + ['Thirdparty/RoQ/Inc', 'Thirdparty/IFC/Inc', 'Thirdparty/nvTriStrip/include',
             'Thirdparty/nvDXT/Inc', 'Thirdparty/zlib'],
        deps=['Core'], syslibs=['wsock32', 'winmm', 'user32', 'gdi32', 'advapi32', 'ole32'],
        # (The retail Engine.dll imports Golem: GlmLib.dll, ours (the hybrid) or the stock one, same exports.)
        retail_deps=['GlmLib'],
        droplibs=['nvTriStrip/Lib/NvTriStrip.lib'] + [f'metoolkit/lib.rel/win32_single_msvcrt/{k}.lib' for k in KARMA]
                 + ['nvDXT/Lib/nvDXTlib.lib', 'RoQ/Lib/roq.lib', 'IFC/Release/IFC23.lib'],
        static=[], base='0x10300000'),
    'Fire': dict(vcproj='Source/Fire/Src/Fire.vcproj', inc=['Source/Fire/Inc', 'Source/Fire/Src'] + ENGINE_INC,
                 deps=['Core', 'Engine'], syslibs=[], static=[], base='0x10500000'),
    # (XMP's GameSpy master server client and uplink: the retail IpDrv has neither class.)
    'IpDrv': dict(vcproj='Source/IpDrv/Src/IpDrv.vcproj', retail_exclude=['MasterServerClient.cpp', 'MasterServerUplink.cpp'],
                  inc=['Source/IpDrv/Inc', 'Source/IpDrv/Src'] + ENGINE_INC,
                  deps=['Core', 'Engine'], syslibs=['wsock32', 'ws2_32'], static=[], base='0x10700000'),
    'UWeb': dict(vcproj='Source/UWeb/Src/UWeb.vcproj', inc=['Source/UWeb/Inc', 'Source/UWeb/Src', 'Source/IpDrv/Inc'] + ENGINE_INC,
                 deps=['Core', 'Engine', 'IpDrv'], syslibs=[], static=[], base='0x10780000'),
    # The retail game's AI script package: no XMP project, rewritten from the stock DLL (Source/U2AI/Inc/U2AI.h).
    'U2AI': dict(src=['Source/U2AI/Src/*.cpp'], exclude=[], inc=['Source/U2AI/Inc', 'Source/U2AI/Src'] + ENGINE_INC,
                 deps=['Core', 'Engine'], syslibs=[], static=[], base='0x10d00000'),
    # The retail game's dialogue package: no XMP project, to be rewritten from the stock DLL like U2AI.
    'U2Dialog': dict(src=['Source/U2Dialog/Src/*.cpp'], exclude=[],
                     inc=['Source/U2Dialog/Inc', 'Source/U2Dialog/Src', 'Source/UI/Inc', 'Source/Core/Loki', 'Thirdparty/Feast/Inc'] + ENGINE_INC,
                     droplibs=['Feast/Lib/feast_mtdll.lib'],
                     deps=['Core', 'Engine', 'UI'], syslibs=[], static=[], base='0x10e00000'),
    # (Retail's Legend.dll holds other classes than XMP's: the retail build takes Source/Legend/Src/Retail instead.)
    'Legend': dict(vcproj='Source/Legend/Src/Legend.vcproj', inc=['Source/Legend/Inc', 'Source/Legend/Src'] + ENGINE_INC,
                   retail_exclude=['Legend.cpp'], retail_src=['Source/Legend/Src/Retail/*.cpp'],
                   deps=['Core', 'Engine'], syslibs=[], static=[], base='0x10800000'),
    # (The project lists the retail game's breaking glass and particle sprayer, written from its stock DLL: XMP has
    # neither.)
    'ParticleSystems': dict(vcproj='Source/ParticleSystems/Src/ParticleSystems.vcproj',
                            xmp_exclude=['ABreakableGlass.cpp', 'AParticleSprayer.cpp'],
                            inc=['Source/ParticleSystems/Inc', 'Source/ParticleSystems/Src', 'Source/Core/Loki', 'Thirdparty/Feast/Inc'] + ENGINE_INC,
                            deps=['Core', 'Engine'], syslibs=[], static=[], droplibs=['Feast/Lib/feast_mtdll.lib'], base='0x10900000'),
    'UI': dict(vcproj='Source/UI/Src/UI.vcproj', inc=['Source/UI/Inc', 'Source/UI/Src', 'Source/Core/Loki', 'Thirdparty/Feast/Inc'] + ENGINE_INC,
               deps=['Core', 'Engine'], syslibs=[], static=[], droplibs=['Feast/Lib/feast_mtdll.lib'], base='0x10a00000'),
    # (Retail's U2.dll holds other classes than XMP's - its pawns and controllers are script: the retail build
    # takes Source/U2/Src/Retail instead of the project's files.)
    'U2': dict(vcproj='Source/U2/Src/U2.vcproj',
               retail_exclude=['ADeploymentPoint.cpp', 'AIconNode.cpp', 'AU2Pawn.cpp', 'AU2PlayerController.cpp', 'U2.cpp',
                               'UWeaponPanel.cpp'],
               retail_src=['Source/U2/Src/Retail/*.cpp'],
               inc=['Source/U2/Inc', 'Source/U2/Src', 'Source/Core/Loki', 'Source/UI/Inc', 'Source/Legend/Inc', 'Source/ParticleSystems/Inc',
                    'Thirdparty/Feast/Inc'] + ENGINE_INC,
               deps=['Core', 'Engine', 'UI', 'Legend', 'ParticleSystems'], syslibs=[], static=[], base='0x10b00000'),
    # Golem, the retail game's mesh and animation library (GlmLib.dll; retail only). There is no source: it is being
    # rewritten from the stock DLL (<work folder>/analysis/glmlib/MAP.md). Until every function the game reaches is
    # written it is built as a hybrid (GLM_HYBRID): our GlmLib.dll forwards every export to the stock DLL, renamed
    # GlmStock.dll, imports from it what it has not got itself, and at load puts a jump to each function it has
    # written at that function's place in the stock code (Source/GlmLib/Src/GlmHook.cpp).
    'GlmLib': dict(src=['Source/GlmLib/Src/*.cpp'], exclude=[],
                   inc=['Source/GlmLib/Inc', 'Source/GlmLib/Src', 'Thirdparty/Feast/Inc', 'Thirdparty/metoolkit/include'],
                   defines=['GLM_HYBRID=1'], stock_as={'GlmStock': 'GlmLib'},
                   # Third-party code the stock DLL carries is not rewritten but linked: MathEngine Karma from the SDK's
                   # libraries (the stock DLL has these very objects) and FEAST, the script parser. (In the hybrid
                   # build nothing refers to them yet: the stock DLL's own copies run.)
                   droplibs=[f'metoolkit/lib.rel/win32_single_msvcrt/{k}.lib' for k in KARMA] + ['Feast/Lib/feast_mtdll.lib'],
                   deps=[], syslibs=['user32', 'winmm'], static=[], base='0x11000000'),
    # XMP's Community Edition (7710) only: the Vehicles package's C++ (SCar), which the 3239 drop has no DLL or source
    # for; written from CE's Vehicles.dll (image base 0x10000000, Visual C++'s default).
    'Vehicles': dict(src=['Source/Vehicles/Src/*.cpp'], exclude=[], inc=['Source/Vehicles/Inc', 'Source/Vehicles/Src'] + ENGINE_INC,
                     deps=['Core', 'Engine'], syslibs=[], static=[], base='0x10000000'),
    'Window': dict(vcproj='Source/Window/Src/Window.vcproj', inc=['Source/Window/Src', 'Source/Window/Inc'] + ENGINE_INC,
                   defines=['_WIN32_IE=0x0200'], rc='Source/Window/Src/Res/WindowRes.rc',
                   deps=['Core', 'Engine'], syslibs=['comctl32', 'comdlg32', 'user32', 'gdi32', 'shell32', 'advapi32', 'ole32'],
                   static=[], base='0x11000000'),
    # (Natively, XMP's ucc-bin links the whole Editor but its TrueType font import, which renders through GDI.)
    'Editor': dict(vcproj='Source/Editor/Src/Editor.vcproj', native_exclude=['TTFontImport.cpp'],
                   inc=['Source/Editor/Src', 'Source/Editor/Inc', 'Source/Window/Inc'] + ENGINE_INC,
                   defines=['_EDITOR_', '_WIN32_IE=0x0200'],
                   deps=['Core', 'Engine'], syslibs=['user32', 'gdi32'], static=[], droplibs=['Editor/Lib/libexpat.lib'],
                   base='0x10200000'),
    'WinDrv': dict(vcproj='Source/WinDrv/Src/WinDrv.vcproj',
                   inc=['Source/WinDrv/Src', 'Source/WinDrv/Inc', 'Source/Window/Inc', 'Thirdparty/DirectX8/Inc'] + ENGINE_INC,
                   defines=['_WIN32_IE=0x0200'], rc='Source/WinDrv/Src/Res/WinDrvRes.rc',
                   deps=['Window', 'Core', 'Engine'], syslibs=['winmm', 'imm32', 'user32', 'gdi32', 'ole32'], static=[],
                   droplibs=['DirectX8/Lib/dinput8.lib', 'DirectX8/Lib/dxguid.lib', 'DirectX8/Lib/dxerr8.lib'], base='0x11100000'),
    'D3DDrv': dict(vcproj='Source/D3DDrv/Src/D3DDrv.vcproj',
                   inc=['Source/D3DDrv/Src', 'Thirdparty/DirectX8/Inc', 'Thirdparty/RoQ/Inc'] + ENGINE_INC,
                   defines=['_USRDLL', 'D3DDRV_EXPORTS', '_WIN32_IE=0x0200', 'DO_GUARD=1', 'DO_GUARD_SLOW=0', 'DO_CHECK=1',
                            'DO_CHECK_SLOW=0', 'DO_STAT=1', 'DO_STAT_SLOW=0', 'DO_CLOCK=1', 'DO_CLOCK_SLOW=0'],
                   deps=['Core', 'Engine'], syslibs=['user32', 'gdi32', 'winmm', 'advapi32', 'uuid'], static=[],
                   droplibs=['DirectX8/Lib/dxguid.lib', 'DirectX8/Lib/d3d8.lib', 'DirectX8/Lib/dinput8.lib', 'DirectX8/Lib/d3dx8.lib',
                             'RoQ/Lib/roq.lib'], base='0x11200000'),
    'ALAudio': dict(vcproj='Source/ALAudio/Src/ALAudio.vcproj',
                    inc=['Source/ALAudio/Src', 'Source/ALAudio/Inc', 'Thirdparty/OpenAL/Inc', 'Thirdparty/Vorbis/ogg/include',
                         'Thirdparty/Vorbis/vorbis/include'] + ENGINE_INC,
                    defines=['_USRDLL', 'ALAUDIO_EXPORTS', '_WIN32_IE=0x0200'],
                    native_src=['Source/ALAudio/Src/*.cpp'],
                    deps=['Core', 'Engine'], syslibs=['user32', 'winmm'], static=['vorbis'], base='0x11300000'),
    # The programs.
    'UCC': dict(vcproj='Source/UCC/Src/UCC.vcproj', exe='UCC.exe', subsystem='console',
                inc=['Source/UCC/Src', 'Source/Engine/Src'] + ENGINE_INC, defines=['_CONSOLE', '_WIN32_IE=0x0200'],
                deps=['Core'], syslibs=['user32', 'advapi32'], static=['zlib'], base='0x400000'),
    # (retail: with the Karma call trace, -KARMATRACE=<file>, Source/KarmaTrace)
    'Launch': dict(vcproj='Source/Launch/Src/Launch.vcproj', exe='U2XMP.exe', retail_exe='Unreal2.exe', subsystem='windows',
                   retail_src=['Source/KarmaTrace/KarmaTrace.cpp'],
                   inc=['Source/Launch/Src', 'Source/Engine/Src', 'Source/Window/Inc', 'Thirdparty/DirectX8/Inc',
                        'Source/KarmaTrace'] + ENGINE_INC,
                   defines=['_WIN32_IE=0x0200'], rc='Source/Launch/Src/Res/LaunchRes.rc',
                   deps=['Window', 'Core', 'Engine'], syslibs=['comdlg32', 'comctl32', 'user32', 'gdi32', 'shell32', 'advapi32', 'ole32', 'winmm'],
                   static=['zlib'], droplibs=['DirectX8/Lib/dxguid.lib', 'DirectX8/Lib/d3d8.lib', 'DirectX8/Lib/d3dx8.lib', 'DirectX8/Lib/ddraw.lib'],
                   base='0x400000'),
    # Golem standalone (GLM_HYBRID=0): the same sources as one DLL that holds everything itself and loads no
    # GlmStock.dll; every stock export is its own (GlmLib.h). Its own name, so its objects are never mixed with a
    # hybrid build's: GlmLibSA.dll goes into the game as GlmLib.dll (the name the engine imports and
    # LIB_GetLibraryHandle asks for). Karma from the SDK's libraries, FEAST from Source/Feast ($U2_FEAST, as above).
    # (Natively Golem is this standalone set without the hybrid's hooks and forwarders, without the tool stubs,
    # which are bound with MSVC linker pragmas, and without the copy functions only the stock export table needs.)
    'GlmLibSA': dict(src=['Source/GlmLib/Src/*.cpp'], exclude=[],
                     native_exclude=['GlmHook.cpp', 'GlmForward.cpp', 'GlmToolStubs*.cpp', 'GlmStandaloneClasses.cpp'],
                     inc=['Source/GlmLib/Inc', 'Source/GlmLib/Src', 'Thirdparty/Feast/Inc', 'Thirdparty/metoolkit/include'],
                     defines=['GLM_HYBRID=0', 'GLMLIB_API=__declspec(dllexport)'],
                     droplibs=[f'metoolkit/lib.rel/win32_single_msvcrt/{k}.lib' for k in KARMA] + ['Feast/Lib/feast_mtdll.lib'],
                     deps=[], syslibs=['user32', 'winmm'], static=[], base='0x11000000'),
}
STATIC = {
    'vorbis': dict(src=['Thirdparty/Vorbis/ogg/src/*.c', 'Thirdparty/Vorbis/vorbis/lib/*.c'],
                   exclude=['barkmel.c', 'psytune.c', 'tone.c', 'vorbisenc.c', 'misc.c'],
                   inc=['Thirdparty/Vorbis/ogg/include', 'Thirdparty/Vorbis/vorbis/include', 'Thirdparty/Vorbis/vorbis/lib']),
    # Visual C++'s static runtime, for a DLL and for a program (Source/MsvcRt).
    'msvcrt0': dict(src=['Source/MsvcRt/Src/*.c', 'Source/MsvcRt/Src/*.cpp', 'Source/MsvcRt/Src/*.S'],
                    exclude=['ExeCrt.c', 'ExeCrtMain.c', 'ExeCrtWinMain.c'], inc=[]),
    # zlib under its own names (the GCC builds prefix them): UCC and the launcher call compress() themselves.
    'zlib': dict(src=['Thirdparty/zlib/*.c'], exclude=[], inc=['Thirdparty/zlib']),
    'msvcrt0exe': dict(src=['Source/MsvcRt/Src/*.c', 'Source/MsvcRt/Src/*.cpp', 'Source/MsvcRt/Src/*.S'], exclude=['DllCrt.c'], inc=[]),
    # FEAST, the parser library, written again from the drop's feast_mtdll.lib (Source/Feast). The packages that
    # link FEAST take it in place of the drop's library when $U2_FEAST=ours (see FEAST_DROPLIB).
    'feast': dict(src=['Source/Feast/Src/*.cpp'], exclude=[], inc=['Source/Feast/Src', 'Thirdparty/Feast/Inc']),
    # U2Music, the portable player of the game's DirectMusic music (Thirdparty/U2Music, its own CMake natively).
    'u2music': dict(src=['Thirdparty/U2Music/src/*.cpp'], exclude=[], inc=['Thirdparty/U2Music/include', 'Thirdparty/U2Music/src']),
}
# $U2_PORTABLE_MUSIC=1: Engine.dll plays the music with U2Music instead of DirectMusic (Retail/UnMusicScript.cpp),
# for an A/B in the game under wine. (The native build always does, through CMake.)
if os.environ.get('U2_PORTABLE_MUSIC') == '1':
    PACKAGES['Engine'] = dict(PACKAGES['Engine'], static=PACKAGES['Engine']['static'] + ['u2music'],
                              inc=PACKAGES['Engine']['inc'] + ['Thirdparty/U2Music/include'],
                              defines=PACKAGES['Engine'].get('defines', []) + ['U2_PORTABLE_MUSIC=1'])
# The packages only the native build has (CMake, through --list): the SDL2 client, the OpenGL renderer, the SDL2
# launcher (unreal2-bin).
NATIVE = {
    'SDL2Drv': dict(src=['Source/SDL2Drv/Src/*.cpp'], exclude=[], inc=['Source/SDL2Drv/Inc', 'Source/SDL2Drv/Src'] + ENGINE_INC),
    'OpenGLDrv': dict(src=['Source/OpenGLDrv/Src/*.cpp'], exclude=[],
                      inc=['Source/OpenGLDrv/Inc', 'Source/OpenGLDrv/Src', 'Source/OpenGLDrv/Inc/linuxGL'] + ENGINE_INC),
    # The native OpenGL 4.1 / OpenGL ES 3.0 / WebGL 2 renderer.
    'OpenGL4Drv': dict(src=['Source/OpenGL4Drv/Src/*.cpp'], exclude=[],
                       inc=['Source/OpenGL4Drv/Inc', 'Source/OpenGL4Drv/Src'] + ENGINE_INC),
    'SDLLaunch': dict(src=['Source/SDLLaunch/Src/*.cpp'], exclude=[], inc=['Source/SDLLaunch/Src', 'Source/Engine/Src'] + ENGINE_INC),
    # The Editor package's batchexport and exporters (and what loading Editor.u needs: TransBuffer, the BrushBuilder
    # and MaterialFactory natives), for ucc-bin's level export; the rest of the Editor is not built natively.
    'EditorExport': dict(src=['Source/Editor/Src/' + f for f in ('Editor.cpp', 'UBatchExportCommandlet.cpp', 'UnEdExp.cpp',
                                                                 'UnEdTran.cpp', 'UBrushBuilder.cpp', 'UnEdFact.cpp',
                                                                 'UnParams.cpp', 'UnPrefab.cpp', 'UnEdCnst.cpp',
                                                                 'UnEditorExport.cpp')],
                         exclude=[], inc=['Source/Editor/Src', 'Source/Editor/Inc'] + ENGINE_INC),
    # The GL4ES binding of OpenGLDrv (Android and the web).
    'GL4ESDrv': dict(src=['Source/GL4ESDrv/Src/*.cpp'], exclude=[],
                     inc=['Source/GL4ESDrv/Inc', 'Source/OpenGLDrv/Inc', 'Source/OpenGLDrv/Inc/linuxGL'] + ENGINE_INC),
    # The web's network driver: the game's packets over the page's WebRTC data channels (vendor/glue's ue_net_*).
    'WebRTCDrv': dict(src=['Source/WebRTCDrv/Src/*.cpp'], exclude=[],
                      inc=['Source/WebRTCDrv/Inc', 'Source/WebRTCDrv/Src', 'vendor/glue'] + ENGINE_INC),
}


def package_sources(spec, retail, native=False):
    """The sources of one package: a Visual Studio project's own list (with the retail changes when retail), or
    the globs of 'src'. native: the native build's set ('native_exclude' out, 'native_src' in), of the retail game
    when retail, else of XMP."""
    import fnmatch
    if 'vcproj' in spec:
        # The project's own list: the Src folders hold files no project builds.
        proj = S(spec['vcproj'])
        text = open(proj, errors='replace').read()
        names = re.findall(r'<File\s+RelativePath="([^"]+\.(?:cpp|c))"', text, re.I)
        files = [os.path.normpath(os.path.join(os.path.dirname(proj), n.replace('\\', '/'))) for n in names]
        missing = [f for f in files if not os.path.exists(f)]
        if missing:
            sys.exit('build.py: in the project, not in the tree: ' + ' '.join(missing))
        # Files of the retail game's version that no XMP project lists, and XMP files for what retail has not; the
        # retail game's files a project lists that XMP has not.
        if retail:
            drop = set(spec.get('retail_exclude', []))
            files = [f for f in files if os.path.basename(f) not in drop]
            for g in spec.get('retail_src', []):
                files += sorted(glob.glob(S(g)))
        else:
            drop = set(spec.get('xmp_exclude', []))
            files = [f for f in files if os.path.basename(f) not in drop]
    else:
        files = []
        for g in spec['src']:
            files += sorted(glob.glob(S(g)))
        files = [f for f in files if os.path.basename(f) not in spec['exclude']]
    if native:
        files = [f for f in files if not any(fnmatch.fnmatch(os.path.basename(f), p) for p in spec.get('native_exclude', []))]
        for g in spec.get('native_src', []):
            files += [f for f in sorted(glob.glob(S(g))) if f not in files]
    return files


def native_list(name, retail=True):
    """--list: what the native build (CMakeLists.txt) needs of one package, a line each: 'src <file>' (the sources),
    'inc <dir>' (the include folders), 'dep <file>' and 'glob <pattern>' (what makes CMake read the lists again).
    retail: the retail game's set; else XMP's (--xmp)."""
    spec = NATIVE.get(name) or PACKAGES.get(name) or STATIC.get(name)
    if not spec:
        sys.exit(f'build.py: --list: no package {name}')
    out = [f'src {f}' for f in package_sources(spec, retail, native=True)]
    out += [f'inc {S(i)}' for i in spec['inc']]
    out += [f'dep {S(spec["vcproj"])}'] if 'vcproj' in spec else []
    out += [f'glob {S(g)}' for g in spec.get('src', []) + (spec.get('retail_src', []) if retail else [])
            + spec.get('native_src', [])]
    return out
# The drop's FEAST library, and the switch to ours: Source/Feast (STATIC 'feast') is linked into every package whose
# droplibs name it (UI, U2Dialog, ParticleSystems, GlmLib); U2_FEAST=stock links the drop's library instead.
# (Ours is the default: identical output to the stock library on every expression and condition of
# the game, and the retail game runs the five goals with it.)
FEAST_DROPLIB = 'Feast/Lib/feast_mtdll.lib'
FEAST_OURS = os.environ.get('U2_FEAST', 'ours').lower() == 'ours'


def find_tool(name, llvm):
    p = os.path.join(llvm, name) if llvm else shutil.which(name)
    if not p or not os.path.exists(p):
        sys.exit(f'build.py: no {name} (give --llvm <bin dir> or set U2_LLVM_BIN)')
    return p


class Build:
    def __init__(self, o):
        self.out = os.path.abspath(o.out)
        self.jobs = o.jobs
        self.retail = o.retail
        self.game = os.environ.get('U2_RETAIL_GAME', os.path.join(REPO, '..', 'retail'))
        # XMP: $U2_XMP_GAME (a game folder: the Community Edition's Game) links each package this build has not made
        # against that game's own DLL, so one DLL of ours can be built and tried in that game by itself.
        self.xmp_game = None if self.retail else os.environ.get('U2_XMP_GAME')
        if self.xmp_game:
            self.game = self.xmp_game
        llvm = o.llvm or os.environ.get('U2_LLVM_BIN')
        self.cc, self.cxx = find_tool('clang', llvm), find_tool('clang++', llvm)
        self.ar = find_tool('llvm-ar', llvm)
        self.rc = find_tool('llvm-rc', llvm)
        self.dlltool = find_tool('llvm-dlltool', llvm)
        # lld is one program that links COFF when it is called lld-link.
        lld = find_tool('lld', llvm)
        os.makedirs(os.path.join(self.out, 'tools'), exist_ok=True)
        self.link = os.path.join(self.out, 'tools', 'lld-link')
        if os.path.realpath(self.link) != os.path.realpath(lld):
            if os.path.lexists(self.link):
                os.remove(self.link)
            os.symlink(lld, self.link)
        res = subprocess.check_output([self.cc, '-print-resource-dir'], text=True).strip()
        winc = os.environ.get('U2_WINE_INCLUDE', '/usr/include/wine/wine')
        self.wlib = os.environ.get('U2_WINE_LIB', '/usr/lib/x86_64-linux-gnu/wine/i386-windows')
        self.winc = [os.path.join(winc, 'windows'), os.path.join(winc, 'msvcrt')]
        for d in (os.path.join(winc, 'windows'), self.wlib):
            if not os.path.isdir(d):
                sys.exit(f'build.py: {d} not found (wine development files; U2_WINE_INCLUDE / U2_WINE_LIB)')
        self.common = [
            '--target=i686-pc-windows-msvc', '-fms-extensions', '-fms-compatibility', '-fms-compatibility-version=13.00',
            '-fpack-struct=4',                       # /Zp4
            '-fno-strict-aliasing', '-O2', '-w', '-ferror-limit=0',
            # this may be NULL: the engine calls members through null pointers and tests this inside them
            # (AActor::IsOwnedBy from the octree's line check).
            '-fno-delete-null-pointer-checks',
            '-nostdinc', '-isystem', os.path.join(res, 'include'),
            '-isystem', os.path.join(winc, 'msvcrt'), '-isystem', os.path.join(winc, 'windows'),
            '-D_MSVCR_VER=0',                        # msvcrt.dll, not the universal C runtime
            '-DWINE_UNICODE_NATIVE',                 # wine's WCHAR is wchar_t
            '-D_WINDOWS', '-DNDEBUG', '-DUNICODE', '-D_UNICODE', '-DWIN32', '-D_X86_',
            '-D_WIN32_IE=0x0400', '-D_WIN32_WINDOWS=0x0410', '-D_WIN32_WINNT=0x0500',
        ]
        # A destructor's last writes stay: the engine reads members of objects it has already destroyed (an array's
        # count after ~FArray, at the exit purge). clang removes such writes from version 22 on, and has the switch
        # from then on.
        if subprocess.run([self.cxx, '-fno-lifetime-dse', '-fsyntax-only', '-x', 'c++', os.devnull],
                          capture_output=True).returncode == 0:
            self.common.append('-fno-lifetime-dse')
        if self.retail:
            # The retail game (U2_RETAIL), in the stock DLLs' binary layout and names (U2_STOCK_ABI: Core's UnBuild.h).
            self.common += ['-DU2_RETAIL=1', '-DU2_STOCK_ABI=1']
            # Floating point on the x87 unit, as Visual C++ 7 compiled the retail game: with SSE a product or sum is
            # rounded at every step, and numbers the game computes (a terrain layer's matrix) come out a last digit
            # off the stock DLLs'. $U2_RETAIL_SSE=1 builds with SSE all the same.
            if not os.environ.get('U2_RETAIL_SSE'):
                self.common += ['-mno-sse', '-mno-sse2']
        self.cxxflags = [
            '-std=gnu++14', '-Xclang', '-fno-wchar',  # wchar_t is unsigned short (no /Zc:wchar_t), Source/MsvcRt/Inc/Vc7.h
            '-fdelayed-template-parsing', '-fexceptions', '-fcxx-exceptions', '-fno-sized-deallocation',
            '-ftemplate-depth=8192',                 # FEAST walks every line number of its node headers in templates
            '-fasync-exceptions',                    # /EHa: catch(...) takes access violations too, which is what unguard records
            '-include', S('Source/MsvcRt/Inc/Vc7.h'),
        ]

    def sources(self, spec):
        return package_sources(spec, self.retail)

    def stale(self, obj, src):
        dep = obj + '.d'
        if not os.path.exists(obj) or not os.path.exists(dep):
            return True
        t = os.path.getmtime(obj)
        names = open(dep, errors='replace').read().replace('\\\n', ' ').split()[1:]
        return any((not os.path.exists(n)) or os.path.getmtime(n) > t for n in names + [__file__])

    def compile(self, name, spec, defines):
        objdir = os.path.join(self.out, 'obj', name)
        os.makedirs(objdir, exist_ok=True)
        jobs, objs = [], []
        import fnmatch
        only = getattr(self, 'files', None)
        for src in self.sources(spec):
            # (--files: only the sources named, and nothing is linked afterwards.)
            if only and not any(fnmatch.fnmatch(os.path.basename(src), p) for p in only):
                continue
            obj = os.path.join(objdir, os.path.basename(src) + '.obj')
            objs.append(obj)
            if not self.stale(obj, src):
                continue
            cxx = src.endswith('.cpp')
            if src.endswith('.S'):
                jobs.append((src, [self.cc, '--target=i686-pc-windows-msvc', '-c', src, '-o', obj, '-MD', '-MF', obj + '.d']))
                continue
            cmd = [self.cxx if cxx else self.cc] + self.common + (self.cxxflags if cxx else [])
            cmd += ['-I' + S(i) for i in spec['inc']] + ['-D' + d for d in defines]
            cmd += ['-MD', '-MF', obj + '.d', '-c', src, '-o', obj]
            jobs.append((src, cmd))
        failed = []
        def run(job):
            r = subprocess.run(job[1], capture_output=True, text=True)
            if r.returncode:
                failed.append(job[0])
                sys.stderr.write(r.stderr)
        with concurrent.futures.ThreadPoolExecutor(self.jobs) as ex:
            list(ex.map(run, jobs))
        if failed:
            sys.exit(f'build.py: {name}: {len(failed)} of {len(jobs)} files failed: ' + ' '.join(os.path.basename(f) for f in sorted(failed)))
        if only:
            print(f'{name}: {len(objs)} files named by --files are compiled ({len(jobs)} just now); nothing is linked')
            sys.exit(0)
        return objs, len(jobs)

    def static(self, name):
        lib = os.path.join(self.out, name + '.lib')
        objs, n = self.compile(name, STATIC[name], [])
        if n or not os.path.exists(lib):
            if os.path.exists(lib):
                os.remove(lib)
            subprocess.check_call([self.ar, 'rcs', lib] + objs)
        return lib

    def import_libs(self):
        # An import library per Source/MsvcRt/*.def.
        libs = []
        for d in sorted(glob.glob(S('Source/MsvcRt/*.def'))):
            lib = os.path.join(self.out, os.path.splitext(os.path.basename(d))[0] + '.lib')
            if not os.path.exists(lib) or os.path.getmtime(lib) < os.path.getmtime(d):
                subprocess.check_call([self.link, '/lib', '/nologo', '/machine:x86', '/def:' + d, '/out:' + lib])
            libs.append(lib)
        return libs

    def stock_import_lib(self, name, lib, as_name=None):
        # An import library for one of the retail game's own DLLs, from its export table. (as_name: the file name
        # the DLL is loaded under, when a package links against a renamed copy of it: 'stock_as' in its entry.)
        dll = os.path.join(self.game, 'System', name + '.dll')
        if os.path.exists(lib) and os.path.getmtime(lib) >= os.path.getmtime(dll):
            return
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import exports
        d = lib[:-4] + '.def'
        open(d, 'w').write(f'LIBRARY {as_name or name}.dll\nEXPORTS\n' + ''.join(n + '\n' for n in sorted(exports.PE(dll).exports())))
        subprocess.check_call([self.dlltool, '-m', 'i386', '-k', '-d', d, '-l', lib, '-D', (as_name or name) + '.dll'])

    def vtable_dump(self, name, header, classes, out, ns=None):
        asked_all = list(classes)
        q = ns + '::' if ns else ''        # (--namespace: the classes are that namespace's)
        """The virtual function tables the headers give to the named classes, as clang lays them out: a file
        that includes <header> with <name>'s options and calls each class's destructor through its table, compiled
        with -fdump-vtable-layouts (no linking). Classes the header does not declare, or whose destructor is no
        virtual or not public, are left out; returns the classes that were asked."""
        spec = PACKAGES[name]
        defines = [f'{name.upper()}_API=__declspec(dllexport)'] + [f'{d.upper()}_API=__declspec(dllimport)' for d in spec['deps']]
        defines += spec.get('defines', [])
        os.makedirs(os.path.dirname(out), exist_ok=True)
        src = out + '.cpp'
        classes = list(classes)
        for attempt in range(12):
            open(src, 'w').write(f'#include "{header}"\n' + ''.join(f'void RetailVt_{c}( {q}{c}* p ) {{ p->~{c}(); }}\n' for c in classes))
            cmd = [self.cxx] + self.common + self.cxxflags + ['-I' + S(i) for i in spec['inc']] + ['-D' + d for d in defines]
            cmd += ['-Xclang', '-fdump-vtable-layouts', '-emit-llvm', '-c', src, '-o', os.devnull, '-ferror-limit=0']
            r = subprocess.run(cmd, capture_output=True, text=True, errors='replace')
            bad = {int(m.group(1)) for m in re.finditer(re.escape(src) + r':(\d+):\d+: error', r.stderr)}
            if not bad:
                if r.returncode:
                    sys.stderr.write(r.stderr); sys.exit(f'build.py: the table dump of {header} did not compile')
                break
            classes = [c for i, c in enumerate(classes) if i + 2 not in bad]
        open(out, 'w').write(r.stdout)
        # A second file gives the tables with the functions' full (mangled) names, so signatures are compared too:
        # a class derived from each class with a constructor of its own, whose table (the class's, as nothing is
        # redefined) lands in the LLVM text. Classes that cannot be derived from this way keep the name-only check.
        src2, ll = out + '.ctor.cpp', out + '.ll'
        derived = list(asked_all)		# (also the classes the destructor could not probe: interfaces without a virtual one)
        for attempt in range(12):
            open(src2, 'w').write(f'#include "{header}"\n' + ''.join(
                f'struct RetailVt_{c} : {q}{c} {{ RetailVt_{c}(); }}; RetailVt_{c}::RetailVt_{c}() {{}}\n' for c in derived))
            cmd = [self.cxx] + self.common + self.cxxflags + ['-I' + S(i) for i in spec['inc']] + ['-D' + d for d in defines]
            cmd += ['-S', '-emit-llvm', src2, '-o', ll, '-ferror-limit=0', '-O0']
            r = subprocess.run(cmd, capture_output=True, text=True, errors='replace')
            bad = {int(m.group(1)) for m in re.finditer(re.escape(src2) + r':(\d+):\d+: error', r.stderr)}
            if not bad:
                if r.returncode:
                    sys.stderr.write(r.stderr[-3000:]); print('build.py: no signature comparison (the second table file did not compile)')
                    if os.path.exists(ll):
                        os.remove(ll)
                break
            derived = [c for i, c in enumerate(derived) if i + 2 not in bad]
        return classes

    def record(self, name, header, cls):
        """Prints where our headers put the members of one class (clang's record layout: offset and declaration of
        every member, base classes included), with <name>'s options. For classes that have no script variables,
        whose retail layout has to be read from the stock code."""
        spec = PACKAGES[name]
        defines = [f'{name.upper()}_API=__declspec(dllexport)'] + [f'{d.upper()}_API=__declspec(dllimport)' for d in spec['deps']]
        defines += spec.get('defines', [])
        src = os.path.join(self.out, 'layout', 'record-' + cls + '.cpp')
        os.makedirs(os.path.dirname(src), exist_ok=True)
        open(src, 'w').write(f'#include "{header}"\nint RecordSize = sizeof({cls});\n')
        cmd = [self.cxx] + self.common + self.cxxflags + ['-I' + S(i) for i in spec['inc']] + ['-D' + x for x in defines]
        cmd += ['-fsyntax-only', '-Xclang', '-fdump-record-layouts', src]
        r = subprocess.run(cmd, capture_output=True, text=True, errors='replace')
        blocks = r.stdout.split('*** Dumping AST Record Layout')
        mine = [b for b in blocks if re.search(r'^\s+0 \| (class|struct) ' + re.escape(cls) + r'$', b, re.M)]
        if not mine:
            sys.stderr.write(r.stderr[-3000:]); sys.exit(f'build.py: no layout of {cls}')
        for line in mine[-1].strip().split('\n'):
            m = re.match(r'\s*(\d+)(:\S+)? \|(\s+)(.*)', line)
            if m and len(m.group(3)) <= 3:      # (the class's own members and its bases, not what is inside them)
                print(f'{int(m.group(1)):6} {int(m.group(1)):#6x}{m.group(2) or "":6}{m.group(3)}{m.group(4)}')
            elif m:
                continue
            else:
                print(line)
        return 0

    def layout_check(self, name, header, dump, only=None):
        """The data layout the headers give against a layout dump of the running game (ucc layoutdump): for every
        native class of the dump, its size and the offset of each of its own variables, as compile-time checks in
        a file that includes <header> with <name>'s options. Nothing is linked. Returns 1 when something differs."""
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import layout
        spec = PACKAGES[name]
        defines = [f'{name.upper()}_API=__declspec(dllexport)'] + [f'{d.upper()}_API=__declspec(dllimport)' for d in spec['deps']]
        defines += spec.get('defines', [])
        d = layout.load(dump)
        alias = {}
        for line in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'layout-aliases.txt')):
            if '=' in line and not line.startswith('#'):
                k, v = line.split('=', 1); alias[k.strip()] = v.strip()
        def cpp(path):
            n, cur = path.split('.')[-1], path
            while cur in d:
                if cur == 'Engine.Actor':
                    return 'A' + n
                cur = d[cur]['super']
            return 'U' + n
        src = os.path.join(self.out, 'layout', os.path.basename(header) + '.cpp')
        os.makedirs(os.path.dirname(src), exist_ok=True)
        # Private members are checked too: the checks see the classes with every member public.
        lines, what = ['#define private public', '#define protected public', f'#include "{header}"'], {}
        for path in sorted(d):
            c = d[path]
            if c['kind'] != 'C' or not c['native'] or (only and path.split('.')[0] not in only):
                continue
            n = cpp(path)
            what[len(lines) + 1] = (n, None, c['size']); lines.append(f'static_assert( sizeof({n})=={c["size"]}, "" );')
            for p in sorted(c['props'], key=lambda p: p['off']):
                # (ObjectInternal, ExecVtbl, vfOut and vfExec are the script's stand-ins for function table pointers.)
                if p['type'] != 'BoolProperty' and p['name'] not in ('ObjectInternal', 'ExecVtbl', 'vfOut', 'vfExec'):
                    what[len(lines) + 1] = (n, p['name'], p['off'])
                    lines.append(f'static_assert( __builtin_offsetof({n},{alias.get(n + "." + p["name"], p["name"])})=={p["off"]}, "" );')
        open(src, 'w').write('\n'.join(lines) + '\n')
        cmd = [self.cxx] + self.common + self.cxxflags + ['-I' + S(i) for i in spec['inc']] + ['-D' + x for x in defines]
        cmd += ['-fsyntax-only', src, '-ferror-limit=0', '-Wno-invalid-offsetof', '-Wno-keyword-macro']
        r = subprocess.run(cmd, capture_output=True, text=True, errors='replace')
        err = r.stderr.split('\n')
        bad, undeclared, classes = {}, set(), {n for n, m, v in what.values()}
        for i, line in enumerate(err):
            m = re.match(re.escape(src) + r':(\d+):\d+: error: (.*)', line)
            if not m:
                # (A fatal error - a header that is not found - stops the compiler before any check is made.)
                if ': fatal error: ' in line or (': error: ' in line and src not in line):
                    sys.stderr.write(r.stderr); sys.exit(f'build.py: {header} did not compile for the layout check')
                continue
            n, member, want = what[int(m.group(1))]
            msg = m.group(2)
            if 'undeclared identifier' in msg or 'unknown type name' in msg or 'incomplete type' in msg:
                undeclared.add(n)
            elif 'static assertion failed' in msg:
                got = next((g.group(1) for l in err[i + 1:i + 8] for g in [re.search(r"evaluates to '(\d+) == \d+'", l)] if g), '?')
                bad.setdefault(n, []).append((want, f'{member or "(size)":28} retail {want:5}   ours {got}'))
            elif 'no member named' in msg:
                bad.setdefault(n, []).append((want, f'{member:28} retail {want:5}   ours: no such member'))
            else:
                bad.setdefault(n, []).append((want, f'{member or "(size)":28} retail {want:5}   ours: {msg[:60]}'))
        for n in sorted(bad):
            if n in undeclared:
                continue
            rows = sorted(bad[n])
            print(f'{n}:')
            for want, text in rows[:6]:
                print('   ' + text)
            if len(rows) > 6:
                print(f'   ... and {len(rows) - 6} more')
        differ = len([n for n in bad if n not in undeclared])
        print(f'{len(classes) - len(undeclared) - differ} native classes laid out as in the game, {differ} that differ, '
              f'{len(undeclared)} the header does not declare')
        return 1 if differ else 0

    def package(self, name):
        spec = PACKAGES[name]
        defines = [f'{name.upper()}_API=__declspec(dllexport)'] + [f'{d.upper()}_API=__declspec(dllimport)' for d in spec['deps']]
        defines += spec.get('defines', [])
        objs, n = self.compile(name, spec, defines)
        exe = spec.get('exe')
        if exe and self.retail:
            exe = spec.get('retail_exe', exe)       # the retail game's launcher is Unreal2.exe
        dll = os.path.join(self.out, exe or name + '.dll')
        libs = [self.static(s) for s in spec['static']] + [self.static('msvcrt0exe' if exe else 'msvcrt0')] + self.import_libs()
        for d in spec['deps'] + (spec.get('retail_deps', []) if self.retail else []):
            lib = os.path.join(self.out, d + '.lib')
            if (self.retail or self.xmp_game) and not os.path.exists(os.path.join(self.out, d + '.dll')):
                self.stock_import_lib(d, lib)
            libs.append(lib)
        for alias, stock in spec.get('stock_as', {}).items():
            lib = os.path.join(self.out, alias + '.lib')
            self.stock_import_lib(stock, lib, alias)
            libs.append(lib)
        if FEAST_DROPLIB in spec.get('droplibs', []):
            # FEAST: ours or the drop's ($U2_FEAST). A DLL linked with the other one is linked again: the choice is
            # kept in <out>/<name>.feast (none: the drop's, the only one before the switch).
            stamp = os.path.join(self.out, name + '.feast')
            choice = 'ours' if FEAST_OURS else 'stock'
            if (open(stamp).read().strip() if os.path.exists(stamp) else 'stock') != choice and os.path.exists(dll):
                os.remove(dll)
            if not os.path.exists(stamp) or open(stamp).read().strip() != choice:
                open(stamp, 'w').write(choice + '\n')
            if FEAST_OURS:
                spec = dict(spec, droplibs=[l for l in spec['droplibs'] if l != FEAST_DROPLIB])
                libs.append(self.static('feast'))
        libs += [os.path.join(DROP, l) for l in spec.get('droplibs', [])
                 if not (self.retail and l in spec.get('retail_drop_droplibs', []))]
        libs += [os.path.join(self.wlib, f'lib{l}.a') for l in spec['syslibs'] + ['msvcrt', 'kernel32', 'ntdll']]
        if 'rc' in spec:
            # The package's resources (dialogs, icons, strings), with wine's headers for the resource compiler.
            res, rc = os.path.join(self.out, name + '.res'), S(spec['rc'])
            if not os.path.exists(res) or os.path.getmtime(res) < os.path.getmtime(rc):
                cmd = [self.rc, '/nologo', '/DUNICODE', '/D_WIN32'] + ['/I' + i for i in self.winc + [S('Source/MsvcRt/Inc'), os.path.dirname(rc)] + [S(i) for i in spec['inc']]]
                r = subprocess.run(cmd + ['/fo' + res, rc], capture_output=True, text=True)
                if r.returncode:
                    sys.stderr.write((r.stdout + r.stderr)[-3000:])
                    sys.exit(f'build.py: {name}: resources did not compile')
            objs = objs + [res]
        if n or not os.path.exists(dll) or any(os.path.getmtime(l) > os.path.getmtime(dll) for l in libs):
            if exe:
                kind = ['/subsystem:' + spec['subsystem'],
                        '/entry:' + ('mainCRTStartup' if spec['subsystem'] == 'console' else 'WinMainCRTStartup')]
                if self.retail:
                    # The retail game's programs have a 2 MB stack (XMP's have the default megabyte): loading a
                    # level recurses deeper than one megabyte holds.
                    kind.append('/stack:0x200000')
            else:
                kind = ['/dll', '/entry:_DllMainCRTStartup@12', '/implib:' + os.path.join(self.out, name + '.lib')]
            cmd = [self.link, '/nologo', '/machine:x86', '/base:' + spec['base'], '/out:' + dll, '/opt:ref'] + kind + [
                   '/nodefaultlib',  # the drop's libraries name Visual C++'s own (msvcrt.lib, msvcprt.lib, uuid.lib, ...)
                   '/safeseh:no', '/errorlimit:0', '/map:' + os.path.join(self.out, name + '.map')]    # (no SEH table: the import libraries are GNU-made, and Visual C++ 7 wrote none either)
            cmd += objs + libs
            r = subprocess.run(cmd, capture_output=True, text=True)
            if not r.returncode:
                # A static variable of an inline function of an exported class is exported, with the number of its
                # block in its name ("?DefaultClient@?1??GetDefaultSettings@UClient@@..."). clang counts blocks one
                # higher than Visual C++ 7 did, so each such export is also given under the number Visual C++ 7
                # would have used, which is the name the original binaries import.
                import re
                sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
                import exports
                alias = []
                for sym in sorted(exports.PE(dll).exports()):
                    m = re.match(r"(\?\w+@\?)(\d)(\?\?.*)$", sym)
                    if m and int(m.group(2)) > 1:
                        alias.append('/export:%s%d%s=%s,DATA' % (m.group(1), int(m.group(2)) - 1, m.group(3), sym))
                if alias:
                    rsp = os.path.join(self.out, name + '.exports.rsp')
                    open(rsp, 'w').write('\n'.join('"%s"' % x for x in alias) + '\n')
                    r = subprocess.run(cmd + ['@' + rsp], capture_output=True, text=True)
            if r.returncode:
                # (The drop's libraries carry Visual C++ 7 debug sections, which lld only warns about.)
                errs = '\n'.join(l for l in r.stderr.split('\n') if 'ignoring section .debug$' not in l)
                # (The whole output goes to <out>/<name>.link.txt; the screen gets its end.)
                open(os.path.join(self.out, name + '.link.txt'), 'w').write(errs)
                sys.stderr.write(errs[-20000:])
                sys.stderr.write(f'\n(the whole linker output: {os.path.join(self.out, name + ".link.txt")})\n')
                sys.exit(f'build.py: {name}.dll did not link')
        print(f'{os.path.basename(dll)}: {n} files compiled, {os.path.getsize(dll)} bytes')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--llvm'); ap.add_argument('--out', default=S('build-msvcabi'))
    ap.add_argument('--jobs', type=int, default=os.cpu_count())
    ap.add_argument('--retail', action='store_true',
                    help="the retail Unreal II layout (U2_RETAIL, U2_STOCK_ABI): out is build-retail, and a package that is not built "
                         "here is linked from the retail game's own DLL ($U2_RETAIL_GAME or <work folder>/retail)")
    ap.add_argument('--vtables', nargs=2, metavar=('HEADER', 'DLL'),
                    help="no build: compare the virtual function tables the headers give (clang's layout of the classes "
                         "<HEADER> declares, compiled with the options of the one package named) with the tables of "
                         "the same classes in <DLL>, e.g. --retail --vtables Engine.h <retail>/System/Engine.dll Fire")
    ap.add_argument('--layout', nargs=2, metavar=('HEADER', 'DUMP'),
                    help="no build: compare the data layout the headers give (size and variable offsets of the classes "
                         "<HEADER> declares, with the options of the one package named) with a layout dump of the running "
                         "game (ucc layoutdump), e.g. --retail --layout Engine.h <work>/analysis/layout/layout-retail.txt Fire")
    ap.add_argument('--files', help="compile only these sources of the package (file names or patterns, comma separated, "
                                    "e.g. --files 'UnTerrain*.cpp,UnRender.cpp'); nothing is linked")
    ap.add_argument('--namespace', help='with --vtables: the classes are in this C++ namespace (Golem: GLM)')
    ap.add_argument('--record', nargs=2, metavar=('HEADER', 'CLASS'),
                    help="no build: where the headers put the members of one class (offsets), with the options of the "
                         "one package named, e.g. --retail --record Engine.h UViewport Fire")
    ap.add_argument('--only', help='with --layout: only the classes of these script packages (comma separated)')
    ap.add_argument('--show', metavar='CLASS', help='with --vtables: both tables of one class, side by side')
    ap.add_argument('--list', action='store_true',
                    help="no build, no tools needed: print the native (CMake) build's sources and include folders of "
                         "the packages named (U2_RETAIL without U2_STOCK_ABI), as CMakeLists.txt reads them")
    ap.add_argument('--xmp', action='store_true',
                    help="with --list: XMP's sets (the projects' own lists with the native platform files), not the "
                         "retail game's")
    ap.add_argument('packages', nargs='*')
    o = ap.parse_args()
    if o.list:
        for name in o.packages:
            print('\n'.join(native_list(name, retail=not o.xmp)))
        return
    if o.retail and o.out == S('build-msvcabi'):
        o.out = S('build-retail')
    b = Build(o)
    b.files = o.files.split(',') if o.files else None
    if o.record:
        sys.exit(b.record(o.packages[0], o.record[0], o.record[1]))
    if o.layout:
        sys.exit(b.layout_check(o.packages[0], o.layout[0], o.layout[1], set(o.only.split(',')) if o.only else None))
    if o.vtables:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import vtables
        header, dll = o.vtables
        vtables.set_namespace(o.namespace)
        stock = vtables.tables(dll)
        out = os.path.join(o.out, 'vtables', os.path.splitext(os.path.basename(dll))[0] + '.txt')
        asked = sorted({c.split(':')[0] for c in stock})
        probed = b.vtable_dump(o.packages[0], header, asked, out, o.namespace)
        sys.exit(vtables.check(out, stock, probed, asked, o.show))
    for name in o.packages or list(PACKAGES):
        b.package(name)


if __name__ == '__main__':
    main()
