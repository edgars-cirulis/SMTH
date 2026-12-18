# CSOS Voxel Texture Pack V4

Pixel art in the style of Minecraft's block textures. Every tile is painted pixel by pixel at its real size of 64 x 64, so a
block shows 64 hard pixels across when `texture_filter = pixelated` (the default). The art is original, made by
`tools/make_vanilla_atlas.py`; each tile also carries a light relief (normal and occlusion maps) made from its height map.

- Material layout: 8 columns x 8 rows (64 materials; tile index = row * 8 + column).
- Tile interior: 64 x 64 painted pixels.
- Extruded gutter: 16 pixels on every side.
- Atlas cell: 96 x 96 pixels.
- Runtime atlas: 768 x 768 pixels, uncompressed 32-bit RGBA TGA, top-left origin.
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
| 15 | Dark stone (no block uses it now) |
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
- `voxel_atlas_normal.tga`: tangent-space normal map (green up in the image) made from each tile's height map, at a low strength: pits,
  mortar, bark grooves and ore clumps catch the sun a little. Water, lava, ice, terracotta and the sheet-like blocks stay flat.
- `voxel_atlas_metalrough.tga`: roughness in G and metallic in B.
- `voxel_atlas_occlusion.tga`: material occlusion in R, darker in the low pixels (gaps between stones and bricks, pits).
- `voxel_atlas_preview.png`: tile-interior preview without the runtime gutters.
- `atlas_layout.txt`: stable material-to-tile mapping.

Foliage alpha (broadleaf, autumn, pine, cherry and dark oak) uses scattered single-pixel holes (about 8 to 12% of the pixels, never more than two touching). Transparent texels keep the average leaf RGB to prevent dark bilinear fringes. The visible material and directional-shadow passes sample the same alpha mask.

## Mipmaps and streaming

The runtime builds five mip levels per map using colour-space-aware filtering:

- sRGB linearized averaging for base colour.
- Renormalized vector averaging for tangent-space normals.
- Linear averaging for roughness, metallic and material occlusion.
- Per-foliage-tile alpha preservation (alpha-tested share and mean alpha).

The four shared atlas maps use a shared resident mip tail. Hardware trilinear filtering selects among resident mip levels from screen-space texture derivatives. The current residency policy is global because the engine uses one shared atlas for every chunk; it is not per-chunk virtual texturing. Replacing the resident mip tail waits for the Vulkan device, so a residency transition can cause a small hitch.

All 64 tiles come from `python tools/make_vanilla_atlas.py assets/textures src/engine/render/Hud.cpp` (Python 3 and
NumPy). The script paints every tile from fixed seeds, writes the four maps and `voxel_atlas_preview.png`, and rewrites the
tile colours of the hotbar in `Hud.cpp`. Running it again gives the same files. Change a palette or a pattern there and
run it again to restyle a block.
