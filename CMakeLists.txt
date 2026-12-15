cmake_minimum_required(VERSION 3.28)
project("CSOS Voxel Engine" LANGUAGES C CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Keep diagnostics target-scoped so third-party dependencies do not inherit
# project-specific warning policy.
function(csos_enable_warnings TARGET_NAME)
  if (MSVC)
    target_compile_options(${TARGET_NAME} PRIVATE /W4 /permissive-)
  else()
    target_compile_options(${TARGET_NAME} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endfunction()

if (NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
  set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS Debug Release RelWithDebInfo MinSizeRel)
endif()

option(CSOS_BUILD_GAME "Build the Vulkan client and compile its shaders" ON)
find_package(Threads REQUIRED)

if (CSOS_BUILD_GAME)
  # Source ZIPs contain the submodule declarations but not the dependency
  # working trees. Fail early with exact setup commands when they are absent.
  if (NOT EXISTS "${CMAKE_SOURCE_DIR}/external/glfw/CMakeLists.txt")
    message(FATAL_ERROR
      "external/glfw is missing. Clone GLFW with: git clone https://github.com/glfw/glfw.git external/glfw")
  endif()
  if (NOT EXISTS "${CMAKE_SOURCE_DIR}/external/glm/glm/glm.hpp")
    message(FATAL_ERROR
      "external/glm is missing. Clone GLM with: git clone https://github.com/g-truc/glm.git external/glm")
  endif()

  find_package(Vulkan REQUIRED)

  set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
  set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
  add_subdirectory(external/glfw)

  add_library(glm_header INTERFACE)
  target_include_directories(glm_header INTERFACE external/glm)

  set(SHADER_DIR ${CMAKE_SOURCE_DIR}/shaders)
  set(SHADER_OUT ${CMAKE_BINARY_DIR}/shaders)
  file(MAKE_DIRECTORY ${SHADER_OUT})

  set(GLSLC_EXE "")
  if (TARGET Vulkan::glslc)
    set(GLSLC_EXE Vulkan::glslc)
  else()
    find_program(GLSLC_EXE glslc HINTS ENV VULKAN_SDK PATH_SUFFIXES Bin bin)
  endif()
  if (NOT GLSLC_EXE)
    message(FATAL_ERROR "glslc not found")
  endif()

  set(SPVS "")
  function(compile_shader SRC)
    get_filename_component(FILE ${SRC} NAME)
    set(OUT ${SHADER_OUT}/${FILE}.spv)
    add_custom_command(
      OUTPUT ${OUT}
      COMMAND ${GLSLC_EXE} -O ${SRC} -o ${OUT}
      MAIN_DEPENDENCY ${SRC}
      DEPENDS ${SHADER_DIR}/shared.glsl
      VERBATIM
    )
    list(APPEND SPVS ${OUT})
    set(SPVS "${SPVS}" PARENT_SCOPE)
  endfunction()

  function(compile_shader_variant SRC SUFFIX DEFINE)
    get_filename_component(FILE ${SRC} NAME)
    set(OUT ${SHADER_OUT}/${FILE}.${SUFFIX}.spv)
    add_custom_command(
      OUTPUT ${OUT}
      COMMAND ${GLSLC_EXE} -O -D${DEFINE}=1 ${SRC} -o ${OUT}
      MAIN_DEPENDENCY ${SRC}
      DEPENDS ${SHADER_DIR}/shared.glsl
      VERBATIM
    )
    list(APPEND SPVS ${OUT})
    set(SPVS "${SPVS}" PARENT_SCOPE)
  endfunction()
  compile_shader(${SHADER_DIR}/sky.vert)
  compile_shader(${SHADER_DIR}/sky.frag)
  compile_shader(${SHADER_DIR}/mesh.vert)
  compile_shader(${SHADER_DIR}/mesh.frag)
  compile_shader(${SHADER_DIR}/depth.vert)
  compile_shader(${SHADER_DIR}/depth.frag)
  compile_shader(${SHADER_DIR}/shadow.vert)
  compile_shader(${SHADER_DIR}/shadow.frag)

  # Compile both GTAO storage-image variants. VulkanContext selects R16_SFLOAT
  # when shaderStorageImageExtendedFormats is enabled and supported; otherwise
  # the renderer uses the portable R32_SFLOAT variant.
  foreach(GTAO_SHADER gtao.comp gtao_blur.comp gtao_upsample.comp)
    compile_shader(${SHADER_DIR}/${GTAO_SHADER})
    compile_shader_variant(${SHADER_DIR}/${GTAO_SHADER} r32 GTAO_STORAGE_R32)
  endforeach()

  list(REMOVE_DUPLICATES SPVS)
  add_custom_target(Shaders ALL DEPENDS ${SPVS})

add_library(engine STATIC
  src/engine/gfx/Mesh.cpp
  src/engine/gfx/Renderer.cpp
  src/engine/gfx/RenderGraph.cpp
  src/engine/gfx/UploadManager.cpp
  src/engine/gfx/VulkanContext.cpp
  src/engine/gfx/VulkanHelpers.cpp
  src/engine/voxel/BlockRegistry.cpp
  src/engine/voxel/VoxelWorld.cpp
  src/engine/voxel/GreedyMesher.cpp
  src/engine/voxel/WorldGenerator.cpp
  src/engine/voxel/DungeonBuilder.cpp
  src/engine/voxel/StarterWorld.cpp
  src/engine/voxel/ChunkManager.cpp
  src/engine/platform/Input.cpp
)

add_executable(CSOS
  src/game/App.cpp
  src/game/Camera.cpp
  src/game/main.cpp
)

csos_enable_warnings(engine)
csos_enable_warnings(CSOS)

add_dependencies(CSOS Shaders)

target_include_directories(engine PUBLIC src)
target_link_libraries(engine PUBLIC Vulkan::Vulkan glfw glm_header Threads::Threads)
target_link_libraries(CSOS PRIVATE engine)
target_compile_definitions(engine PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_definitions(engine PUBLIC GLM_ENABLE_EXPERIMENTAL)
target_compile_definitions(engine PRIVATE
  $<$<OR:$<CONFIG:Debug>,$<CONFIG:RelWithDebInfo>>:CFGC_DIAGNOSTICS=1>
)

set_property(TARGET engine PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
set_property(TARGET CSOS PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

if (MSVC)
  target_compile_options(engine PRIVATE
    /permissive-
    /EHsc
    /Zc:__cplusplus
    /Zc:inline

    "$<$<CONFIG:Debug>:/Od>"
    "$<$<CONFIG:Debug>:/Ob0>"
    "$<$<CONFIG:Debug>:/Zi>"
    "$<$<CONFIG:Debug>:/RTC1>"
    "$<$<CONFIG:Debug>:/Oy->"

    # RelWithDebInfo: omit /Ob2 so it does not override MSVC's /Ob1 default.
    "$<$<CONFIG:RelWithDebInfo>:/O2>"
    "$<$<CONFIG:RelWithDebInfo>:/Zi>"
    "$<$<CONFIG:RelWithDebInfo>:/DNDEBUG>"

    "$<$<CONFIG:Release>:/O2>"
    "$<$<CONFIG:Release>:/DNDEBUG>"

    "$<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:/Gy>"
    "$<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:/Gw>"
  )

  target_link_options(engine PRIVATE
    "$<$<OR:$<CONFIG:Debug>,$<CONFIG:RelWithDebInfo>>:/DEBUG:FULL>"
    "$<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:/OPT:REF>"
    "$<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:/OPT:ICF>"
    "$<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:/INCREMENTAL:NO>"
  )
endif()

option(LTO "Enable LTO in Release/RelWithDebInfo" ON)
if (CSOS_BUILD_GAME AND LTO AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  target_compile_options(engine PRIVATE
    "$<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:-flto>"
  )
  target_link_options(engine PRIVATE
    "$<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:-flto>"
  )
endif()

option(ASAN "Enable AddressSanitizer in Debug (clang-cl)" OFF)
if (CSOS_BUILD_GAME AND ASAN AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  target_compile_options(engine PRIVATE "$<$<CONFIG:Debug>:-fsanitize=address>")
  target_link_options(engine PRIVATE "$<$<CONFIG:Debug>:-fsanitize=address>")
endif()

add_custom_command(TARGET CSOS POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:CSOS>/shaders
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          ${SHADER_OUT}
          $<TARGET_FILE_DIR:CSOS>/shaders
)

endif() # CSOS_BUILD_GAME

include(CTest)
if (BUILD_TESTING AND CSOS_BUILD_GAME)
  add_executable(camera_frustum_smoke
    tests/camera_frustum_smoke.cpp
    src/game/Camera.cpp
    src/engine/platform/Input.cpp
  )
  csos_enable_warnings(camera_frustum_smoke)
  target_include_directories(camera_frustum_smoke PRIVATE src)
  target_link_libraries(camera_frustum_smoke PRIVATE glm_header glfw)
  target_compile_features(camera_frustum_smoke PRIVATE cxx_std_23)
  add_test(NAME camera_frustum_smoke COMMAND camera_frustum_smoke)
endif()

if (BUILD_TESTING AND CSOS_BUILD_GAME)
  add_executable(scene_ecs_smoke tests/scene_ecs_smoke.cpp)
  csos_enable_warnings(scene_ecs_smoke)
  target_link_libraries(scene_ecs_smoke PRIVATE glm_header)
  target_include_directories(scene_ecs_smoke PRIVATE src)
  target_compile_features(scene_ecs_smoke PRIVATE cxx_std_23)
  add_test(NAME scene_ecs_smoke COMMAND scene_ecs_smoke)
endif()



if (BUILD_TESTING)
  add_executable(small_fn_smoke tests/small_fn_smoke.cpp)
  csos_enable_warnings(small_fn_smoke)
  target_include_directories(small_fn_smoke PRIVATE src)
  target_compile_features(small_fn_smoke PRIVATE cxx_std_23)
  add_test(NAME small_fn_smoke COMMAND small_fn_smoke)
endif()

# CPU-only regression test for promoted Vulkan core-feature / extension selection.
if (BUILD_TESTING)
  add_executable(vulkan_feature_policy_smoke tests/vulkan_feature_policy_smoke.cpp)
  csos_enable_warnings(vulkan_feature_policy_smoke)
  target_include_directories(vulkan_feature_policy_smoke PRIVATE src)
  target_compile_features(vulkan_feature_policy_smoke PRIVATE cxx_std_23)
  add_test(NAME vulkan_feature_policy_smoke COMMAND vulkan_feature_policy_smoke)
endif()

# GTAO image-format fallback policy test (requires Vulkan headers).
if (BUILD_TESTING AND CSOS_BUILD_GAME)
  add_executable(gtao_format_policy_smoke tests/gtao_format_policy_smoke.cpp)
  csos_enable_warnings(gtao_format_policy_smoke)
  target_include_directories(gtao_format_policy_smoke PRIVATE src)
  target_link_libraries(gtao_format_policy_smoke PRIVATE Vulkan::Vulkan)
  target_compile_features(gtao_format_policy_smoke PRIVATE cxx_std_23)
  add_test(NAME gtao_format_policy_smoke COMMAND gtao_format_policy_smoke)
endif()

# RenderGraph image-use mapping smoke test (requires the Vulkan engine).
if (BUILD_TESTING AND CSOS_BUILD_GAME)
  add_executable(render_graph_image_use_smoke tests/render_graph_image_use_smoke.cpp)
  csos_enable_warnings(render_graph_image_use_smoke)
  target_link_libraries(render_graph_image_use_smoke PRIVATE engine)
  target_compile_features(render_graph_image_use_smoke PRIVATE cxx_std_23)
  add_test(NAME render_graph_image_use_smoke COMMAND render_graph_image_use_smoke)
endif()

# CPU-only voxel-world foundation test (no Vulkan or window-system dependency).
if (BUILD_TESTING)
  add_executable(voxel_world_smoke
    tests/voxel_world_smoke.cpp
    src/engine/voxel/BlockRegistry.cpp
    src/engine/voxel/VoxelWorld.cpp
    src/engine/voxel/GreedyMesher.cpp
    src/engine/voxel/WorldGenerator.cpp
    src/engine/voxel/DungeonBuilder.cpp
    src/engine/voxel/StarterWorld.cpp
  )
  csos_enable_warnings(voxel_world_smoke)
  target_include_directories(voxel_world_smoke PRIVATE src)
  target_compile_features(voxel_world_smoke PRIVATE cxx_std_23)
  add_test(NAME voxel_world_smoke COMMAND voxel_world_smoke)
endif()


# CPU-only validation that the starter world produces independently meshable
# chunk payloads with local indices and vertices contained in each chunk AABB.
if (BUILD_TESTING)
  add_executable(voxel_chunk_mesh_smoke
    tests/voxel_chunk_mesh_smoke.cpp
    src/engine/voxel/BlockRegistry.cpp
    src/engine/voxel/VoxelWorld.cpp
    src/engine/voxel/GreedyMesher.cpp
    src/engine/voxel/WorldGenerator.cpp
    src/engine/voxel/DungeonBuilder.cpp
    src/engine/voxel/StarterWorld.cpp
  )
  csos_enable_warnings(voxel_chunk_mesh_smoke)
  target_include_directories(voxel_chunk_mesh_smoke PRIVATE src)
  target_compile_features(voxel_chunk_mesh_smoke PRIVATE cxx_std_23)
  add_test(NAME voxel_chunk_mesh_smoke COMMAND voxel_chunk_mesh_smoke)
endif()

# Asynchronous ChunkManager regression: invalidation, stale job rejection,
# mesh completion, streaming unload/cache/restore, and block persistence.
if (BUILD_TESTING)
  add_executable(chunk_manager_smoke
    tests/chunk_manager_smoke.cpp
    src/engine/voxel/BlockRegistry.cpp
    src/engine/voxel/VoxelWorld.cpp
    src/engine/voxel/GreedyMesher.cpp
    src/engine/voxel/WorldGenerator.cpp
    src/engine/voxel/DungeonBuilder.cpp
    src/engine/voxel/StarterWorld.cpp
    src/engine/voxel/ChunkManager.cpp
  )
  csos_enable_warnings(chunk_manager_smoke)
  target_include_directories(chunk_manager_smoke PRIVATE src)
  target_compile_features(chunk_manager_smoke PRIVATE cxx_std_23)
  target_link_libraries(chunk_manager_smoke PRIVATE Threads::Threads)
  add_test(NAME chunk_manager_smoke COMMAND chunk_manager_smoke)
endif()
