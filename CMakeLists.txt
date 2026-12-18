cmake_minimum_required(VERSION 3.28)
project(ARKVION LANGUAGES C CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
  set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS Debug Release RelWithDebInfo MinSizeRel)
endif()

option(ARKVION_BUILD_GAME "Build the Vulkan client and compile its shaders" ON)
option(LTO "Enable LTO for the Vulkan client in Release/RelWithDebInfo (Clang)" ON)
option(ASAN "Enable AddressSanitizer for the Vulkan client in Debug (Clang)" OFF)

find_package(Threads REQUIRED)

# Settings for our own targets; third-party dependencies do not inherit them.
function(arkvion_configure_target target)
  if (MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive- /Zc:__cplusplus /Zc:inline)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
  # Designated initializers that leave members at their defaults are intended.
  target_compile_options(${target} PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wno-missing-field-initializers>)
  target_compile_definitions(${target} PRIVATE
    NOMINMAX WIN32_LEAN_AND_MEAN
    $<$<CONFIG:Debug,RelWithDebInfo>:ARKVION_DIAGNOSTICS>
  )
  target_include_directories(${target} PUBLIC src)
  target_compile_features(${target} PUBLIC cxx_std_23)
endfunction()

# --- CPU libraries, shared by the client and the tests -----------------------

add_library(voxel_core STATIC
  src/engine/voxel/VoxelWorld.cpp
  src/engine/voxel/GreedyMesher.cpp
  src/engine/voxel/Lighting.cpp
  src/engine/voxel/Noise.cpp
  src/engine/voxel/Terrain.cpp
  src/engine/voxel/Biomes.cpp
  src/engine/voxel/Features.cpp
  src/engine/voxel/WorldGenerator.cpp
  src/engine/voxel/DungeonBuilder.cpp
  src/engine/voxel/StarterWorld.cpp
  src/engine/voxel/ChunkManager.cpp
  src/engine/voxel/GravityBlocks.cpp
  src/engine/voxel/FluidSimulation.cpp
  src/engine/voxel/WorldSave.cpp
)
arkvion_configure_target(voxel_core)
target_link_libraries(voxel_core PUBLIC Threads::Threads)

add_library(texture_core STATIC src/engine/gfx/TextureMipChain.cpp src/engine/gfx/TgaImage.cpp)
arkvion_configure_target(texture_core)

# Settings file and GPU memory bookkeeping: plain C++, no GPU needed.
add_library(engine_core STATIC
  src/engine/core/Settings.cpp
  src/engine/gfx/RangeAllocator.cpp
)
arkvion_configure_target(engine_core)

# Camera, shadow, overlay and player code: needs GLM but no GPU or window.
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/glm/glm/glm.hpp")
  add_library(game_core STATIC
    src/engine/render/Atmosphere.cpp
    src/engine/render/DebugText.cpp
    src/engine/render/DiagnosticsOverlay.cpp
    src/engine/render/Hud.cpp
    src/engine/render/ShadowCascades.cpp
    src/game/Player.cpp
  )
  arkvion_configure_target(game_core)
  target_include_directories(game_core SYSTEM PUBLIC external/glm)
  target_link_libraries(game_core PUBLIC voxel_core)
endif()

# --- Vulkan client -----------------------------------------------------------

if (ARKVION_BUILD_GAME)
  # Source archives carry the submodule declarations but not their contents.
  if (NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/glfw/CMakeLists.txt")
    message(FATAL_ERROR
      "external/glfw is missing. Clone GLFW with: git clone https://github.com/glfw/glfw.git external/glfw")
  endif()
  if (NOT TARGET game_core)
    message(FATAL_ERROR
      "external/glm is missing. Clone GLM with: git clone https://github.com/g-truc/glm.git external/glm")
  endif()

  find_package(Vulkan REQUIRED)

  set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
  set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
  add_subdirectory(external/glfw)

  add_library(engine STATIC
    src/engine/gfx/ChunkRenderer.cpp
    src/engine/gfx/GpuTimer.cpp
    src/engine/gfx/PostProcess.cpp
    src/engine/gfx/MaterialAtlas.cpp
    src/engine/gfx/MeshArena.cpp
    src/engine/gfx/Pipelines.cpp
    src/engine/gfx/Renderer.cpp
    src/engine/gfx/Resources.cpp
    src/engine/gfx/ShadowMap.cpp
    src/engine/gfx/Uploader.cpp
    src/engine/gfx/VulkanContext.cpp
    src/engine/platform/Input.cpp
    src/engine/platform/Window.cpp
  )
  arkvion_configure_target(engine)
  target_link_libraries(engine PUBLIC Vulkan::Vulkan glfw game_core texture_core engine_core)
  # Keeps GLFW from pulling in OpenGL headers.
  target_compile_definitions(engine PUBLIC GLFW_INCLUDE_NONE)

  add_executable(ARKVION
    src/game/App.cpp
    src/game/main.cpp
  )
  arkvion_configure_target(ARKVION)
  target_link_libraries(ARKVION PRIVATE engine)
  set_target_properties(ARKVION PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:ARKVION>")

  if (MSVC)
    target_compile_options(engine PRIVATE $<$<CONFIG:Release,RelWithDebInfo>:/Gy /Gw>)
    target_link_options(ARKVION PRIVATE
      $<$<CONFIG:Debug,RelWithDebInfo>:/DEBUG:FULL>
      $<$<CONFIG:Release,RelWithDebInfo>:/OPT:REF /OPT:ICF /INCREMENTAL:NO>
    )
  endif()

  # clang-cl needs no extra linker flags for either of these.
  if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    if (LTO)
      target_compile_options(engine PRIVATE $<$<CONFIG:Release,RelWithDebInfo>:-flto>)
      if (NOT MSVC)
        target_link_options(ARKVION PRIVATE $<$<CONFIG:Release,RelWithDebInfo>:-flto>)
      endif()
    endif()
    if (ASAN)
      target_compile_options(engine PRIVATE $<$<CONFIG:Debug>:-fsanitize=address>)
      if (NOT MSVC)
        target_link_options(ARKVION PRIVATE $<$<CONFIG:Debug>:-fsanitize=address>)
      endif()
    endif()
  endif()

  # Shaders are compiled into the build tree and, like the assets, copied next
  # to the executable on every build.
  if (TARGET Vulkan::glslc)
    set(GLSLC Vulkan::glslc)
  else()
    find_program(GLSLC glslc HINTS ENV VULKAN_SDK PATH_SUFFIXES Bin bin REQUIRED)
  endif()

  set(SHADER_OUT ${CMAKE_BINARY_DIR}/shaders)
  file(MAKE_DIRECTORY ${SHADER_OUT})
  file(GLOB SHADER_SOURCES CONFIGURE_DEPENDS shaders/*.vert shaders/*.frag)
  file(GLOB SHADER_INCLUDES CONFIGURE_DEPENDS shaders/*.glsl)

  set(SPIRV_FILES "")
  foreach(source IN LISTS SHADER_SOURCES)
    get_filename_component(name ${source} NAME)
    set(output ${SHADER_OUT}/${name}.spv)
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
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${SHADER_OUT} "$<TARGET_FILE_DIR:ARKVION>/shaders"
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets "$<TARGET_FILE_DIR:ARKVION>/assets"
    DEPENDS ${SPIRV_FILES}
    VERBATIM
  )
  add_dependencies(ARKVION ARKVIONRuntimeFiles)
endif()

# --- Tools -------------------------------------------------------------------

option(ARKVION_BUILD_TOOLS "Build the terrain preview tool" ON)
if (ARKVION_BUILD_TOOLS)
  add_executable(terrain_preview tools/terrain_preview.cpp)
  arkvion_configure_target(terrain_preview)
  target_link_libraries(terrain_preview PRIVATE voxel_core)
endif()

# --- Tests -------------------------------------------------------------------

include(CTest)
if (BUILD_TESTING)
  # Tests undefine NDEBUG before including <cassert>, so they also check in
  # Release builds.
  function(arkvion_add_test name library)
    add_executable(${name} tests/${name}.cpp)
    arkvion_configure_target(${name})
    target_link_libraries(${name} PRIVATE ${library})
    add_test(NAME ${name} COMMAND ${name})
  endfunction()

  arkvion_add_test(voxel_world_smoke voxel_core)
  arkvion_add_test(terrain_generator_smoke voxel_core)
  arkvion_add_test(voxel_chunk_mesh_smoke voxel_core)
  arkvion_add_test(voxel_ao_smoke voxel_core)
  arkvion_add_test(chunk_manager_smoke voxel_core)
  arkvion_add_test(block_editing_smoke voxel_core)
  arkvion_add_test(lighting_smoke voxel_core)
  arkvion_add_test(gravity_blocks_smoke voxel_core)
  arkvion_add_test(fluid_simulation_smoke voxel_core)
  arkvion_add_test(texture_mip_streaming_smoke texture_core)
  arkvion_add_test(tga_image_smoke texture_core)
  arkvion_add_test(range_allocator_smoke engine_core)
  arkvion_add_test(settings_smoke engine_core)
  arkvion_add_test(packed_vertex_smoke voxel_core)
  arkvion_add_test(arkvion_texture_coverage_smoke texture_core)
  set_tests_properties(arkvion_texture_coverage_smoke PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  if (TARGET game_core)
    arkvion_add_test(atmosphere_smoke game_core)
    arkvion_add_test(shadow_cascades_smoke game_core)
    arkvion_add_test(shadow_cull_smoke game_core)
    arkvion_add_test(player_smoke game_core)
    arkvion_add_test(hud_layout_smoke game_core)
  endif()
endif()
