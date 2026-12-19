#=============================================================================
# UCC - the commandlet host, ucc-bin (ucc.exe on Windows): `ucc-bin verifyclasses`, `layoutdump`, `u2sdump`,
# `server <map>`, ... Sources: tools/msvcabi/build.py --list UCC.
#=============================================================================

u2_sources(UCC UCC_SRC UCC_INC)
add_executable(UCC ${UCC_SRC})
if(MINGW)
  set_target_properties(UCC PROPERTIES OUTPUT_NAME ucc)
else()
  set_target_properties(UCC PROPERTIES OUTPUT_NAME ucc-bin)
endif()
target_include_directories(UCC PRIVATE ${UCC_INC})

# `ucc-bin verifyclasses` checks the members of every class the generated headers declare (Src/UCCNative.h). (XMP's
# generated headers carry their own lists, which UCC.cpp includes.)
if(U2_IS_RETAIL)
  set(UCC_VERIFY_HEADERS
    ${CMAKE_SOURCE_DIR}/Source/Engine/Inc/Retail/EngineClasses.h
    ${CMAKE_SOURCE_DIR}/Source/IpDrv/Inc/Retail/IpDrvClasses.h
    ${CMAKE_SOURCE_DIR}/Source/Legend/Inc/Retail/LegendClasses.h
    ${CMAKE_SOURCE_DIR}/Source/ParticleSystems/Inc/Retail/ParticleSystemsClasses.h
    ${CMAKE_SOURCE_DIR}/Source/UI/Inc/Retail/UIClasses.h
    ${CMAKE_SOURCE_DIR}/Source/U2/Inc/Retail/U2Classes.h
    ${CMAKE_SOURCE_DIR}/Source/U2AI/Inc/U2AIClasses.h
    ${CMAKE_SOURCE_DIR}/Source/U2Dialog/Inc/U2DialogClasses.h)
  add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/UCCVerifyRetail.h
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/dev/verify-lists.py ${CMAKE_CURRENT_BINARY_DIR}/UCCVerifyRetail.h ${UCC_VERIFY_HEADERS}
    DEPENDS ${CMAKE_SOURCE_DIR}/tools/dev/verify-lists.py ${UCC_VERIFY_HEADERS}
    COMMENT "verifyclasses lists")
  target_sources(UCC PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/UCCVerifyRetail.h)
  target_include_directories(UCC PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
endif()

# Every package whole (the registration: root CMakeLists), SDL2Drv too: commandlets that load content ask the
# ini's viewport manager for its settings.
if(MINGW)
  # A console program; the C++ runtime and winpthread are static (root options), so it imports system DLLs only
  # (ws2_32: IpDrv's WinSock; the rest SDL2's). Every name is exported: verifyclasses looks a class's C++ up in the
  # program by name (Src/UCCNative.h); appGetDllHandle answers "linked in" for every package on Windows.
  target_link_libraries(UCC PRIVATE
    -Wl,--whole-archive SDL2Drv Editor ${U2_GAME_PACKAGES} -Wl,--no-whole-archive
    ${U2_LINK_LIBRARIES} SDL2::SDL2-static
    ws2_32 winmm ole32 oleaut32 imm32 version setupapi gdi32 user32 shell32 advapi32 m)
  target_link_options(UCC PRIVATE -Wl,--export-all-symbols)
  return()
endif()
target_link_libraries(UCC PRIVATE
  -Wl,--whole-archive SDL2Drv Editor ${U2_GAME_PACKAGES} -Wl,--no-whole-archive
  ${U2_LINK_LIBRARIES} SDL2::SDL2-static dl pthread m)
# appGetDllHandle finds a linked-in package by looking up its GLoaded<Package> symbol in the program; '.' finds the
# libraries beside the program when it runs from System/.
target_link_options(UCC PRIVATE -Wl,-export-dynamic -Wl,-rpath,.)
