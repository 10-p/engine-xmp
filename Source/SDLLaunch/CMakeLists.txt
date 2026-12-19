#=============================================================================
# SDLLaunch - the game, u2xmp-bin (XMP) or unreal2-bin (the retail game), u2xmp.exe or unreal2.exe on Windows: the
# engine loop over SDL2Drv, OpenGLDrv and ALAudio. On Android the same game as libUnreal2.so, which SDLActivity loads
# and whose SDL_main it calls (Src/SDLLaunchAndroid.cpp).
# Sources: tools/msvcabi/build.py --list SDLLaunch.
#=============================================================================

u2_sources(SDLLaunch SDLLAUNCH_SRC SDLLAUNCH_INC)
if(ANDROID)
  add_library(SDLLaunch SHARED ${SDLLAUNCH_SRC})
  # libUnreal2.so: GameActivity.getLibraries()'s last entry.
  set_target_properties(SDLLaunch PROPERTIES OUTPUT_NAME Unreal2 PREFIX "lib" SUFFIX ".so")
elseif(MINGW)
  add_executable(SDLLaunch ${SDLLAUNCH_SRC})
  # The program's name without "-bin".
  string(REGEX REPLACE "-bin$" "" U2_WINDOWS_PROGRAM_NAME ${U2_PROGRAM_NAME})
  set_target_properties(SDLLaunch PROPERTIES OUTPUT_NAME ${U2_WINDOWS_PROGRAM_NAME})
else()
  add_executable(SDLLaunch ${SDLLAUNCH_SRC})
  set_target_properties(SDLLaunch PROPERTIES OUTPUT_NAME ${U2_PROGRAM_NAME})
endif()
target_include_directories(SDLLaunch PRIVATE ${SDLLAUNCH_INC})

if(ANDROID)
  # Every package whole (the registration: root CMakeLists), SDL2 (libSDL2.so) and the system libraries SDL and the
  # driver need (bionic has pthread and m in libc). libopenal.so is packaged, never linked: ALAudio loads it once the
  # engine's allocator exists. -export-dynamic keeps the GLoaded<Package> lookup's symbols and SDL_main exported.
  target_link_libraries(SDLLaunch PRIVATE
    -Wl,--whole-archive ${U2_CLIENT_PACKAGES} -Wl,--no-whole-archive
    ${U2_LINK_LIBRARIES} SDL2::SDL2-static GLESv2 EGL log android dl m)
  target_link_options(SDLLaunch PRIVATE -Wl,-export-dynamic)
  return()
endif()

if(EMSCRIPTEN)
  # The web: a bare loader SDLLaunch.{js,wasm,data} and its meta.json in this folder, which the frontend's page hosts
  # (its glue on Module.UE, the vendored shims of vendor/glue baked here). Every package whole, openal-soft static.
  set_target_properties(SDLLaunch PROPERTIES OUTPUT_NAME SDLLaunch SUFFIX ".js"
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
  target_link_libraries(SDLLaunch PRIVATE
    -Wl,--whole-archive ${U2_CLIENT_PACKAGES} -Wl,--no-whole-archive
    ${U2_LINK_LIBRARIES} OpenAL SDL2::SDL2-static)
  if(UE_WEB_PERF)
    # The shipping build: optimised at the link, no assertions, no debug information; the side symbol map
    # (SDLLaunch.js.symbols) names a crash's functions offline and is never published. Exception catching stays on:
    # openal-soft reports every AL error by throwing and catching it (the engine's own objects carry no landing pads).
    target_link_options(SDLLaunch PRIVATE -O3 -g0 --emit-symbol-map -sASSERTIONS=0 -sSTACK_OVERFLOW_CHECK=0
      -sNO_DISABLE_EXCEPTION_CATCHING -sEXCEPTION_STACK_TRACES)
  else()
    target_link_options(SDLLaunch PRIVATE -g -sASSERTIONS=2 -sSTACK_OVERFLOW_CHECK=2 -sNO_DISABLE_EXCEPTION_CATCHING)
  endif()
  set(_web_glue ${CMAKE_SOURCE_DIR}/vendor/glue)
  if(U2_IS_RETAIL)
    set(_web_ini ${CMAKE_SOURCE_DIR}/Engine/Config/web)
  else()
    set(_web_ini ${CMAKE_SOURCE_DIR}/Engine/Config/xmp/web)
  endif()
  target_link_options(SDLLaunch PRIVATE
    # The retail game's own stack: 2 MB, as the stock programs have it.
    -sSTACK_SIZE=2097152
    # Asyncify only for the frame yield (ufront_wait_frame, an EM_ASYNC_JS: the import list's default covers it),
    # which the main loop (inlined into main) calls: only the functions between the thread's entry and the loop are
    # instrumented (the pthread's start through dynCall_ii, _main_thread, __main_void, main), which keeps every other
    # function's frame its own size (the browser thread's stack holds the dialogue importer's and the garbage
    # collector's recursion) and the code fast. A name the optimiser inlined first (__main_void at -O3) is reported
    # missing at the link. appSleep and SDL's waits block the engine's thread instead.
    -sASYNCIFY
    "-sASYNCIFY_ONLY=['dynCall_ii','_main_thread','__main_void','main']"
    -sASYNCIFY_STACK_SIZE=262144
    -sFULL_ES2=1
    -sMIN_WEBGL_VERSION=2
    -sMAX_WEBGL_VERSION=2
    -sALLOW_MEMORY_GROWTH=1
    -sINITIAL_MEMORY=268435456
    "-sEXPORTED_RUNTIME_METHODS=['callMain','stringToUTF8','UTF8ToString','HEAPU8','stackSave','stackAlloc','stackRestore','lengthBytesUTF8','PThread']"
    -sFORCE_FILESYSTEM
    # WasmFS with the host's JS backend (vendor/glue/wasmfs-shim.js forwards its hooks to Module.UE.fs.backend): the
    # game's files stay in the page's typed arrays, outside linear memory.
    -sWASMFS
    "-sEXPORTED_FUNCTIONS=['_main','_malloc','_free','_close','_ue_exec_command','_wasmfs_create_jsimpl_backend','_wasmfs_create_file','_ufront_wasmfs_register','_ufront_wasmfs_set_pending']"
    "-sDEFAULT_LIBRARY_FUNCS_TO_INCLUDE=['$ueWorkerBoot']"
    # The engine on a pthread, drawing on the canvas transferred to it (SDL2Viewport.cpp makes its WebGL context
    # there); openal-soft mixes on threads of its own.
    -pthread
    -sPROXY_TO_PTHREAD
    -sOFFSCREENCANVAS_SUPPORT
    "-sOFFSCREENCANVASES_TO_PTHREAD=#canvas"
    -sPTHREAD_POOL_SIZE=4
    "SHELL:--js-library ${_web_glue}/wasmfs-shim.js"
    "SHELL:--js-library ${_web_glue}/webgl-shim.js"
    "SHELL:--js-library ${_web_glue}/net-shim.js"
    # The web inis (Engine/Config/web, XMP's Engine/Config/xmp/web: tools/dev/sync-web-ini.py), from which the
    # engine makes the game's ini (Unreal2.ini, U2XMP.ini) and User.ini on a first start; the frontend's manifest
    # leaves the game folder's own out.
    "SHELL:--preload-file ${_web_ini}/Default.ini@/System/Default.ini"
    "SHELL:--preload-file ${_web_ini}/DefUser.ini@/System/DefUser.ini"
  )
  # The preloaded inis, the shims and the descriptor's writer are link inputs CMake cannot see in link options.
  set_property(TARGET SDLLaunch APPEND PROPERTY LINK_DEPENDS
    ${_web_ini}/Default.ini ${_web_ini}/DefUser.ini
    ${_web_glue}/wasmfs-shim.js ${_web_glue}/webgl-shim.js ${_web_glue}/net-shim.js
    ${CMAKE_SOURCE_DIR}/tools/web/emit-artifact-meta.mjs)

  # Emscripten's client-side vertex arrays (FULL_ES2) copy a draw through 2 MB temporary buffers; a level's large
  # batches need more: 16 MB, checked (engine-ut2004).
  add_custom_command(TARGET SDLLaunch POST_BUILD
    COMMAND sed -i "s/MAX_TEMP_BUFFER_SIZE:[[:space:]]*[0-9][0-9]*/MAX_TEMP_BUFFER_SIZE:16777216/" "$<TARGET_FILE_DIR:SDLLaunch>/SDLLaunch.js"
    COMMAND sh -c "grep -qE 'MAX_TEMP_BUFFER_SIZE:[[:space:]]*16777216[[:space:]]*,' \"$<TARGET_FILE_DIR:SDLLaunch>/SDLLaunch.js\" || { echo 'ERROR: the MAX_TEMP_BUFFER_SIZE change did not apply'; exit 1; }"
    COMMENT "WebGL temporary vertex buffers 2 MB -> 16 MB"
    VERBATIM)

  # meta.json after the loader is final: the ABI version from the vendored ue_abi.h, the fetched libraries.
  file(STRINGS ${_web_glue}/ue_abi.h _ue_abi_line REGEX "define[ \t]+UE_ABI_VERSION")
  string(REGEX MATCH "([0-9]+)" UE_ABI_VERSION "${_ue_abi_line}")
  set(META_EMCC "unknown")
  if(EXISTS "${EMSCRIPTEN_ROOT_PATH}/emscripten-version.txt")
    file(READ "${EMSCRIPTEN_ROOT_PATH}/emscripten-version.txt" _emcc_ver)
    string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" META_EMCC "${_emcc_ver}")
  endif()
  include(${CMAKE_SOURCE_DIR}/cmake/ArtifactDeps.cmake)
  # The frontend target: unreal2 for the retail game, xmp for XMP.
  if(U2_IS_RETAIL)
    set(META_TARGET unreal2)
  else()
    set(META_TARGET xmp)
  endif()
  set(META_DEPS)
  ufront_artifact_dep(META_DEPS gl4es GL4ES "${GL4ES_GIT_REPOSITORY}" "${GL4ES_GIT_TAG}")
  ufront_artifact_dep(META_DEPS karma MetoolkitKarmaDecomp "${KARMA_DECOMP_GIT_REPOSITORY}" "${KARMA_DECOMP_GIT_TAG}")
  ufront_artifact_dep(META_DEPS openal-soft OpenALSoft "${OPENALSOFT_GIT_REPOSITORY}" "${OPENALSOFT_GIT_TAG}")
  ufront_artifact_dep(META_DEPS core-math CoreMath "${CORE_MATH_GIT_REPOSITORY}" "${CORE_MATH_GIT_TAG}")
  find_program(NODE_EXECUTABLE node REQUIRED)
  add_custom_command(TARGET SDLLaunch POST_BUILD
    COMMAND ${NODE_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/web/emit-artifact-meta.mjs
      --out=$<TARGET_FILE_DIR:SDLLaunch> --abi=${UE_ABI_VERSION} --emcc=${META_EMCC} --target=${META_TARGET} ${META_DEPS}
    COMMENT "Writing the artifact's meta.json"
    VERBATIM)
  return()
endif()

if(MINGW)
  # Windows: every package whole (the registration: root CMakeLists), SDL2 and the system libraries it and the engine
  # need (opengl32: the context; ws2_32: IpDrv's WinSock); the C++ runtime and winpthread are static (root options).
  # Nothing is exported: appGetDllHandle answers "linked in" for every package on Windows.
  # A Windows-subsystem program like Legend's U2XMP.exe and Unreal2.exe (no console window; the log is System/U2XMP.log
  # or System/Unreal2.log). MinGW's CRT calls main() for either subsystem.
  set_target_properties(SDLLaunch PROPERTIES WIN32_EXECUTABLE TRUE)
  target_link_libraries(SDLLaunch PRIVATE
    -Wl,--whole-archive ${U2_CLIENT_PACKAGES} -Wl,--no-whole-archive
    ${U2_LINK_LIBRARIES} SDL2::SDL2-static
    opengl32 ws2_32 winmm ole32 oleaut32 imm32 version setupapi gdi32 user32 shell32 advapi32 m)
  # OpenAL Soft's implementation DLL beside the program, as OpenAL32.dll, the name ALAudio's AL_DLL asks for; loaded
  # when the audio device starts, so it is in no import table.
  include(${CMAKE_SOURCE_DIR}/cmake/OpenALMingw.cmake)
  add_custom_command(TARGET SDLLaunch POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${OPENAL_MINGW_RUNTIME_DLL}"
            "$<TARGET_FILE_DIR:SDLLaunch>/${OPENAL_MINGW_RUNTIME_DLL_NAME}"
    COMMENT "Copying ${OPENAL_MINGW_RUNTIME_DLL_NAME} (OpenAL Soft) beside ${U2_WINDOWS_PROGRAM_NAME}.exe; ALAudio loads it")
  return()
endif()

# Every package whole (the registration: root CMakeLists).
target_link_libraries(SDLLaunch PRIVATE
  -Wl,--whole-archive ${U2_CLIENT_PACKAGES} -Wl,--no-whole-archive
  ${U2_LINK_LIBRARIES} SDL2::SDL2-static dl pthread m)
# appGetDllHandle finds a linked-in package by looking up its GLoaded<Package> symbol in the program; '.' finds
# libopenal.so beside the program when it runs from System/.
target_link_options(SDLLaunch PRIVATE -Wl,-export-dynamic -Wl,-rpath,.)

# U2_KARMA_TRACE: the Karma call trace (Source/KarmaTrace): every reference to a function of KarmaTraceWrap.txt goes
# to its logger (-Wl,--wrap), which calls the function; -KARMATRACE=<file> turns it on.
if(U2_KARMA_TRACE)
  set(_kt_dir ${CMAKE_SOURCE_DIR}/Source/KarmaTrace)
  target_sources(SDLLaunch PRIVATE ${_kt_dir}/KarmaTrace.cpp)
  target_include_directories(SDLLaunch PRIVATE ${_kt_dir})
  target_compile_definitions(SDLLaunch PRIVATE U2_KARMA_TRACE=1)
  set_property(DIRECTORY ${CMAKE_SOURCE_DIR} APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_kt_dir}/KarmaTraceWrap.txt)
  file(STRINGS ${_kt_dir}/KarmaTraceWrap.txt _kt_fns)
  foreach(_kt_fn IN LISTS _kt_fns)
    target_link_options(SDLLaunch PRIVATE -Wl,--wrap=${_kt_fn})
  endforeach()
  list(LENGTH _kt_fns _kt_n)
  message(STATUS "Karma trace: ${_kt_n} functions wrapped")
  # karma-replay: a trace's calls made again on this build's Karma, traced the same way (KarmaReplay.cpp).
  add_executable(karma-replay ${_kt_dir}/KarmaReplay.cpp ${_kt_dir}/KarmaTrace.cpp)
  target_include_directories(karma-replay PRIVATE ${_kt_dir})
  target_link_libraries(karma-replay PRIVATE metoolkit_decomp::all pthread m)
  foreach(_kt_fn IN LISTS _kt_fns)
    target_link_options(karma-replay PRIVATE -Wl,--wrap=${_kt_fn})
  endforeach()
endif()

# The bundled openal-soft beside the binary, copied, never linked (DT_NEEDED would load it before the engine's
# allocator exists): libopenal.so (engine-ut2004's name) and libopenal.so.1 (the name ALAudio's AL_DLL asks for).
if(UE_LINUX_OPENALSOFT)
  add_dependencies(SDLLaunch OpenAL)
  add_custom_command(TARGET SDLLaunch POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:OpenAL> $<TARGET_FILE_DIR:SDLLaunch>/libopenal.so
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:OpenAL> $<TARGET_FILE_DIR:SDLLaunch>/libopenal.so.1
    COMMENT "Copying libopenal.so (openal-soft, EAX) beside ${U2_PROGRAM_NAME}; ALAudio loads it")
endif()
