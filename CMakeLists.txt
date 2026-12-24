cmake_minimum_required(VERSION 3.28)
project(ARKVION LANGUAGES C CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_CXX_MODULE_STD OFF)

if (NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
  set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS Debug Release RelWithDebInfo MinSizeRel)
endif()

option(ARKVION_BUILD_GAME "Build the Vulkan client and compile its shaders" ON)
option(ARKVION_LTO "Link-time optimisation for the Vulkan client in Release builds (Clang)" ON)
option(ARKVION_ASAN "AddressSanitizer for the Vulkan client in Debug builds (Clang)" OFF)

set(ARKVION_GAME_DIR "${CMAKE_BINARY_DIR}/$<CONFIG>")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")

find_package(Threads REQUIRED)

function(arkvion_configure_target target)
  if (MSVC)
    target_compile_options(${target} PRIVATE /W4 /utf-8 /permissive- /Zc:__cplusplus /Zc:inline)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
  target_compile_options(${target} PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wno-missing-field-initializers>)
  target_compile_definitions(${target} PRIVATE
    NOMINMAX WIN32_LEAN_AND_MEAN
    $<$<CONFIG:Debug,RelWithDebInfo>:ARKVION_DIAGNOSTICS>
  )
  target_include_directories(${target} PUBLIC src)
  target_compile_features(${target} PUBLIC cxx_std_23)
endfunction()

add_library(voxel_core STATIC
  src/engine/voxel/VoxelWorld.cpp
  src/engine/voxel/GreedyMesher.cpp
  src/engine/voxel/ChunkVisibility.cpp
  src/engine/voxel/Lighting.cpp
  src/engine/voxel/Noise.cpp
  src/engine/voxel/Terrain.cpp
  src/engine/voxel/Biomes.cpp
  src/engine/voxel/BiomeColors.cpp
  src/engine/voxel/BiomeTintField.cpp
  src/engine/voxel/Features.cpp
  src/engine/voxel/WorldGenerator.cpp
  src/engine/voxel/DungeonBuilder.cpp
  src/engine/voxel/StarterWorld.cpp
  src/engine/voxel/Village.cpp
  src/engine/voxel/Waystones.cpp
  src/engine/voxel/Ponds.cpp
  src/engine/voxel/VillageBuilders.cpp
  src/engine/voxel/ChunkManager.cpp
  src/engine/voxel/GravityBlocks.cpp
  src/engine/voxel/FluidSimulation.cpp
  src/engine/voxel/WorldSave.cpp
  src/engine/voxel/WorldStorage.cpp
  src/engine/voxel/LegacyWorldImport.cpp
)
arkvion_configure_target(voxel_core)
target_link_libraries(voxel_core PUBLIC Threads::Threads)

add_library(engine_core STATIC
  src/engine/core/Settings.cpp
  src/engine/gfx/RangeAllocator.cpp
)
arkvion_configure_target(engine_core)

add_library(audio_core STATIC
  src/engine/audio/Impact.cpp
  src/engine/audio/SoundSynth.cpp
  src/engine/audio/Thunder.cpp
  src/engine/audio/VoiceSynth.cpp
  src/engine/audio/SoundBank.cpp
  src/engine/audio/Echo.cpp
  src/engine/audio/Mixer.cpp
)
arkvion_configure_target(audio_core)

if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/glm/glm/glm.hpp")
  add_library(game_core STATIC
    src/engine/render/Atmosphere.cpp
    src/engine/render/AvatarAnimator.cpp
    src/engine/render/AvatarModel.cpp
    src/engine/render/Lamps.cpp
    src/engine/render/Weather.cpp
    src/engine/render/Wind.cpp
    src/engine/render/Lightning.cpp
    src/engine/render/DebugText.cpp
    src/engine/render/InterfaceAssets.cpp
    src/engine/render/InterfaceCanvas.cpp
    src/engine/render/DiagnosticsOverlay.cpp
    src/engine/render/MaterialPacking.cpp
    src/engine/render/ShadowCascades.cpp
    src/engine/render/ShadowSchedule.cpp
    src/engine/render/DynamicResolution.cpp
    src/game/Player.cpp
    src/game/Debris.cpp
    src/game/Hands.cpp
    src/game/HeldItem.cpp
    src/game/EditHistory.cpp
    src/game/Stride.cpp
    src/game/RoomSense.cpp
    src/game/Soundscape.cpp
    src/game/Backdrop.cpp
    src/game/Session.cpp
    src/game/SessionActions.cpp
    src/game/SessionScene.cpp
    src/game/chat/Chat.cpp
    src/game/chat/Commands.cpp
    src/game/items/Items.cpp
    src/game/items/ItemModels.cpp
    src/game/items/Inventory.cpp
    src/game/items/Recipes.cpp
    src/game/survival/Vitals.cpp
    src/game/survival/Mining.cpp
    src/game/survival/Containers.cpp
    src/game/survival/Drops.cpp
    src/game/survival/Goals.cpp
    src/game/SessionCombat.cpp
    src/game/SessionWorld.cpp
    src/game/combat/Fighter.cpp
    src/game/progress/Skills.cpp
    src/game/progress/Chronicle.cpp
    src/game/world/Regions.cpp
    src/game/world/Rift.cpp
    src/game/ui/JournalScreen.cpp
    src/game/mobs/Body.cpp
    src/game/mobs/Creatures.cpp
    src/game/mobs/MobKinds.cpp
    src/game/mobs/MobModels.cpp
    src/game/mobs/Pathfinder.cpp
    src/game/world/Record.cpp
    src/game/world/SavedGame.cpp
    src/game/world/WorldLibrary.cpp
    src/game/ui/Ui.cpp
    src/game/ui/GameHud.cpp
    src/game/ui/PackScreen.cpp
    src/game/ui/Menus.cpp
  )
  arkvion_configure_target(game_core)
  target_include_directories(game_core SYSTEM PUBLIC external/glm)
  target_link_libraries(game_core PUBLIC voxel_core engine_core audio_core)
endif()

if (ARKVION_BUILD_GAME)
  if (NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/glfw/CMakeLists.txt")
    message(FATAL_ERROR
      "external/glfw is missing. Clone GLFW with: git clone https://github.com/glfw/glfw.git external/glfw")
  endif()
  if (NOT TARGET game_core)
    message(FATAL_ERROR
      "external/glm is missing. Clone GLM with: git clone https://github.com/g-truc/glm.git external/glm")
  endif()

  if (NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/miniaudio/miniaudio.h")
    message(FATAL_ERROR
      "external/miniaudio is missing. It comes with the game source; it is also at https://github.com/mackron/miniaudio")
  endif()

  find_package(Vulkan REQUIRED)

  set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
  set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
  add_subdirectory(external/glfw)

  add_library(miniaudio STATIC external/miniaudio/miniaudio.c)
  target_include_directories(miniaudio SYSTEM PUBLIC external/miniaudio)
  target_compile_definitions(miniaudio PUBLIC
    MA_NO_DECODING MA_NO_ENCODING MA_NO_GENERATION MA_NO_ENGINE MA_NO_NODE_GRAPH MA_NO_RESOURCE_MANAGER MA_NO_JACK
  )
  target_link_libraries(miniaudio PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
  if (UNIX)
    target_link_libraries(miniaudio PUBLIC m)
  endif()

  add_library(engine STATIC
    src/engine/audio/AudioDevice.cpp
    src/engine/gfx/AvatarRenderer.cpp
    src/engine/gfx/InterfaceTextures.cpp
    src/engine/gfx/BiomeTintMap.cpp
    src/engine/gfx/PrecipitationMap.cpp
    src/engine/gfx/ChunkRenderer.cpp
    src/engine/gfx/GpuTimer.cpp
    src/engine/gfx/PostProcess.cpp
    src/engine/gfx/Commands.cpp
    src/engine/gfx/MaterialLibrary.cpp
    src/engine/gfx/MeshArena.cpp
    src/engine/gfx/NoiseTexture.cpp
    src/engine/gfx/Pipelines.cpp
    src/engine/gfx/Renderer.cpp
    src/engine/gfx/Resources.cpp
    src/engine/gfx/ShadowMap.cpp
    src/engine/gfx/SkyMaps.cpp
    src/engine/gfx/Uploader.cpp
    src/engine/gfx/VulkanContext.cpp
    src/engine/platform/Input.cpp
    src/engine/platform/Window.cpp
  )
  arkvion_configure_target(engine)
  target_link_libraries(engine PUBLIC Vulkan::Vulkan glfw game_core engine_core PRIVATE miniaudio)
  target_compile_definitions(engine PUBLIC GLFW_INCLUDE_NONE)

  add_executable(ARKVION
    src/game/App.cpp
    src/game/GameAudio.cpp
    src/game/main.cpp
  )
  arkvion_configure_target(ARKVION)
  target_link_libraries(ARKVION PRIVATE engine)
  set_target_properties(ARKVION PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${ARKVION_GAME_DIR}"
    PDB_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/symbols/$<CONFIG>"
    VS_DEBUGGER_WORKING_DIRECTORY "${ARKVION_GAME_DIR}"
  )

  if (MSVC)
    target_compile_options(engine PRIVATE $<$<CONFIG:Release,RelWithDebInfo>:/Gy /Gw>)
    target_link_options(ARKVION PRIVATE
      $<$<CONFIG:Debug,RelWithDebInfo>:/DEBUG:FULL>
      $<$<CONFIG:Release,RelWithDebInfo>:/OPT:REF /OPT:ICF /INCREMENTAL:NO>
    )
  endif()

  if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    if (ARKVION_LTO)
      target_compile_options(engine PRIVATE $<$<CONFIG:Release,RelWithDebInfo>:-flto>)
      if (NOT MSVC)
        target_link_options(ARKVION PRIVATE $<$<CONFIG:Release,RelWithDebInfo>:-flto>)
      endif()
    endif()
    if (ARKVION_ASAN)
      target_compile_options(engine PRIVATE $<$<CONFIG:Debug>:-fsanitize=address>)
      if (NOT MSVC)
        target_link_options(ARKVION PRIVATE $<$<CONFIG:Debug>:-fsanitize=address>)
      endif()
    endif()
  endif()

  if (TARGET Vulkan::glslc)
    set(GLSLC Vulkan::glslc)
  else()
    find_program(GLSLC glslc HINTS ENV VULKAN_SDK PATH_SUFFIXES Bin bin REQUIRED)
  endif()

  set(SPIRV_DIR "${CMAKE_BINARY_DIR}/spirv")
  file(MAKE_DIRECTORY "${SPIRV_DIR}")
  file(GLOB SHADER_SOURCES CONFIGURE_DEPENDS shaders/*.vert shaders/*.frag)
  file(GLOB SHADER_INCLUDES CONFIGURE_DEPENDS shaders/*.glsl)

  set(SPIRV_FILES "")
  foreach(source IN LISTS SHADER_SOURCES)
    get_filename_component(name ${source} NAME)
    set(output "${SPIRV_DIR}/${name}.spv")
    add_custom_command(
      OUTPUT ${output}
      COMMAND ${GLSLC} -O ${source} -o ${output}
      MAIN_DEPENDENCY ${source}
      DEPENDS ${SHADER_INCLUDES}
      VERBATIM
    )
    list(APPEND SPIRV_FILES ${output})
  endforeach()

  add_custom_target(ARKVIONRuntimeFiles
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${ARKVION_GAME_DIR}/shaders" "${ARKVION_GAME_DIR}/interface"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${ARKVION_GAME_DIR}/shaders"
    COMMAND ${CMAKE_COMMAND} -E copy ${SPIRV_FILES} "${ARKVION_GAME_DIR}/shaders"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets/interface" "${ARKVION_GAME_DIR}/interface"
    DEPENDS ${SPIRV_FILES}
    VERBATIM
  )
  add_dependencies(ARKVION ARKVIONRuntimeFiles)
endif()

include(CTest)
if (BUILD_TESTING)
  function(arkvion_add_test name library)
    add_executable(${name} tests/${name}.cpp)
    arkvion_configure_target(${name})
    target_link_libraries(${name} PRIVATE ${library})
    add_test(NAME ${name} COMMAND ${name})
  endfunction()

  arkvion_add_test(voxel_world_smoke voxel_core)
  arkvion_add_test(terrain_generator_smoke voxel_core)
  arkvion_add_test(village_smoke voxel_core)
  arkvion_add_test(biome_colors_smoke voxel_core)
  arkvion_add_test(plants_smoke voxel_core)
  arkvion_add_test(landforms_smoke voxel_core)
  arkvion_add_test(precipitation_ceiling_smoke voxel_core)
  arkvion_add_test(voxel_chunk_mesh_smoke voxel_core)
  arkvion_add_test(voxel_ao_smoke voxel_core)
  arkvion_add_test(chunk_manager_smoke voxel_core)
  arkvion_add_test(block_editing_smoke voxel_core)
  arkvion_add_test(world_storage_smoke voxel_core)
  arkvion_add_test(world_reload_smoke voxel_core)
  arkvion_add_test(lighting_smoke voxel_core)
  arkvion_add_test(lighting_async_smoke voxel_core)
  arkvion_add_test(gravity_blocks_smoke voxel_core)
  arkvion_add_test(fluid_simulation_smoke voxel_core)
  arkvion_add_test(water_probe voxel_core)
  arkvion_add_test(water_persistence_smoke voxel_core)
  arkvion_add_test(range_allocator_smoke engine_core)
  arkvion_add_test(settings_smoke engine_core)
  arkvion_add_test(sound_smoke audio_core)
  arkvion_add_test(packed_vertex_smoke voxel_core)
  arkvion_add_test(chunk_visibility_smoke voxel_core)
  arkvion_add_test(dirty_chunks_smoke voxel_core)
  arkvion_add_test(materials_smoke voxel_core)
  target_compile_definitions(materials_smoke PRIVATE ARKVION_SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/shaders")
  arkvion_add_test(building_blocks_smoke voxel_core)
  if (TARGET game_core)
    arkvion_add_test(atmosphere_smoke game_core)
    arkvion_add_test(weather_smoke game_core)
    arkvion_add_test(lamps_smoke game_core)
    arkvion_add_test(shadow_cascades_smoke game_core)
    arkvion_add_test(shadow_cull_smoke game_core)
    arkvion_add_test(shadow_schedule_smoke game_core)
    arkvion_add_test(temporal_smoke game_core)
    arkvion_add_test(dynamic_resolution_smoke game_core)
    arkvion_add_test(terrain_culling_smoke game_core)
    arkvion_add_test(player_smoke game_core)
    arkvion_add_test(building_tools_smoke game_core)
    arkvion_add_test(soundscape_smoke game_core)
    arkvion_add_test(material_packing_smoke game_core)
    arkvion_add_test(avatar_smoke game_core)
    arkvion_add_test(items_smoke game_core)
    arkvion_add_test(worlds_smoke game_core)
    arkvion_add_test(creatures_smoke game_core)
    arkvion_add_test(session_smoke game_core)
    arkvion_add_test(progress_smoke game_core)
    arkvion_add_test(interface_smoke game_core)
    target_compile_definitions(interface_smoke PRIVATE ARKVION_INTERFACE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets/interface")
  endif()
endif()
