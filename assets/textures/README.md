# CSOS Voxel Texture Pack V3

- Material layout: 5 columns x 5 rows (21 materials; the last row holds glowstone and four unused cells).
- Tile interior: 32 x 32 pixels.
- Extruded gutter: 16 pixels on every side.
- Atlas cell: 64 x 64 pixels.
- Runtime atlas: 320 x 320 pixels, uncompressed 32-bit RGBA TGA, top-left origin.
- Colour space: base colour uses sRGB; normal, metal/roughness and occlusion use linear UNORM.

## Tile indices

| Index | Material |
|---:|---|
| 0 | Grass top |
| 1 | Grass side |
| 2 | Dirt |
| 3 | Stone |
| 4 | Sand |
| 5 | Oak bark |
| 6 | Oak end grain |
| 7 | Broadleaf foliage |
| 8 | Brick |
| 9 | Moss |
| 10 | Water |
| 11 | Snow |
| 12 | Clay |
| 13 | Autumn foliage |
| 14 | Pine foliage |
| 15 | Dark stone |
| 16 | Birch bark |
| 17 | Pine bark |
| 18 | Cobblestone |
| 19 | Granite |
| 20 | Glowstone (emissive) |

## Texture maps

- `voxel_atlas_basecolor.tga`: albedo and alpha cutouts for broadleaf, autumn and pine foliage.
- `voxel_atlas_normal.tga`: subtle tangent-space normal map.
- `voxel_atlas_metalrough.tga`: roughness in G and metallic in B.
- `voxel_atlas_occlusion.tga`: material occlusion in R.
- `voxel_atlas_preview.png`: tile-interior preview without the runtime gutters.
- `atlas_layout.txt`: stable material-to-tile mapping.

Foliage alpha uses deterministic clustered masks with approximately 93–94% coverage. Transparent texels retain nearby leaf RGB to prevent dark bilinear fringes. The visible material and directional-shadow passes sample the same alpha mask.

## Mipmaps and streaming

The runtime builds five mip levels per map using colour-space-aware filtering:

- sRGB linearized averaging for base colour.
- Renormalized vector averaging for tangent-space normals.
- Linear averaging for roughness, metallic and material occlusion.
- Per-foliage-tile alpha-coverage preservation.

The four shared atlas maps use a shared resident mip tail. Hardware trilinear filtering selects among resident mip levels from screen-space texture derivatives. The current residency policy is global because the engine uses one shared atlas for every chunk; it is not per-chunk virtual texturing. Replacing the resident mip tail waits for the Vulkan device, so a residency transition can cause a small hitch.

The glowstone row (tile 20) was added to the existing four-row maps with `tools/add_glowstone_tile.py`
(Python 3 and NumPy). The script that first generated the other 20 tiles is not part of this repository.
