# CSOS Voxel Texture Pack V3

- Material layout: 8 columns x 8 rows (64 materials; tile index = row * 8 + column).
- Tile interior: 32 x 32 pixels.
- Extruded gutter: 16 pixels on every side.
- Atlas cell: 64 x 64 pixels.
- Runtime atlas: 512 x 512 pixels, uncompressed 32-bit RGBA TGA, top-left origin.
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
| 21 | Bedrock |
| 22 | Gravel |
| 23 | Sandstone |
| 24 | Red sand |
| 25 | Terracotta |
| 26 | Orange terracotta |
| 27 | Yellow terracotta |
| 28 | White terracotta |
| 29 | Red terracotta |
| 30 | Brown terracotta |
| 31 | Ice |
| 32 | Packed ice |
| 33 | Podzol top |
| 34 | Podzol side |
| 35 | Mud |
| 36 | Cactus side |
| 37 | Cactus top |
| 38 | Lava (emissive look, no light of its own in the maps) |
| 39 | Cherry foliage (alpha cutout) |
| 40 | Cherry bark |
| 41 | Diorite |
| 42 | Andesite |
| 43 | Tuff |
| 44 | Dry grass top |
| 45 | Dry grass side |
| 46 | Coal ore |
| 47 | Iron ore |
| 48 | Copper ore |
| 49 | Gold ore |
| 50 | Diamond ore |
| 51 | Lapis ore |
| 52 | Redstone ore |
| 53 | Deepslate coal ore |
| 54 | Deepslate iron ore |
| 55 | Deepslate copper ore |
| 56 | Deepslate gold ore |
| 57 | Deepslate diamond ore |
| 58 | Deepslate lapis ore |
| 59 | Deepslate redstone ore |
| 60 | Dark oak foliage (alpha cutout) |
| 61 | Dark oak bark |
| 62 | Calcite |
| 63 | Deepslate |

## Texture maps

- `voxel_atlas_basecolor.tga`: albedo and alpha cutouts for the broadleaf, autumn, pine, cherry and dark oak foliage.
- `voxel_atlas_normal.tga`: subtle tangent-space normal map.
- `voxel_atlas_metalrough.tga`: roughness in G and metallic in B.
- `voxel_atlas_occlusion.tga`: material occlusion in R.
- `voxel_atlas_preview.png`: tile-interior preview without the runtime gutters.
- `atlas_layout.txt`: stable material-to-tile mapping.

Foliage alpha (broadleaf, autumn, pine, cherry and dark oak) uses deterministic clustered masks with approximately 93–94% coverage. Transparent texels retain nearby leaf RGB to prevent dark bilinear fringes. The visible material and directional-shadow passes sample the same alpha mask.

## Mipmaps and streaming

The runtime builds five mip levels per map using colour-space-aware filtering:

- sRGB linearized averaging for base colour.
- Renormalized vector averaging for tangent-space normals.
- Linear averaging for roughness, metallic and material occlusion.
- Per-foliage-tile alpha preservation (alpha-tested share and mean alpha).

The four shared atlas maps use a shared resident mip tail. Hardware trilinear filtering selects among resident mip levels from screen-space texture derivatives. The current residency policy is global because the engine uses one shared atlas for every chunk; it is not per-chunk virtual texturing. Replacing the resident mip tail waits for the Vulkan device, so a residency transition can cause a small hitch.

Tile 20 (glowstone) was added to the original four-row maps with `tools/add_glowstone_tile.py`, and tiles 21 to 63 with
`tools/add_terrain_tiles.py`, which also grew the atlas from 5 x 5 to 8 x 8 cells and wrote `voxel_atlas_preview.png`
(both need Python 3 and NumPy). The checked-in maps already contain the result. The script that first generated the
other 20 tiles is not part of this repository.
