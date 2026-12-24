#=============================================================================
# GLTest - draws synthetic scenes through a GL render device and writes them as PPM files, without game assets
# (UE_BUILD_GLTEST=ON; native Linux). tools/dev/gltest/run.sh compares the devices with it.
#=============================================================================

add_executable(GLTest Src/GLTest.cpp)
set_target_properties(GLTest PROPERTIES OUTPUT_NAME GLTest.bin RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
target_include_directories(GLTest PRIVATE ${CMAKE_SOURCE_DIR}/Source/Engine/Src ${CMAKE_SOURCE_DIR}/Source/OpenGLDrv/Inc/linuxGL)
# Every package whole, as SDLLaunch and UCC link them (the registration: root CMakeLists).
target_link_libraries(GLTest PRIVATE
  -Wl,--whole-archive OpenGLDrv OpenGL4Drv ${U2_GAME_PACKAGES} -Wl,--no-whole-archive
  ${U2_LINK_LIBRARIES} SDL2::SDL2-static dl pthread m)
target_link_options(GLTest PRIVATE -Wl,-export-dynamic)
