# Refactor notes

## Bugs fixed

- Leaf gaps did not show in shadows: the shadow pipeline never received the block tile
  (this was also a Vulkan validation error).
- Synchronisation hazards reported by the Vulkan validation layer.
- The greedy mesher emitted some faces on chunk borders twice.
- Editing only a shader or an asset did not copy it next to the executable.

## Removed

- `RenderGraph`, `UploadManager`, `VulkanHelpers`, `Mesh`, `Vertex.hpp`
- `DeletionQueue`, `SmallFn`
- The runtime `BlockRegistry` (now a compile-time table in `Blocks.hpp`)
- The small `*Policy` / `*Layouts` headers (merged into the code that uses them)
- The all-black emissive texture and the code that loaded it

## Where things went

| Before | After |
|---|---|
| `Renderer.cpp` (most of the GPU code) | `Renderer`, `ChunkRenderer`, `MaterialAtlas`, `ShadowMap`, `Pipelines`, `Resources`, `Uploader`, `TgaImage` |
| `game/Camera` | `game/Player` (movement and camera pose) |
| Shadow headers | `engine/render/ShadowCascades` |
| `DebugOverlay.hpp` | `DebugText` and `DiagnosticsOverlay` |
| Repeated shader code | `color.glsl`, `shadow_sampling.glsl`, `voxel_push.glsl` |

## Visible differences

- Leaf shadows now have holes.
- The debug overlay reports fewer triangles and less geometry memory.

## Checked on Linux only

Built with g++ 13 and clang 18, run on a software Vulkan driver (lavapipe).
**Windows, MSVC and clang-cl have not been built or run**, and neither has a real GPU,
so performance has not been measured.

Run the tests with `ctest --test-dir <build directory>`.
The tests for the removed headers were replaced by `shadow_cascades_smoke` and `player_smoke`.
`block_editing_smoke` covers aiming, corner shading across chunks and saving.
`atmosphere_smoke` checks the day cycle, `lighting_smoke` the light engine, and `player_smoke` the
Minecraft movement numbers (walking, sprinting, sneaking, jumping, flying, swimming).

## Block editing (added after the refactor)

| Input | Action |
|---|---|
| Left click | Break the outlined block |
| Right click | Place the selected block against it |
| 1 to 9, or the mouse wheel | Grass, dirt, stone, cobblestone, brick, wood, leaves, sand, glowstone |
| Hold left or right | Keeps breaking or placing about five times a second |

- Reach is 6 blocks. You cannot place a block inside yourself, and the lowest
  layer of the world cannot be broken.
- Changes are saved to `world.sav` next to the executable, at most every 5 seconds
  and again on exit. Only changed blocks are stored. Delete the file to reset.
- A damaged save stops the game with an error instead of being overwritten.
- Changing a block now also re-meshes diagonal chunk neighbours, so corner shading
  stays correct at chunk edges.
- Your position is not saved. If something was built on the spawn point, you start
  on top of it.

## Graphics and world (added on top of your latest version)

| Input | Action |
|---|---|
| `[` and `]` (hold) | Move the time of day back or forward, 3 hours per second |
| `P` | Pause or resume the clock |
| Space in water | Swim up; at the surface it lifts you onto the bank |

- **Day and night.** A day lasts 20 real minutes and starts at 9:30. The sun and
  moon cross the sky, shadows follow whichever one is up, and the sky, fog and ambient
  light change with it: blue day, orange sunrise and sunset, dark night with stars and a moon.
  The curve lives in `engine/render/Atmosphere.cpp` and is covered by `atmosphere_smoke`.
- **Lakes and translucent water.** The generator now digs lakes and fills everything
  below `OverworldConfig::seaLevel` with water, with sand beaches, and the terrain is hillier
  (`heightVariation` 24 → 56, `baseHeight` 64 → 73). The starter area is kept dry. The mesher puts
  water into its own index range, which `water.frag` draws last with blending: ripples, a sky
  reflection that grows towards the horizon, sun and moon glints, and a teal tint with a
  shorter view range when the camera is under the surface.
  Water does not cast shadows and does not show depth.
- **Swimming.** In water you move slower, sink slowly and swim with space (see the movement section below).
- **4x anti-aliasing.** The main pass is multisampled where the device allows it, and the
  leaves use alpha-to-coverage, so their edges are smooth and thin at a distance. The
  multisampled images are rebuilt when the window is resized.
- **Colour variation.** Every block has its own slight brightness, and grass and leaves
  drift in hue over tens of blocks, so flat areas no longer look stamped.
- Existing `world.sav` files still load, but the terrain they were made on has changed,
  so blocks you edited can end up in the air or inside new hills. Delete the file for a clean start.

## Light, stars and movement (added after that)

- **Stars.** The night sky no longer shimmers. The old stars were smaller than a pixel and
  flickered with a sine; they are now fixed soft dots whose size follows the pixel size,
  so they stay steady while you turn (`shaders/sky.frag`).
- **Block light and sky light.** Every block now stores two light levels from 0 to 15, as in
  Minecraft (`engine/voxel/Lighting.cpp`). Sky light is 15 straight down from the open sky and spreads
  sideways, losing one level per block; leaves and water dim it by one. Block light comes from
  emitters (glowstone, 15) and spreads the same way. Opaque blocks hold no light.
  Light is recalculated when a column of the world appears and after every placed or broken block
  (about 1.5 ms for an edit), and `lighting_smoke` checks that a series of edits ends in the
  same light as lighting the whole world from scratch.
  Under a roof, in a cave or at night the sky colour no longer leaks in: the ambient light, fog and water
  reflections follow the sky light at that spot, and a tunnel fades from bright to dark as you walk in.
  Corners are smoothed over the four neighbouring light values, like vanilla smooth lighting.
- **Glowstone** is block 18, tile 20 in a fifth atlas row (320 x 320 maps), drawn emissive with a warm light.
  The hotbar's ninth slot is now glowstone instead of snow.
- **Movement** follows Minecraft Java's rules and runs at 20 ticks per second, drawn
  interpolated at any frame rate (`game/Player.cpp`). The numbers are checked by `player_smoke`:
  walk 4.317 blocks/s, sprint 5.612, sneak 1.295, jump height 1.252 blocks, terminal fall
  speed 78 blocks/s, flying 10.9 blocks/s sideways and 7.5 up.

| Input | Action |
|---|---|
| Shift | Sneak: slower, lower eyes, you do not walk off edges; going down while flying |
| Ctrl | Sprint (while moving forward); the view widens a little |
| Space twice quickly | Turns flying on or off; landing ends it |
| Space | Jump; hold to keep hopping |

- The body is 0.6 wide and 1.8 high (1.5 when sneaking) and blocks you from standing up under a ceiling
  that is too low.

## Noticed, not changed

- Water is static. Breaking a block next to a lake leaves a hole with water walls
  instead of letting the water flow in.
- The time of day is not saved with the world.
- Block light is a single warm colour; only glowstone emits. Other blocks have no light colour or emission yet.
- The shadow pass draws every loaded chunk into all four cascades.
