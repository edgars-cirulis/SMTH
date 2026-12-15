# Lighting model (V3)

## Contribution order

1. Evaluate direct sunlight using the material BRDF, sun radiance, geometric
   receiver normal for shadow bias, and four-cascade directional visibility.
2. Evaluate indirect diffuse irradiance by blending ground and sky hemispheres
   using the shading normal. Foliage receives a modest sky-fill boost and a
   low-energy back-light transmission term.
3. Multiply indirect diffuse by material occlusion, GTAO visibility, and
   interpolated voxel-corner AO. None of these terms attenuates direct sunlight.
4. Add a restrained roughness-aware indirect specular fill approximation.
5. Add emissive radiance independently of AO.
6. Apply atmospheric fog in linear HDR, then exposure and ACES tone mapping.

## Hemispherical fill

The fragment shader uses scene-referred irradiance values synchronized with
`engine/render/LightingPolicy.hpp`:

- Ground irradiance: `(0.52, 0.60, 0.70)`
- Sky irradiance: `(1.10, 1.26, 1.48)`
- Hemisphere blend exponent: `0.90`
- Foliage indirect-fill multiplier: `1.22`
- Foliage back-light transmission coefficient: `0.035`

The higher sky/ground fill keeps sun-facing and shaded voxel faces readable
without changing the direct shadow visibility. Foliage also has a brighter
material tint so the neutral grayscale atlas does not multiply it into a
near-black green.

## Foliage cutouts

Broadleaf, autumn and pine tiles use deterministic alpha holes generated in the
voxel atlas. The mesh colour, camera-depth prepass and shadow-map fragment
stages share the same atlas-UV transform and alpha threshold. This avoids the
old mismatch where foliage was labelled as cutout but the shared voxel material
kept alpha masking disabled, making leaves cast and receive light as opaque
solid cubes.

## Directional shadow filtering

The four-cascade projection and split policy is unchanged. The receiver filter
uses a deterministic 5x5 tent-weighted PCF kernel with nearest depth sampling.
This softens quantized block-shadow edges while keeping sampling stable across
frames and avoiding hardware linear-depth-filter requirements.

## Voxel corner AO

For each visible voxel face corner, the mesher samples three AO-eligible blocks
on the outside of that face: the two tangent-side neighbors and their diagonal
corner neighbor. If both side neighbors are occupied, the corner uses the
strongest AO level; otherwise the three occupancy values are summed.

The four AO values follow the generated quad vertex order. A face with a
non-uniform four-corner AO pattern is kept as a unit quad. Uniform-AO faces
continue to participate in greedy merging when their AO values match.

The four visibility levels are approximately `1.00`, `0.956`, `0.894`, and
`0.839`. Vertex interpolation creates a subtle gradient over each face. AO
multiplies indirect diffuse only and does not darken base albedo or direct sun.

## GTAO

GTAO runs at half resolution and uses view-space depth reconstruction, a
world-space radius projected into a bounded pixel radius, depth-aware bilateral
filtering and edge-aware upsampling. The AO upsampler falls back to the nearest
half-resolution value when all edge-aware taps are rejected; it no longer
replaces that pixel with fully visible white, which previously erased contact
occlusion at some depth/normal edges.

Current defaults:

- Maximum sample radius: `28 px`
- World radius: `0.85`
- Depth bias: `0.06`
- Intensity: `0.78`
- Minimum raw visibility: `0.66`
- Depth-aware filter sigma: `12`
- Indirect diffuse blend strength: `0.24`

The 24% blend cap keeps GTAO a contact-lighting detail rather than a second
shadow map. It never attenuates direct sunlight, CSM visibility or emissive
radiance.

## Starter-world cleanup

When the handcrafted crypt is placed, any complete tree whose canopy overlaps
the crypt's playable volume is removed, including the off-footprint portion of
the canopy. This prevents detached foliage voxels from remaining around the
crypt after its trunk is cleared.

## Validation boundaries

CPU tests validate voxel corner sampling, policy values, starter-world tree
cleanup and world generation. They do not prove Vulkan shader correctness or
visual quality. The Vulkan client and all GLSL stages must still be compiled
and visually checked with the target Windows/Vulkan SDK and GPU.
