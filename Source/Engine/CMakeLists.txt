#=============================================================================
# Engine - actors, levels, rendering front end, networking, script natives; the retail game's own parts in
# Src/Retail (Golem meshes, render iterators, emitters, the old terrain, DirectMusic glue). Sources:
# tools/msvcabi/build.py --list Engine (the project's list, with the retail changes for the retail game).
#=============================================================================

# Golem (the retail game): the Engine draws and animates the game's meshes through it. Karma: the engine's physics
# bridge. RoQ and IFC: headers the engine headers include.
if(U2_IS_RETAIL)
  set(_engine_golem GlmLib)
else()
  set(_engine_golem)
endif()
u2_package(Engine DEPS Core ${_engine_golem} metoolkit_decomp::all roq ${U2_MUSIC_TARGET}
           PUBLIC_INCLUDES ${CMAKE_SOURCE_DIR}/Thirdparty/RoQ/Inc ${CMAKE_SOURCE_DIR}/Thirdparty/IFC/Inc)

# The game's music: U2Music in place of DirectMusic (Retail/UnMusicScript.cpp), when the player library is there.
if(U2_MUSIC_TARGET)
  target_compile_definitions(Engine PRIVATE U2_PORTABLE_MUSIC=1)
endif()
