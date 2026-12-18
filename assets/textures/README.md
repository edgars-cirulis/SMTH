# ARKVION Voxel Texture Pack V1

Pixel art in the style of Minecraft's block textures. Every tile is painted pixel by pixel at its real size of 64 x 64, so a
block shows 64 hard pixels across when `texture_filter = pixelated` (the default). The art is original, created for ARKVION and imported by
`tools/build_arkvion_atlas.py`. The added starter materials currently use neutral normal maps and conservative roughness values; the original atlas materials retain their authored PBR detail.

- Material layout: 8 columns x 9 rows (72 atlas cells; tile index = row * 8 + column).
- Tile interior: 64 x 64 painted pixels.
- Extruded gutter: 16 pixels on every side.
- Atlas cell: 96 x 96 pixels.
- Runtime atlas: 768 x 864 pixels, uncompressed 32-bit RGBA TGA, top-left origin.
- Colour space: base colour uses sRGB; normal, metal/roughness and occlusion use linear UNORM.

## ARKVION additions

The 16 original ARKVION starter source textures are kept as individual 64x64 PNG files in `arkvion_blocks/`. Running `python tools/build_arkvion_atlas.py` imports them into the runtime atlas and exports all 69 populated atlas tile interiors as standalone 64x64 PNG files in `material_tiles/tile_00.png` through `tile_68.png`. The `material_tiles` exports include the legacy materials required by existing block definitions, while `arkvion_blocks` contains the editable ARKVION starter sources. Existing material indices 0-63 are preserved. The imported art updates matching terrain materials, while new materials occupy indices 64-68: coarse dirt, oak planks, dark oak planks, snowy grass and Aether crystal ore. The atlas now has 8 columns and 9 rows (768x864). New material maps use a neutral tangent normal and high roughness by default; Aether crystal and copper ore receive modest metalness.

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
| 64 | Coarse dirt |
| 65 | Oak planks |
| 66 | Dark oak planks |
| 67 | Snowy grass |
| 68 | Aether crystal ore |
| 69-71 | Reserved |

## Texture maps

- `voxel_atlas_basecolor.tga`: albedo and alpha cutouts for the broadleaf, autumn, pine, cherry and dark oak foliage.
- `voxel_atlas_normal.tga`: tangent-space normal map (green up in the image). Existing atlas materials retain their authored normal detail; newly imported ARKVION starter tiles use a neutral flat normal because the starter pack supplies albedo images only.
- `voxel_atlas_metalrough.tga`: roughness in G and metallic in B.
- `voxel_atlas_occlusion.tga`: material occlusion in R. Existing atlas materials retain their authored occlusion; newly imported ARKVION starter tiles use neutral white occlusion pending dedicated AO authoring.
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

The ARKVION additions are rebuilt with `python tools/build_arkvion_atlas.py` (Python 3 and Pillow). The import is deterministic and preserves the existing 64 material indices. The original source PNGs remain in `arkvion_blocks/`.
