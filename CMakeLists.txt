#=============================================================================
# engine-u2 -- the native build of Legend's Unreal II engine for one of two games (U2_GAME): xmp, Unreal II XMP
# (eXpanded MultiPlayer, the game of the source drop: Epic engine build 2226, package version 126), or retail,
# Unreal II: The Awakening, the retail single-player game (Epic engine build 829 with Legend's changes, package
# version 110), from the source that replaces the retail game's DLLs.
#
# retail defines U2_RETAIL: the retail game's data, scripts and behaviour, without the stock binary layout
# (U2_STOCK_ABI, which only tools/msvcabi/build.py, the wine build, defines). xmp leaves it undefined: the #else
# branches, XMP's own code. The file lists are build.py's (cmake/U2Package.cmake; --xmp for XMP's).
#
# Linux (32 and 64 bits, the presets), Windows (32 and 64 bits, MinGW-w64 cross: the windows presets, through the
# if(MINGW) arms of engine-ut2004), Android (the Gradle project in Android/, through the if(ANDROID) arms of
# engine-ut2004) and the web (the wasm presets, through the if(EMSCRIPTEN) arms of engine-ut2004).
#=============================================================================

cmake_minimum_required(VERSION 3.21)
list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake)

project(Unreal2 C CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)          # gnu++14
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE "RelWithDebInfo" CACHE STRING "" FORCE)
endif()

#-----------------------------------------------------------------------------
# Options
#-----------------------------------------------------------------------------

option(UE_ALLOW_64BIT "Build x86_64 instead of demoting to -m32 (32-bit is the default)" OFF)
option(UE_FPMATH_SSE "32-bit x86 only: -msse2 -mfpmath=sse, the control arm for 64-bit comparisons (the native-sse preset)" OFF)
option(UE_ANDROID_ARM64_NOSIMD "Android arm64-v8a only, for the emulator: -march=armv8-a+nosimd for every module (the emulator's ARM translation lacks the scalar SIMD float-to-integer conversions); Gradle's -Parm64NoSimd. Device builds leave it off" OFF)
option(UE_WEB_PERF "Emscripten: the shipping build (-O3, no assertions, no debug information; the wasm-perf preset)" OFF)
option(UE_WEB_DEBUG "Emscripten: -O0 (the wasm-debug preset)" OFF)
option(U2_KARMA_TRACE "unreal2-bin traces the calls the engine and Golem make into Karma (-KARMATRACE=<file>; Source/KarmaTrace, tools/test/karma-trace)" OFF)

# The game: xmp (Unreal II XMP: u2xmp-bin, U2XMP.ini) or retail (the single-player game: unreal2-bin, Unreal2.ini).
set(U2_GAME "xmp" CACHE STRING "The game built: xmp (Unreal II XMP) or retail (Unreal II: The Awakening)")
set_property(CACHE U2_GAME PROPERTY STRINGS xmp retail)
if(U2_GAME STREQUAL "retail")
  set(U2_IS_RETAIL TRUE)
elseif(U2_GAME STREQUAL "xmp")
  set(U2_IS_RETAIL FALSE)
else()
  message(FATAL_ERROR "U2_GAME is '${U2_GAME}': xmp or retail")
endif()
message(STATUS "Game: ${U2_GAME}")

#-----------------------------------------------------------------------------
# Architecture
#-----------------------------------------------------------------------------

include(TargetArch)
target_architecture(TARGET_ARCH)

set(TARGET_IS_X86 FALSE)
set(TARGET_IS_64BIT FALSE)
if((TARGET_ARCH MATCHES "86") OR (TARGET_ARCH STREQUAL "ia64"))
  set(TARGET_IS_X86 TRUE)
  if(TARGET_ARCH MATCHES "64")
    set(TARGET_IS_64BIT TRUE)
    set(TARGET_ARCH "x86_64")
  else()
    set(TARGET_ARCH "x86")
  endif()
endif()

# UE_PTR_BYTES: the pointer width this build will actually produce (engine-ut2004's computation). Neither obvious
# variable is right on its own: CMAKE_SIZEOF_VOID_P is fixed during project() and does not see the -m32 demotion
# below, and TARGET_IS_64BIT is derived by string-matching TARGET_ARCH against "86", so an aarch64 Android build
# leaves it FALSE. So: the compiler's answer, corrected for the three cases that override it.
set(UE_PTR_BYTES ${CMAKE_SIZEOF_VOID_P})
if(EMSCRIPTEN)
  set(UE_PTR_BYTES 4)                       # wasm32; memory64 is explicitly not a target
elseif(ANDROID)
  if(ANDROID_ABI STREQUAL "armeabi-v7a" OR ANDROID_ABI STREQUAL "x86")
    set(UE_PTR_BYTES 4)
  else()
    set(UE_PTR_BYTES 8)                     # arm64-v8a, x86_64
  endif()
elseif(TARGET_IS_X86 AND NOT MSVC AND NOT UE_ALLOW_64BIT)
  # x86 builds as 32-bit unless UE_ALLOW_64BIT says otherwise (the -m32 demotion below), so the answer is 4
  # whether that demotion is about to happen or already has (CMAKE_C_FLAGS is cached with -m32, so a reconfigure
  # probes an already 32-bit compiler while CMAKE_SIZEOF_VOID_P keeps the 8 of the first configure).
  set(UE_PTR_BYTES 4)
endif()
message(STATUS "Target arch: ${TARGET_ARCH}; pointer width: ${UE_PTR_BYTES} bytes")

if(NOT EMSCRIPTEN AND NOT ANDROID)
  if(TARGET_IS_X86 AND TARGET_IS_64BIT AND NOT UE_ALLOW_64BIT)
    message(STATUS "Building x86 binary with x86_64 compiler (-m32)")
    set(TARGET_IS_64BIT FALSE)
    set(TARGET_ARCH "x86")
    add_compile_options(-m32)
    # -m32 also in CMAKE_<LANG>_FLAGS and the linker flags: try_compile()/check_*() probes (SDL2's X11 checks)
    # only honour those, and would otherwise build 64-bit objects and silently disable features.
    string(APPEND CMAKE_C_FLAGS " -m32")
    string(APPEND CMAKE_CXX_FLAGS " -m32")
    string(APPEND CMAKE_EXE_LINKER_FLAGS " -m32")
    string(APPEND CMAKE_SHARED_LINKER_FLAGS " -m32")
    string(APPEND CMAKE_MODULE_LINKER_FLAGS " -m32")
    if(NOT CMAKE_LIBRARY_ARCHITECTURE)
      set(CMAKE_FIND_LIBRARY_CUSTOM_LIB_SUFFIX 32)
    endif()
  endif()
endif()

#-----------------------------------------------------------------------------
# Platform defines
#-----------------------------------------------------------------------------

# The retail game, natively: U2_RETAIL without U2_STOCK_ABI (Core/Inc/UnBuild.h). XMP: neither.
if(U2_IS_RETAIL)
  add_definitions(-DU2_RETAIL=1)
endif()

# Every package is a static library linked into one program: Epic's own __STATIC_LINK scheme.
add_definitions(-D__STATIC_LINK=1)

if(UE_PTR_BYTES EQUAL 4)
  add_definitions(-DPLATFORM_32BIT)
endif()

# Not on Windows: LINUX/__LINUX_X86__ select the POSIX file, socket, threading and dynamic-loader paths.
if(NOT WIN32)
  add_definitions(-DLINUX=1 -D__LINUX_X86__)
endif()

if(MINGW)
  # No MinGW runtime DLL beside the programs (libgcc_s_dw2-1, libstdc++-6 and libwinpthread-1 are not part of a
  # Windows install): -static takes the static archive of every library that has one, winpthread included; the
  # Windows system libraries exist only as import libraries, so they stay DLL imports.
  add_link_options(-static -static-libgcc -static-libstdc++)
endif()

# TCHAR is ANSI on every target (the retail DLLs are UNICODE; the package format reads both).
add_definitions(-DNO_UNICODE_OS_SUPPORT=1)

# Case-insensitive file lookup on case-sensitive file systems.
add_definitions(-D__FILE_NOCASE=1)

# The original projects compile everything with 4-byte struct packing (/Zp4) and the class headers generated
# from script wrap themselves in #pragma pack(push,4) when this is set. The script VM computes property
# offsets on that assumption, so it must hold on every target.
add_definitions(-DSUPPORTS_PRAGMA_PACK=1)

# zlib under prefixed names (no clash with a system zlib).
add_definitions(-DZ_PREFIX)

#-----------------------------------------------------------------------------
# Compiler flags
#-----------------------------------------------------------------------------

# -fno-delete-null-pointer-checks: the engine calls member functions through null pointers and tests `this`
# inside them (AActor::IsOwnedBy), which Visual C++ never optimised away.
add_compile_options(-pipe -fsigned-char -fno-strict-aliasing -fno-delete-null-pointer-checks)
# FEAST's registration walks its 513 node ids by template recursion (FeastExpressions.h), past the compilers'
# default depth (UI, U2Dialog).
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-ftemplate-depth=8192>)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  # -fpermissive as engine-ut2004/engine-uc2 (Sort<INT> finds UnTerrain.cpp's Compare only at instantiation);
  # -fno-lifetime-dse: the engine reads members of objects it has destroyed (an array's count after ~FArray).
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fpermissive> -fno-lifetime-dse)
  if(UE_PTR_BYTES EQUAL 8)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Werror=int-to-pointer-cast>)
  endif()
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wno-register>)
elseif(ANDROID OR EMSCRIPTEN)
  # The NDK's clang and Emscripten's, with the GCC-like leniency engine-ut2004 gives them (in CMAKE_CXX_FLAGS, where
  # openal-soft's blocks below take them out again): template bodies parsed at instantiation, char* from string
  # literals, the old string-concatenation macros, the engine's loose pointer conversions.
  string(APPEND CMAKE_CXX_FLAGS " -fdelayed-template-parsing -Wno-writable-strings -Wno-reserved-user-defined-literal -Wno-incompatible-pointer-types -Wno-register")
endif()

# The web: -pthread on every object (the engine runs on a pthread, -sPROXY_TO_PTHREAD: it defines
# __EMSCRIPTEN_PTHREADS__, which the worker's own WebGL context and frame wait are guarded on, and a shared-memory
# link needs the atomics feature in every object, the fetched libraries' too, hence before them); SDL2 is
# Emscripten's port. One -O per configuration: the configuration's own flags are blanked, each mode states its level.
if(EMSCRIPTEN)
  add_compile_options(-pthread -sUSE_SDL=2)
  # Clang's spelling of GCC's -fno-lifetime-dse (above): the engine reads members of objects it has destroyed.
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-lifetime-dse>)
  foreach(_cfg DEBUG RELWITHDEBINFO RELEASE)
    set(CMAKE_C_FLAGS_${_cfg} "")
    set(CMAKE_CXX_FLAGS_${_cfg} "")
  endforeach()
  if(UE_WEB_PERF)
    # -g0: any DWARF makes Emscripten run only limited binaryen optimisations.
    add_compile_options(-O3 -g0)
    add_definitions(-DNDEBUG)
  elseif(UE_WEB_DEBUG)
    add_compile_options(-O0 -g)
  else()
    add_compile_options(-O2 -g)
  endif()
endif()

# Android arm64-v8a without AdvSIMD, only for the emulator: its ARM translation (libndk_translation) has no AdvSIMD
# scalar float-to-integer conversion (fcvtzs Sd, Sn), which clang emits for float round trips; +nosimd keeps the FP
# unit and the ABI. A device build keeps the NDK's armv8-a with AdvSIMD. In CMAKE_<LANG>_FLAGS before the fetched
# libraries, so SDL2, OpenAL Soft and gl4es get it too.
if(ANDROID AND ANDROID_ABI STREQUAL "arm64-v8a" AND UE_ANDROID_ARM64_NOSIMD)
  string(APPEND CMAKE_C_FLAGS " -march=armv8-a+nosimd")
  # (Two fetched libraries pick their NEON code by __aarch64__ rather than __ARM_NEON: astc-encoder, gl4es's texture
  # transcoder, and OpenAL Soft's pffft. Their scalar code instead.)
  string(APPEND CMAKE_CXX_FLAGS " -march=armv8-a+nosimd -DASTCENC_NEON=0 -DPFFFT_SIMD_DISABLE")
  message(STATUS "UE_ANDROID_ARM64_NOSIMD: arm64-v8a without AdvSIMD (-march=armv8-a+nosimd)")
endif()

# Floating point: a 32-bit x86 build computes on the x87 unit, as Visual C++ 7 compiled the retail game (the wine
# build does the same, -mno-sse). UE_FPMATH_SSE moves it to SSE2, so the only difference from a 64-bit build is
# the pointer width.
if(TARGET_IS_X86 AND UE_PTR_BYTES EQUAL 4 AND UE_FPMATH_SSE)
  add_compile_options(-msse2 -mfpmath=sse)
  message(STATUS "UE_FPMATH_SSE: 32-bit float math on SSE2 (the control arm)")
endif()

# Run trees take the binaries straight from the build tree, so CMake's build RPATH would carry this machine's
# paths: off. The programs carry only -Wl,-rpath,. (Source/SDLLaunch, Source/UCC).
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID)
  set(CMAKE_SKIP_BUILD_RPATH ON)
endif()

#-----------------------------------------------------------------------------
# Fetched libraries: SDL2, OpenAL Soft, gl4es, the recovered Karma and CORE-MATH, as engine-ut2004 fetches them
# (FetchContent, into build-*/_deps). -DFETCHCONTENT_SOURCE_DIR_<NAME>=<dir> takes a local checkout instead.
#-----------------------------------------------------------------------------

include(FetchContent)

# Offline builds: a checkout in U2_DEPS_DIR (default: the deps folder beside this repository, where the work folder
# keeps one of each) is used for every library not given its own FETCHCONTENT_SOURCE_DIR_<NAME>. Empty or a
# missing folder: fetched from the network as engine-ut2004 does.
set(U2_DEPS_DIR "${CMAKE_SOURCE_DIR}/../deps" CACHE PATH
    "Local checkouts of the fetched libraries (SDL2, openal-soft-web, gl4es, metoolkit-karma-decomp, core-math, astc-encoder, etcpak)")
function(u2_local_dep name folder)
  string(TOUPPER ${name} upper)
  if(NOT FETCHCONTENT_SOURCE_DIR_${upper} AND U2_DEPS_DIR AND EXISTS "${U2_DEPS_DIR}/${folder}/CMakeLists.txt")
    get_filename_component(dir "${U2_DEPS_DIR}/${folder}" ABSOLUTE)
    set(FETCHCONTENT_SOURCE_DIR_${upper} "${dir}" CACHE PATH "Local checkout of ${name} (U2_DEPS_DIR)")
  endif()
  if(FETCHCONTENT_SOURCE_DIR_${upper})
    message(STATUS "${name}: local checkout ${FETCHCONTENT_SOURCE_DIR_${upper}}")
  else()
    message(STATUS "${name}: fetched from the network")
  endif()
endfunction()
# (astc-encoder and etcpak are gl4es's own fetches, cmake/texencoders.cmake there; their checkouts have no
# CMakeLists.txt at the top, so they are tested by another file.)
function(u2_local_dep_nocmake name folder probe)
  string(TOUPPER ${name} upper)
  if(NOT FETCHCONTENT_SOURCE_DIR_${upper} AND U2_DEPS_DIR AND EXISTS "${U2_DEPS_DIR}/${folder}/${probe}")
    get_filename_component(dir "${U2_DEPS_DIR}/${folder}" ABSOLUTE)
    set(FETCHCONTENT_SOURCE_DIR_${upper} "${dir}" CACHE PATH "Local checkout of ${name} (U2_DEPS_DIR)")
  endif()
endfunction()
u2_local_dep(SDL2 SDL2)
u2_local_dep(OpenALSoft openal-soft-web)
u2_local_dep(GL4ES gl4es)
u2_local_dep(MetoolkitKarmaDecomp metoolkit-karma-decomp)
u2_local_dep_nocmake(CoreMath core-math src/binary64/sin/sin.c)
u2_local_dep_nocmake(etcpak etcpak ProcessRGB.cpp)
u2_local_dep_nocmake(astcenc astc-encoder Source/astcenc.h)

# ---------------------------------------------------------------------------
# Karma: the recovered MathEngine Karma 1.2 (portable C), the physics of the retail game (Golem's ragdolls and the
# engine's Karma actors). Declared here, made available just before the packages, so it is compiled with the global
# options above. Pinned to a revision with the generator repairs Unreal II needed (CxSmallSort's destructors,
# vtable call and LP64 records, MdtPartition's added-constraint index, MstUtils' contact group store, the calls through
# untyped pointers that wasm checks; code UT2004 never enters) and with GlmLib.dll's skeletal joint (MdtSkeletalGlm),
# on top of the LP64 repairs, the 64-bit capsule line checks (IxSphylLineSegment: shooting a ragdoll) among them, and
# with the convex hull that builds the hulls of XMP's static meshes and vehicles and its vehicle gates (branch
# xmp-vehicles) and a hull's contacts as the shipped library gives them; -DKARMA_DECOMP_GIT_TAG=main follows the branch
# as engine-ut2004 does. A local checkout (U2_DEPS_DIR) at another revision is reported.
set(KARMA_DECOMP_GIT_REPOSITORY "https://github.com/10-p/metoolkit-karma-decomp.git"
    CACHE STRING "metoolkit-karma-decomp git remote (the recovered Karma + its SDK)")
set(KARMA_DECOMP_GIT_TAG "b699f18bddfe71bf49b50c6f187ab1412998a838"
    CACHE STRING "metoolkit-karma-decomp git ref (a commit: pinned; a branch name follows it)")
if(KARMA_DECOMP_GIT_TAG MATCHES "^[0-9a-f]+$")
  set(_karma_shallow FALSE)	# (a shallow clone needs a branch or tag name)
else()
  set(_karma_shallow TRUE)
endif()
FetchContent_Declare(
  MetoolkitKarmaDecomp
  GIT_REPOSITORY ${KARMA_DECOMP_GIT_REPOSITORY}
  GIT_TAG        ${KARMA_DECOMP_GIT_TAG}
  GIT_SHALLOW    ${_karma_shallow}
)
if(FETCHCONTENT_SOURCE_DIR_METOOLKITKARMADECOMP AND KARMA_DECOMP_GIT_TAG MATCHES "^[0-9a-f]+$")
  find_package(Git QUIET)
  if(GIT_FOUND)
    execute_process(COMMAND ${GIT_EXECUTABLE} -C "${FETCHCONTENT_SOURCE_DIR_METOOLKITKARMADECOMP}" rev-parse HEAD
                    OUTPUT_VARIABLE _karma_head OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(_karma_head AND NOT _karma_head MATCHES "^${KARMA_DECOMP_GIT_TAG}")
      message(WARNING "metoolkit-karma-decomp: the local checkout is at ${_karma_head}, the pinned revision is "
                      "${KARMA_DECOMP_GIT_TAG}")
    endif()
  endif()
endif()
# WITH_KARMA and ME_FORCE_CDECL are global: every module must agree on the Karma members of the engine's classes
# and on Karma's calling convention (the recovered sources are cdecl, decompiled from the Linux i386 build).
# Engine.h defines WITH_KARMA for U2_RETAIL as well.
add_definitions(-DWITH_KARMA=1 -DME_FORCE_CDECL=1)
if(UE_PTR_BYTES GREATER 4)
  message(STATUS "Karma at ${UE_PTR_BYTES}-byte pointers: the recovered code's LP64 post-passes (see engine-ut2004)")
endif()

# ---------------------------------------------------------------------------
# SDL2 (the client's window, input and GL context): static on Linux, shared on Android.
# ut_provide_samplerate_linker_name (engine-ut2004): SDL2's `-lsamplerate` on a 64-bit build where only the i386
# dev package is installed (samplerate.h is architecture independent, so SDL finds it and the 64-bit link then
# fails): links the unversioned name to the runtime library inside the build tree, or turns SDL's use of it off.
function(ut_provide_samplerate_linker_name)
  if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    return()
  endif()
  execute_process(COMMAND ${CMAKE_C_COMPILER} -lsamplerate -o /dev/null -xc /dev/null
                  RESULT_VARIABLE _sr_rc OUTPUT_QUIET ERROR_QUIET)
  if(_sr_rc EQUAL 0)
    return()
  endif()
  find_library(UE_SAMPLERATE_SONAME NAMES libsamplerate.so.0 PATHS /usr/lib/x86_64-linux-gnu /usr/lib64 /usr/lib)
  if(NOT UE_SAMPLERATE_SONAME)
    message(STATUS "libsamplerate not usable at 64-bit -- disabling SDL2's use of it. "
                   "For the better resampler: sudo apt-get install libsamplerate0-dev:amd64")
    set(SDL_LIBSAMPLERATE OFF CACHE BOOL "" FORCE)
    return()
  endif()
  set(_dir "${CMAKE_BINARY_DIR}/complib")
  file(MAKE_DIRECTORY "${_dir}")
  file(CREATE_LINK "${UE_SAMPLERATE_SONAME}" "${_dir}/libsamplerate.so" SYMBOLIC)
  link_directories("${_dir}")
  set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -L${_dir}" PARENT_SCOPE)
  message(STATUS "libsamplerate: no amd64 dev package -- linking through ${_dir}/libsamplerate.so -> ${UE_SAMPLERATE_SONAME}")
endfunction()

FetchContent_Declare(
  SDL2
  GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
  GIT_TAG        release-2.32.x
  GIT_SHALLOW    TRUE
)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
set(SDL2_DISABLE_SDL2MAIN ON CACHE BOOL "" FORCE)
if(EMSCRIPTEN)
  # Emscripten's SDL2 port (-sUSE_SDL=2 on every object and on the link), under the name the packages link.
  add_library(u2_sdl2_port INTERFACE)
  target_compile_options(u2_sdl2_port INTERFACE -sUSE_SDL=2)
  target_link_options(u2_sdl2_port INTERFACE -sUSE_SDL=2)
  add_library(SDL2::SDL2-static ALIAS u2_sdl2_port)
elseif(ANDROID)
  # libSDL2.so: SDLActivity's Java layer loads it first; SDL2::SDL2-static is an alias to it.
  set(SDL_SHARED ON  CACHE BOOL "" FORCE)
  set(SDL_STATIC OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(SDL2)
  if(NOT TARGET SDL2::SDL2-static)
    add_library(SDL2::SDL2-static ALIAS SDL2)
  endif()
elseif(MINGW)
  # Windows: static, with the backends SDL2 selects for Windows itself. No SDL2main: MinGW's start-up code calls the
  # launchers' main().
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(SDL2)
else()
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_X11 ON CACHE BOOL "" FORCE)
  set(SDL_WAYLAND OFF CACHE BOOL "" FORCE)
  set(SDL_X11_SHARED OFF CACHE BOOL "" FORCE)
  if(UE_PTR_BYTES EQUAL 4)
    # SDL2's CMake misses the 32-bit X11 libraries during an -m32 build: point it at the i386 multiarch folders.
    list(APPEND CMAKE_LIBRARY_PATH /usr/lib/i386-linux-gnu)
    list(APPEND CMAKE_PREFIX_PATH /usr/lib/i386-linux-gnu)
    set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY BOTH)
  else()
    # x86_64: SDL2's own find_package finds the amd64 X11 packages (the i386 folders would fail every probe).
    ut_provide_samplerate_linker_name()
  endif()
  FetchContent_MakeAvailable(SDL2)
  # SDL keeps the platform's wchar_t (its HID code hands wchar_t buffers to the C library).
  target_compile_options(SDL2-static PRIVATE -fno-short-wchar)
endif()

# ---------------------------------------------------------------------------
# OpenAL Soft (the ufront fork, EAX on): a shared libopenal.so that ALAudio loads at audio init (never DT_NEEDED:
# the engine's global operator new needs GMalloc first), copied beside unreal2-bin.
set(OPENALSOFT_GIT_REPOSITORY "https://github.com/10-p/openal-soft-web.git"
    CACHE STRING "openal-soft git remote; its ufront/web branch carries the Web Audio backend")
set(OPENALSOFT_GIT_TAG "ufront/web" CACHE STRING "openal-soft git ref (a branch: a rebuild takes its tip)")
option(UE_BUNDLED_OPENAL "Native Linux: build openal-soft (the ufront fork, EAX on) and put libopenal.so beside the binary, instead of loading whatever libopenal the system has" ON)
set(UE_LINUX_OPENALSOFT OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID AND NOT EMSCRIPTEN AND UE_BUNDLED_OPENAL)
  set(UE_LINUX_OPENALSOFT ON)
endif()
if(ANDROID OR UE_LINUX_OPENALSOFT)
  # openal-soft is C++20; the engine's gnu++14 (and clang's -fdelayed-template-parsing) miscompile its static-init
  # tables, so it gets its own standard, restored right after.
  set(_UE_SAVED_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
  set(_UE_SAVED_C_FLAGS "${CMAKE_C_FLAGS}")
  set(_UE_SAVED_CXX_STANDARD "${CMAKE_CXX_STANDARD}")
  string(REGEX REPLACE "-fdelayed-template-parsing" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
  set(CMAKE_CXX_STANDARD 20)
  # At 32 bits openal-soft uses SSE intrinsics outside its SSE mixers (fastf2i, the convolution effect): it needs
  # -msse, which engine-ut2004 gives every module (-march=pentium -msse -mmmx). Here only openal-soft gets it, so
  # the engine keeps the retail DLLs' x87-only code (no SSE vector float arithmetic).
  if(TARGET_IS_X86 AND UE_PTR_BYTES EQUAL 4)
    string(APPEND CMAKE_C_FLAGS " -msse")
    string(APPEND CMAKE_CXX_FLAGS " -msse")
  endif()
  FetchContent_Declare(
    OpenALSoft
    GIT_REPOSITORY ${OPENALSOFT_GIT_REPOSITORY}
    GIT_TAG        ${OPENALSOFT_GIT_TAG}
    GIT_SHALLOW    TRUE
  )
  set(LIBTYPE SHARED CACHE STRING "" FORCE)
  set(ALSOFT_UTILS OFF CACHE BOOL "" FORCE)
  set(ALSOFT_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(ALSOFT_TESTS OFF CACHE BOOL "" FORCE)
  set(ALSOFT_INSTALL OFF CACHE BOOL "" FORCE)
  set(ALSOFT_INSTALL_CONFIG OFF CACHE BOOL "" FORCE)
  set(ALSOFT_INSTALL_HRTF_DATA OFF CACHE BOOL "" FORCE)
  set(ALSOFT_INSTALL_AMBDEC_PRESETS OFF CACHE BOOL "" FORCE)
  set(ALSOFT_UPDATE_BUILD_VERSION OFF CACHE BOOL "" FORCE)
  if(ANDROID)
    set(ALSOFT_BACKEND_OPENSL ON CACHE BOOL "" FORCE)
    set(ALSOFT_ENABLE_MODULES OFF CACHE BOOL "" FORCE)
    set(ALSOFT_RTKIT OFF CACHE BOOL "" FORCE)
  endif()
  set(ALSOFT_EAX ON CACHE BOOL "" FORCE)
  set(ALSOFT_BACKEND_WAVE OFF CACHE BOOL "" FORCE)
  set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
  FetchContent_MakeAvailable(OpenALSoft)
  unset(CMAKE_POLICY_VERSION_MINIMUM)
  set(CMAKE_CXX_FLAGS "${_UE_SAVED_CXX_FLAGS}")
  set(CMAKE_C_FLAGS "${_UE_SAVED_C_FLAGS}")
  set(CMAKE_CXX_STANDARD "${_UE_SAVED_CXX_STANDARD}")
  if(NOT TARGET OpenAL)
    message(FATAL_ERROR "openal-soft: expected target 'OpenAL' was not created")
  endif()
  message(STATUS "openal-soft (shared, EAX): ${OPENALSOFT_GIT_REPOSITORY}@${OPENALSOFT_GIT_TAG}")
endif()
# The web: openal-soft static in the wasm (engine-ut2004's block), mixed on its own pthread and played by an
# AudioWorklet (the fork's `web` backend). C++20 with the engine's clang leniency taken out; openal-soft reports AL
# errors by throwing and catching, so it alone is compiled with exceptions (the link enables catching); its SSE
# mixers through Emscripten's SIMD translation headers.
if(EMSCRIPTEN)
  FetchContent_Declare(
    OpenALSoft
    GIT_REPOSITORY ${OPENALSOFT_GIT_REPOSITORY}
    GIT_TAG        ${OPENALSOFT_GIT_TAG}
    GIT_SHALLOW    TRUE
  )
  set(_UE_SAVED_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
  set(_UE_SAVED_C_FLAGS "${CMAKE_C_FLAGS}")
  set(_UE_SAVED_CXX_STANDARD "${CMAKE_CXX_STANDARD}")
  string(REGEX REPLACE "-fdelayed-template-parsing|-Wno-writable-strings|-Wno-reserved-user-defined-literal|-Wno-incompatible-pointer-types|-Wno-register"
         "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
  string(APPEND CMAKE_CXX_FLAGS " -msimd128 -msse4.1 -fexceptions")
  string(APPEND CMAKE_C_FLAGS " -msimd128 -msse4.1")
  set(CMAKE_CXX_STANDARD 20)
  set(LIBTYPE STATIC CACHE STRING "" FORCE)
  foreach(_al_opt ALSOFT_UTILS ALSOFT_EXAMPLES ALSOFT_TESTS ALSOFT_INSTALL ALSOFT_INSTALL_CONFIG
          ALSOFT_INSTALL_HRTF_DATA ALSOFT_INSTALL_AMBDEC_PRESETS ALSOFT_BACKEND_WAVE ALSOFT_CPUEXT_NEON
          ALSOFT_DLOPEN ALSOFT_UPDATE_BUILD_VERSION)
    set(${_al_opt} OFF CACHE BOOL "" FORCE)
  endforeach()
  set(ALSOFT_EAX ON CACHE BOOL "" FORCE)
  set(ALSOFT_BACKEND_WEB ON CACHE BOOL "" FORCE)
  set(ALSOFT_REQUIRE_SSE4_1 ON CACHE BOOL "" FORCE)
  set(ALSOFT_EMBED_HRTF_DATA ON CACHE BOOL "" FORCE)
  set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
  FetchContent_MakeAvailable(OpenALSoft)
  unset(CMAKE_POLICY_VERSION_MINIMUM)
  set(CMAKE_CXX_FLAGS "${_UE_SAVED_CXX_FLAGS}")
  set(CMAKE_C_FLAGS "${_UE_SAVED_C_FLAGS}")
  set(CMAKE_CXX_STANDARD "${_UE_SAVED_CXX_STANDARD}")
  if(NOT TARGET OpenAL)
    message(FATAL_ERROR "openal-soft: expected target 'OpenAL' was not created")
  endif()
  message(STATUS "openal-soft (static, web backend, EAX): ${OPENALSOFT_GIT_REPOSITORY}@${OPENALSOFT_GIT_TAG}")
endif()

# ---------------------------------------------------------------------------
# gl4es (OpenGL on GLES 2, for Android: the GL4ES binding of OpenGLDrv, S7). Fetched as engine-ut2004 does; its
# targets stay out of `all` until something links gl4es::GL.
set(GL4ES_GIT_REPOSITORY "https://github.com/10-p/gl4es.git"
    CACHE STRING "GL4ES git remote. Default: 10-p fork (cubemap/material fixes). Upstream: https://github.com/ptitSeb/gl4es.git")
set(GL4ES_GIT_TAG "ufront"
    CACHE STRING "GL4ES git ref (branch/tag/SHA). Default tracks our fork's integration branch. Upstream: v1.1.6")
FetchContent_Declare(
  GL4ES
  GIT_REPOSITORY ${GL4ES_GIT_REPOSITORY}
  GIT_TAG        ${GL4ES_GIT_TAG}
  GIT_SHALLOW    TRUE
)
set(NOX11 ON CACHE BOOL "" FORCE)
set(NOEGL ON CACHE BOOL "" FORCE)
set(STATICLIB ON CACHE BOOL "" FORCE)
set(DEFAULT_ES 2 CACHE STRING "" FORCE)
set(NO_INIT_CONSTRUCTOR ON CACHE BOOL "" FORCE)
# (engine-ut2004 also writes -m32 into the cached CMAKE_C_FLAGS here for gl4es's C sources; the -m32 demotion
# above already puts it into the CMAKE_C_FLAGS gl4es sees, and the cached copy would grow by one -m32 per configure.)
set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
FetchContent_MakeAvailable(GL4ES)
unset(CMAKE_POLICY_VERSION_MINIMUM)
if(TARGET GL)
  set(_UE_GL4ES_TARGET GL)
elseif(TARGET OPENGL32)
  set(_UE_GL4ES_TARGET OPENGL32)
endif()
if(TARGET ${_UE_GL4ES_TARGET})
  # (gl4es sends its archive to ${CMAKE_SOURCE_DIR}/lib: each build's own folder instead.)
  set_target_properties(${_UE_GL4ES_TARGET} PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
  if(NOT TARGET gl4es::GL)
    add_library(gl4es::GL ALIAS ${_UE_GL4ES_TARGET})
  endif()
  # The web's -O0 build keeps gl4es at -O2: at -O0 with Asyncify its ARB program generator has more locals than a
  # browser compiles in one function (engine-ut2004).
  if(EMSCRIPTEN AND UE_WEB_DEBUG)
    target_compile_options(${_UE_GL4ES_TARGET} PRIVATE -O2)
  endif()
endif()
set_property(DIRECTORY "${gl4es_SOURCE_DIR}" PROPERTY EXCLUDE_FROM_ALL TRUE)

# ---------------------------------------------------------------------------
# CORE-MATH (correctly rounded mathematical functions, MIT): its double-precision sin, cos, sincos, tan, asin, acos,
# atan, atan2, exp, log and pow take the place of the C library's in the whole program (Source/Libm). The stock game
# computes these on the x87, whose results are the correctly rounded ones but for rare double roundings; the C
# libraries (glibc, bionic, musl) each round some of them otherwise. Each function is one self-contained file
# (src/binary64/<function>/<function>.c), compiled here; the repository has no build of its own for them.
set(CORE_MATH_GIT_REPOSITORY "https://gitlab.inria.fr/core-math/core-math.git"
    CACHE STRING "CORE-MATH git remote")
set(CORE_MATH_GIT_TAG "3270006242ceef2885767918533ac5446807f2cf"
    CACHE STRING "CORE-MATH git ref (a commit: pinned)")
FetchContent_Declare(
  CoreMath
  GIT_REPOSITORY ${CORE_MATH_GIT_REPOSITORY}
  GIT_TAG        ${CORE_MATH_GIT_TAG}
  SOURCE_SUBDIR  src/binary64/no-cmake    # (nothing to add_subdirectory: the sources are listed below)
)
FetchContent_MakeAvailable(CoreMath)
set(_cm "${coremath_SOURCE_DIR}/src/binary64")
if(MINGW AND UE_PTR_BYTES EQUAL 4)
  # 32-bit Windows: CORE-MATH's functions compute with a 128-bit integer (_BitInt(128) or __int128), which MinGW-w64's
  # GCC 13 has not at 32 bits; clang compiles them for the same target (it expands the 128-bit arithmetic inline, as
  # GCC 14 and later do at 32 bits), with the options u2_libm has elsewhere. Libm.c and the rest of the program stay
  # GCC's.
  find_program(U2_CLANG NAMES clang REQUIRED)
  file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/u2_libm)
  set(_cm_objects)
  foreach(_f sin cos sincos tan asin acos atan atan2 exp log pow)
    set(_o ${CMAKE_BINARY_DIR}/u2_libm/${_f}.obj)
    file(GLOB _h ${_cm}/${_f}/*.h)
    add_custom_command(OUTPUT ${_o}
      COMMAND ${U2_CLANG} --target=i686-w64-mingw32 -O2 -ffp-contract=off -Wno-ignored-pragmas
              -c ${_cm}/${_f}/${_f}.c -o ${_o}
      DEPENDS ${_cm}/${_f}/${_f}.c ${_h}
      COMMENT "Building C object u2_libm/${_f}.obj (clang, i686-w64-mingw32)"
      VERBATIM)
    list(APPEND _cm_objects ${_o})
  endforeach()
  add_library(u2_libm STATIC ${CMAKE_SOURCE_DIR}/Source/Libm/Src/Libm.c ${_cm_objects})
else()
  add_library(u2_libm OBJECT ${CMAKE_SOURCE_DIR}/Source/Libm/Src/Libm.c
    ${_cm}/sin/sin.c ${_cm}/cos/cos.c ${_cm}/sincos/sincos.c ${_cm}/tan/tan.c ${_cm}/asin/asin.c ${_cm}/acos/acos.c
    ${_cm}/atan/atan.c ${_cm}/atan2/atan2.c ${_cm}/exp/exp.c ${_cm}/log/log.c ${_cm}/pow/pow.c)
endif()
# No FMA contraction (CORE-MATH wants it everywhere or nowhere); its FENV_ACCESS pragma is not every compiler's.
target_compile_options(u2_libm PRIVATE -O2 -ffp-contract=off
  $<IF:$<C_COMPILER_ID:GNU>,-Wno-unknown-pragmas,-Wno-ignored-pragmas>)
if(EMSCRIPTEN)
  # wasm has no floating-point exception flags, and Emscripten's fenv.h names none: CORE-MATH raises and tests them
  # only to report exceptions, never to compute a result.
  target_compile_definitions(u2_libm PRIVATE FE_INVALID=0 FE_DIVBYZERO=0 FE_OVERFLOW=0 FE_UNDERFLOW=0 FE_INEXACT=0)
endif()
if(MINGW)
  # Windows: Libm.c's sincosf calls sinf and cosf, which GCC would make into a call of sincosf again.
  set_source_files_properties(${CMAKE_SOURCE_DIR}/Source/Libm/Src/Libm.c PROPERTIES COMPILE_OPTIONS -fno-builtin)
endif()
message(STATUS "CORE-MATH: ${coremath_SOURCE_DIR} (the program's sin, cos, tan, their inverses, atan2, exp, log, pow)")

# ---------------------------------------------------------------------------
# Karma, made available last, with the global options above.
FetchContent_MakeAvailable(MetoolkitKarmaDecomp)
# The recovered Karma C is compiled at -O0 natively (engine-ut2004): at -O2 GCC's value-range propagation cuts the
# 3x3 matrix loops the decompiler flattened (MdtKea's keaCalcIworldandNonInertialForceandVhmf_vanilla.c, MdtBcl.c),
# leaving the world inertia tensor partly unwritten. The code was decompiled from an optimised build, so -O0 costs
# less than it looks. (PRIVATE target options come after the configuration's -O2; the last -O wins.)
get_property(_md_targets DIRECTORY "${metoolkitkarmadecomp_SOURCE_DIR}/metoolkit_decomp" PROPERTY BUILDSYSTEM_TARGETS)
foreach(_md_t IN LISTS _md_targets)
  target_compile_options(${_md_t} PRIVATE -O0)
endforeach()
list(LENGTH _md_targets _md_n)
message(STATUS "Karma decomp: ${_md_n} target(s) pinned to -O0 (engine keeps -O2)")
if(NOT TARGET metoolkit_decomp::all)
  message(FATAL_ERROR "metoolkit_decomp::all is not defined (offline: FETCHCONTENT_SOURCE_DIR_METOOLKITKARMADECOMP "
                      "or U2_DEPS_DIR/metoolkit-karma-decomp)")
endif()
# The SDK's public headers, global as in Epic's makefile-header (a module that misses them disagrees about the
# engine classes' Karma members). These replace the source drop's copy in Thirdparty/metoolkit/include, which only
# the wine build uses: the recovered Karma is compiled with these.
set(METOOLKIT_DIR "${metoolkitkarmadecomp_SOURCE_DIR}/metoolkit" CACHE PATH "metoolkit (Karma SDK) root: include/")
include_directories(${METOOLKIT_DIR}/include)

#-----------------------------------------------------------------------------
# Vendored libraries (Thirdparty/, never under Source/)
#-----------------------------------------------------------------------------

set(LIB_TYPE STATIC)
add_subdirectory(Thirdparty/zlib)
add_subdirectory(Thirdparty/Vorbis/ogg)
add_subdirectory(Thirdparty/Vorbis/vorbis)

# RoQ (XMP's movie decoder; the retail Engine links no roq.lib): entry points that open nothing, for the few
# references the engine keeps.
add_library(roq STATIC Thirdparty/RoQ/Src/roq_none.c)
target_include_directories(roq PUBLIC Thirdparty/RoQ/Inc)

# U2Music, the portable player of the game's DirectMusic scripts (Thirdparty/U2Music, its own CMakeLists), for
# Engine/Src/Retail/UnMusicScript.cpp, once it is there. (XMP's music is Ogg Vorbis, played by ALAudio.)
set(U2_MUSIC_TARGET)
if(U2_IS_RETAIL AND EXISTS ${CMAKE_SOURCE_DIR}/Thirdparty/U2Music/CMakeLists.txt)
  add_subdirectory(Thirdparty/U2Music)
  foreach(_t U2Music u2music)
    if(TARGET ${_t} AND NOT U2_MUSIC_TARGET)
      set(U2_MUSIC_TARGET ${_t})
    endif()
  endforeach()
  message(STATUS "U2Music: ${U2_MUSIC_TARGET}")
elseif(U2_IS_RETAIL)
  message(STATUS "U2Music: Thirdparty/U2Music/CMakeLists.txt not there yet: Engine links no music player")
endif()

#-----------------------------------------------------------------------------
# Packages (the file lists: tools/msvcabi/build.py --list, cmake/U2Package.cmake)
#-----------------------------------------------------------------------------

include(U2Package)

# FEAST, the expression parser (Source/Feast, rewritten from the drop's library): the UI, U2Dialog, ParticleSystems
# and Golem.
u2_package(Feast LIST feast PUBLIC_INCLUDES ${CMAKE_SOURCE_DIR}/Thirdparty/Feast/Inc)

# Golem (GlmLib), the retail game's mesh and animation library: the standalone set (GLM_HYBRID=0) without the
# hybrid's hooks and forwarders and without the tool stubs. Its ragdoll joints are the recovered Karma's
# MdtSkeletalGlm, GlmLib.dll's own revision of the skeletal joint (GLM_KARMA_SKELETAL_GLM). (XMP has no Golem: its
# characters are skeletal meshes.)
if(U2_IS_RETAIL)
  u2_package(GlmLib LIST GlmLibSA DEPS Feast metoolkit_decomp::all DEFINES GLM_HYBRID=0 GLM_KARMA_SKELETAL_GLM=1)
endif()

add_subdirectory(Source/Core)
add_subdirectory(Source/Engine)

u2_package(Fire DEPS Engine)
u2_package(IpDrv DEPS Engine)
u2_package(UWeb DEPS IpDrv)
u2_package(Legend DEPS Engine)
u2_package(ParticleSystems DEPS Engine Feast)
u2_package(UI DEPS Engine Feast)
u2_package(U2 DEPS UI Legend ParticleSystems)
if(NOT U2_IS_RETAIL)
  # XMP's Community Edition: the Vehicles package's C++ (SCar).
  u2_package(Vehicles DEPS Engine)
endif()
if(U2_IS_RETAIL)
  u2_package(U2AI DEPS Engine)
  u2_package(U2Dialog DEPS UI Feast)
  # The Editor package's exporters and batchexport only (build.py EditorExport): ucc-bin's level export.
  u2_package(Editor LIST EditorExport DEPS Engine DEFINES U2_EDITOR_EXPORT=1)
elseif(NOT ANDROID AND NOT EMSCRIPTEN)
  # XMP's Editor (its script compiler, importers, exporters and commandlets), for ucc-bin only; its shader import
  # reads XML through the system's expat. MinGW-w64 has none: Thirdparty/expat/expat_none.c stands in (no parser is
  # made, the shader import logs a parse error).
  if(MINGW)
    add_library(expat_none STATIC Thirdparty/expat/expat_none.c)
    set(U2_EXPAT_LIBRARY expat_none)
  elseif(UE_PTR_BYTES EQUAL 4)
    find_library(U2_EXPAT_LIBRARY NAMES expat libexpat.so.1 PATHS /usr/lib/i386-linux-gnu /usr/lib32 NO_DEFAULT_PATH REQUIRED)
  else()
    find_library(U2_EXPAT_LIBRARY NAMES expat libexpat.so.1 REQUIRED)
  endif()
  message(STATUS "expat: ${U2_EXPAT_LIBRARY}")
  u2_package(Editor DEPS Engine ${U2_EXPAT_LIBRARY})
endif()

# The client: SDL2 windowing and input, the OpenGL renderer (no GL library is linked: the driver binds every entry
# point through SDL_GL_GetProcAddress), OpenAL audio (loaded at run time).
u2_package(SDL2Drv DEPS Engine SDL2::SDL2-static)
u2_package(OpenGLDrv DEPS Engine SDL2::SDL2-static)
# OpenGL 4.1 core, OpenGL ES 3.0 and WebGL 2 without gl4es (-OPENGL4RENDERER), on every platform.
u2_package(OpenGL4Drv DEPS Engine SDL2::SDL2-static)
# The ASTC and ETC2 encoders of a GPU without S3TC: gl4es's build makes the library, nothing else of gl4es is used.
if(TARGET texencoders)
  target_link_libraries(OpenGL4Drv PRIVATE texencoders)
  target_compile_definitions(OpenGL4Drv PRIVATE GL4_TEXENCODERS)
endif()
u2_package(ALAudio DEPS Engine vorbis ogg)
if(EMSCRIPTEN)
  # The web links openal-soft into the program; ALAudio binds its entry points from it.
  target_link_libraries(ALAudio PUBLIC OpenAL)
endif()
# Android and the web: OpenGLDrv on OpenGL ES through gl4es (GL4ESDrv.GL4ESRenderDevice, a subclass that only binds
# the context; on the web the viewport's WebGL context).
if(ANDROID OR EMSCRIPTEN)
  u2_package(GL4ESDrv DEPS OpenGLDrv gl4es::GL SDL2::SDL2-static)
endif()
# XMP on the web: the network driver (WebRTCDrv.WebRTCNetDriver), the game's packets over the page's WebRTC data
# channels through vendor/glue's ue_net_* imports; a browser has no sockets.
if(EMSCRIPTEN AND NOT U2_IS_RETAIL)
  u2_package(WebRTCDrv DEPS Engine)
endif()

# The web: C++ exceptions are caught only by code compiled with -fexceptions (Emscripten's JS exceptions; the link
# enables catching), and every other object carries no landing pads, so no call of theirs goes through a JavaScript
# trampoline. The engine's guards are plain blocks natively; what catches a throw as part of its work is compiled
# with exceptions: the package loader and the linker (a missing or broken package: appThrowf), the map load, the
# sound table's lookups, FEAST's lexer and parser, Golem's agent compiler and the renderer's draw guard. A throw
# from anywhere reaches them through the frames between, as natively (those frames run no destructors). None of
# these encloses the frame yield, which Asyncify cannot carry through a trampoline.
if(EMSCRIPTEN)
  set(_u2_web_eh
    Core     Source/Core/Src/UnObj.cpp
    Core     Source/Core/Src/UnLinker.cpp
    Engine   Source/Engine/Src/UnGame.cpp
    Feast    Source/Feast/Src/LexMain.cpp
    Feast    Source/Feast/Src/PrsMain.cpp
    OpenGLDrv Source/OpenGLDrv/Src/OpenGLRenderInterface.cpp)
  if(U2_IS_RETAIL)
    list(APPEND _u2_web_eh
      U2       Source/U2/Src/Retail/USoundTable.cpp
      GlmLib   Source/GlmLib/Src/GlmAgent.cpp)
  endif()
  while(_u2_web_eh)
    list(POP_FRONT _u2_web_eh _t _f)
    set_source_files_properties(${CMAKE_SOURCE_DIR}/${_f} TARGET_DIRECTORY ${_t} PROPERTIES COMPILE_OPTIONS -fexceptions)
  endwhile()
endif()

#-----------------------------------------------------------------------------
# Programs: the game (u2xmp-bin for XMP, unreal2-bin for the retail game) and ucc-bin (the commandlets), at the top
# of the build folder
#-----------------------------------------------------------------------------

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# Static link: every package whole (-Wl,--whole-archive), so the class and native registrants (IMPLEMENT_CLASS,
# IMPLEMENT_FUNCTION's static lists, Golem's own) survive, and -Wl,-export-dynamic, so appGetDllHandle finds a
# linked-in package by its GLoaded<Package> symbol: the registration of the XMP Linux build.
if(U2_IS_RETAIL)
  set(U2_GAME_PACKAGES U2Dialog U2AI U2 UI ParticleSystems Legend UWeb IpDrv Fire Engine Core GlmLib)
  set(U2_PROGRAM_NAME unreal2-bin)
else()
  set(U2_GAME_PACKAGES Vehicles U2 UI ParticleSystems Legend UWeb IpDrv Fire Engine Core)
  set(U2_PROGRAM_NAME u2xmp-bin)
endif()
set(U2_CLIENT_PACKAGES OpenGLDrv OpenGL4Drv ALAudio SDL2Drv ${U2_GAME_PACKAGES})
if(ANDROID OR EMSCRIPTEN)
  list(PREPEND U2_CLIENT_PACKAGES GL4ESDrv)
endif()
if(EMSCRIPTEN AND NOT U2_IS_RETAIL)
  list(PREPEND U2_CLIENT_PACKAGES WebRTCDrv)
endif()
set(U2_LINK_LIBRARIES Feast metoolkit_decomp::all ${U2_MUSIC_TARGET} roq zlib vorbis ogg u2_libm)

option(UE_BUILD_GLTEST "Build GLTest, which draws synthetic scenes through the GL render devices" OFF)
if(UE_BUILD_GLTEST AND NOT ANDROID AND NOT EMSCRIPTEN AND NOT MINGW)
  add_subdirectory(Source/GLTest)
endif()

# Android and the web: the game only (libUnreal2.so; SDLLaunch.{js,wasm,data}), no ucc-bin.
if(NOT ANDROID AND NOT EMSCRIPTEN)
  add_subdirectory(Source/UCC)
endif()
add_subdirectory(Source/SDLLaunch)

# Android: the process set-up bridge (libu2_android_bridge.so), loaded by GameActivity's static block and called before
# SDL_main: it sets U2_ANDROID_BASEDIR (Core's appBaseDir) and makes the game folder's System/ the working directory.
if(ANDROID)
  add_library(u2_android_bridge SHARED ${CMAKE_SOURCE_DIR}/Android/app/src/main/cpp/android_bridge.cpp)
  target_link_libraries(u2_android_bridge android log)
endif()
