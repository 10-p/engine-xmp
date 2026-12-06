# The packages of the native build, with the file lists of the wine build.
#
# tools/msvcabi/build.py holds the one list of sources per package (a Visual Studio project's list with the retail
# game's changes, or globs), which the wine build (the stock binary layout) compiles. The native build reads it
# through `build.py --list <Package>` (`--list --xmp` for XMP: the projects' own lists): the game's set, minus what
# only the stock binary layout needs ('native_exclude'), plus the native platform files ('native_src'). A change to
# build.py, to a project file, or to a globbed folder makes CMake read the lists again.

find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(U2_BUILD_PY ${CMAKE_SOURCE_DIR}/tools/msvcabi/build.py)
set_property(DIRECTORY ${CMAKE_SOURCE_DIR} APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${U2_BUILD_PY})

# u2_sources(<build.py name> <sources var> <include folders var>)
function(u2_sources name src_var inc_var)
  set(game)
  if(NOT U2_IS_RETAIL)
    set(game --xmp)
  endif()
  execute_process(COMMAND ${Python3_EXECUTABLE} -I ${U2_BUILD_PY} --list ${game} ${name}
                  OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE rc)
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "build.py --list ${name} failed: ${err}")
  endif()
  string(REPLACE "\n" ";" lines "${out}")
  set(src)
  set(inc)
  foreach(line IN LISTS lines)
    if(line MATCHES "^src (.+)$")
      list(APPEND src "${CMAKE_MATCH_1}")
    elseif(line MATCHES "^inc (.+)$")
      # The wine build's Karma headers are the SDK's of the source drop; natively every module takes the fetched
      # metoolkit-karma-decomp's (global, root CMakeLists), the ones the recovered Karma is compiled with.
      set(dir "${CMAKE_MATCH_1}")
      if(NOT dir MATCHES "/Thirdparty/metoolkit/include$")
        list(APPEND inc "${dir}")
      endif()
    elseif(line MATCHES "^dep (.+)$")
      set_property(DIRECTORY ${CMAKE_SOURCE_DIR} APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_MATCH_1}")
    elseif(line MATCHES "^glob (.+)$")
      file(GLOB _unused CONFIGURE_DEPENDS "${CMAKE_MATCH_1}")
    endif()
  endforeach()
  if(NOT src)
    message(FATAL_ERROR "build.py --list ${name}: no sources")
  endif()
  set(${src_var} ${src} PARENT_SCOPE)
  set(${inc_var} ${inc} PARENT_SCOPE)
endfunction()

# u2_package(<Name> [LIST <build.py name>] [DEPS <targets>...] [PUBLIC_INCLUDES <dirs>...] [DEFINES <defs>...])
#
# A package as a static library: its sources and private include folders from build.py --list (LIST, default
# <Name>), Source/<Name>/Inc public. GPackage names the package's G<Name>Package (Core/Inc/UnObjBas.h,
# __STATIC_LINK); <NAME>_API is empty (no DLL imports or exports in one binary).
function(u2_package name)
  cmake_parse_arguments(P "" "LIST" "DEPS;PUBLIC_INCLUDES;DEFINES" ${ARGN})
  if(NOT P_LIST)
    set(P_LIST ${name})
  endif()
  u2_sources(${P_LIST} src inc)
  string(TOUPPER ${name} upper)
  add_library(${name} STATIC ${src})
  set(pub)
  if(IS_DIRECTORY ${CMAKE_SOURCE_DIR}/Source/${name}/Inc)
    set(pub ${CMAKE_SOURCE_DIR}/Source/${name}/Inc)
  endif()
  target_include_directories(${name} PUBLIC ${pub} ${P_PUBLIC_INCLUDES} PRIVATE ${inc})
  target_compile_definitions(${name} PRIVATE GPackage=G${name}Package ThisPackage=${name} ${upper}_API= ${P_DEFINES})
  target_link_libraries(${name} PUBLIC ${P_DEPS})
endfunction()
