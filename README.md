# CSOS Voxel Engine

C++23 voxel-engine prototype with a CPU voxel simulation and an explicit Vulkan renderer. The repository is organized around clear ownership boundaries: world data and meshing are independent of graphics APIs; Vulkan resources are owned and updated by the render thread; shaders consume explicit, documented GPU layouts.

## Build

### CPU simulation and regression tests

Requires CMake 3.28+ and a C++23 compiler:

```powershell
cmake -S . -B build-cpu -DCSOS_BUILD_GAME=OFF -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build-cpu --config Debug
ctest --test-dir build-cpu --output-on-failure
```

### Vulkan client

Requires the Vulkan SDK (including `glslc`), GLFW, and GLM. For a Git checkout:

```powershell
git submodule update --init --recursive
cmake -S . -B build -DCSOS_BUILD_GAME=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

A source ZIP contains the submodule declarations, not the dependency working trees. For an extracted ZIP, clone GLFW and GLM into `external/glfw` and `external/glm` respectively before configuring.

## Architecture and ownership

- `engine/voxel` is compiled once as `voxel_core`. It owns block definitions, voxel storage, deterministic world generation, greedy meshing, chunk streaming, and CPU mesh jobs. It has no Vulkan or window-system dependency.
- `engine/scene` contains entity handles, component storage, and transform evaluation.
- `engine/platform` translates window/input events into engine input state.
- `engine/gfx` owns Vulkan device/swapchain resources, render-graph execution, GPU uploads, chunk meshes, shadow maps, GTAO, and the debug overlay.
- `shaders` contains the matching GLSL stages and compute passes. CPU/GPU uniform layouts are declared in `engine/render/ShaderLayouts.hpp` and `shaders/shared.glsl` and must be changed together.
- `tests` contains focused regression executables. CPU voxel tests link the same `voxel_core` library used by the game instead of recompiling voxel implementation files into each test.

Chunk workers operate on immutable voxel snapshots and return CPU mesh results tagged with world-generation and revision tokens. The render thread validates those tokens before uploading/replacing GPU resources. Worker threads never create or destroy Vulkan objects.

## Rendering features currently present

- Vulkan raster rendering with a sky pass and chunk geometry.
- Four-cascade directional shadow maps with snapped orthographic projections, a shared light-space depth interval, caster-side raster bias, receiver offset, and cross-fade policy.
- Half-resolution GTAO with depth/normal-aware filtering and edge-aware upsampling. GTAO is applied as a limited indirect-lighting term; it must not replace direct sunlight or directional shadow visibility.
- GPU chunk meshes, frustum culling, asynchronous CPU meshing, and explicit upload/resource lifetime management.
- F3 performance/world diagnostics overlay and F8 rendering diagnostics.

## Engineering rules for future changes

1. Keep simulation and world generation independent from Vulkan.
2. Give each resource one clear owner and an explicit lifetime; do not hide GPU work in worker threads.
3. Keep CPU/GPU data layouts synchronized and validate layout/format assumptions.
4. Prefer deterministic, bounded algorithms for chunk generation, meshing, and streaming.
5. Add a focused regression test for each repaired mathematical or state-management bug.
6. Profile before adding complexity. Report CPU frame time separately from GPU timestamp time; do not label estimates as measured VRAM or GPU timings.
7. Do not delete a source file merely because it looks unused: verify build references, runtime shader/resource loading, and tests first.

## Scope and production gaps

This is an actively evolving voxel-engine foundation, not a finished AAA or MMO engine and not a source-level clone of Minecraft or Trove. The current project still needs a production asset/material pipeline, persistent world storage, robust large-world/camera-relative coordinates, multiplayer/server authority, dedicated transparency and water paths, production-grade profiling, and visual validation across GPU vendors. The Vulkan client and shaders must be built and tested on the target machine; CPU-only tests cannot validate GPU rendering correctness.


## Lighting model

The renderer uses an explicit direct/indirect split:

- **Direct sun** is evaluated with the material normal and four-cascade CSM
  visibility. GTAO and voxel AO never attenuate direct sunlight.
- **Indirect diffuse** uses a sky/ground hemisphere fill. Material occlusion,
  per-corner voxel AO and screen-space GTAO are composed only here.
- **Foliage** uses deterministic atlas alpha cutouts shared by the main colour,
  depth-prepass and shadow passes, plus a restrained ambient/back-light boost.
- **Indirect specular fill** is a small roughness-aware approximation.
- **Emissive** material contribution is independent of AO.
- Fog, exposure and ACES tone mapping are applied after lighting in linear HDR.

Voxel AO is computed per exposed face corner during greedy meshing. Its four
values are stored in a dedicated vertex attribute and interpolated across the
face. AO-gradient faces remain unit quads; uniform-AO areas still use greedy
merging. Current visibility levels range from 1.0 to 0.839.

GTAO runs at half resolution with a 0.85 world-space radius, 28 px sample cap,
0.06 bias and 0.78 intensity. Its edge-aware upsampler preserves nearest
half-resolution AO when bilateral taps are rejected. GTAO is blended into
indirect diffuse at 24% strength. Directional shadows use deterministic 5x5
tent-weighted PCF. The starter-world builder also removes complete trees when
their foliage overlaps the crypt footprint, preventing detached canopy blocks.

The debug overlay's FPS value is the reciprocal of the same raw frame interval
shown as FRAME ms, so the two values remain mathematically consistent.

The Vulkan client and GLSL shader compilation must be verified on a machine
with the Vulkan SDK, GLFW, GLM, and `glslc` installed. CPU-only regression tests
can be run with:

```sh
cmake -S . -B build -DCSOS_BUILD_GAME=OFF -DBUILD_TESTING=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```
