#!/usr/bin/env python3
"""Import the ARKVION 64x64 block textures into the runtime PBR atlas.

Requires Pillow: python -m pip install Pillow
Run from the project root: python tools/build_arkvion_atlas.py

The existing material indices are preserved. Matching starter textures replace their
corresponding 64x64 tiles; five new materials are appended in atlas row 8.
"""
from __future__ import annotations

from pathlib import Path
from PIL import Image, ImageOps

ROOT = Path(__file__).resolve().parents[1]
TEXTURES = ROOT / "assets" / "textures"
BLOCKS = TEXTURES / "arkvion_blocks"
TILE = 64
GUTTER = 16
CELL = TILE + GUTTER * 2
COLUMNS = 8
ROWS = 9
ATLAS_SIZE = (COLUMNS * CELL, ROWS * CELL)

# 64x64 ARKVION source images -> stable BlockTile index in Blocks.hpp.
TILES = {
    "grass_top": 0,
    "grass_side": 1,  # The picture that used to be called dirt.png: a grass fringe over earth.
    "dirt": 2,        # Plain earth, built from grass_side by tools/make_plain_dirt.py.
    "stone": 3,
    "sand": 4,
    "oak_bark": 5,
    "oak_log_top": 6,
    "mossy_stone": 9,
    "snow": 11,
    "cobblestone": 18,
    "sandstone_bricks": 23,
    "copper_ore": 48,
    "coarse_dirt": 64,
    "oak_planks": 65,
    "dark_oak_planks": 66,
    "snowy_grass": 67,
    "aether_crystal_ore": 68,
}


def extruded_cell(tile: Image.Image) -> Image.Image:
    tile = tile.convert("RGBA")
    if tile.size != (TILE, TILE):
        raise ValueError(f"Expected a {TILE}x{TILE} source tile, got {tile.size}")
    cell = Image.new("RGBA", (CELL, CELL))
    cell.paste(tile, (GUTTER, GUTTER))
    # Extrude all four edges and corners to prevent mip/filter color bleeding.
    cell.paste(tile.crop((0, 0, 1, TILE)).resize((GUTTER, TILE), Image.Resampling.NEAREST), (0, GUTTER))
    cell.paste(tile.crop((TILE - 1, 0, TILE, TILE)).resize((GUTTER, TILE), Image.Resampling.NEAREST), (GUTTER + TILE, GUTTER))
    cell.paste(tile.crop((0, 0, TILE, 1)).resize((TILE, GUTTER), Image.Resampling.NEAREST), (GUTTER, 0))
    cell.paste(tile.crop((0, TILE - 1, TILE, TILE)).resize((TILE, GUTTER), Image.Resampling.NEAREST), (GUTTER, GUTTER + TILE))
    for x, y, sx, sy in ((0, 0, 0, 0), (GUTTER + TILE, 0, TILE - 1, 0),
                         (0, GUTTER + TILE, 0, TILE - 1), (GUTTER + TILE, GUTTER + TILE, TILE - 1, TILE - 1)):
        cell.paste(tile.crop((sx, sy, sx + 1, sy + 1)).resize((GUTTER, GUTTER), Image.Resampling.NEAREST), (x, y))
    return cell


def neutral_map(tile_name: str, kind: str) -> Image.Image:
    if kind == "normal":
        rgba = (128, 128, 255, 255)
    elif kind == "metalrough":
        # Material atlas convention: G=roughness, B=metalness.
        rgba = (0, 150 if tile_name == "aether_crystal_ore" else 220,
                28 if tile_name == "aether_crystal_ore" else (12 if tile_name == "copper_ore" else 0), 255)
    else:
        rgba = (255, 255, 255, 255)
    return Image.new("RGBA", (TILE, TILE), rgba)


def paste_tile(atlas: Image.Image, tile: Image.Image, index: int) -> None:
    column, row = index % COLUMNS, index // COLUMNS
    if row >= ROWS:
        raise ValueError(f"Tile index {index} is outside the {COLUMNS}x{ROWS} atlas")
    atlas.paste(extruded_cell(tile), (column * CELL, row * CELL))


def main() -> None:
    base_path = TEXTURES / "voxel_atlas_basecolor.tga"
    expected_old = (COLUMNS * CELL, 8 * CELL)

    def load_existing_map(path: Path) -> Image.Image:
        image = Image.open(path).convert("RGBA")
        if image.size == ATLAS_SIZE:
            # Re-running the importer is safe: rebuild from the stable first eight rows.
            return image.crop((0, 0, expected_old[0], expected_old[1]))
        if image.size != expected_old:
            raise ValueError(f"Expected atlas {expected_old} or {ATLAS_SIZE}, got {image.size} in {path}")
        return image

    base = load_existing_map(base_path)

    # Expand the previous 8x8 atlas by one row without moving existing tile indices.
    expanded = Image.new("RGBA", ATLAS_SIZE, (64, 64, 72, 255))
    expanded.paste(base, (0, 0))

    maps = {
        "normal": load_existing_map(TEXTURES / "voxel_atlas_normal.tga"),
        "metalrough": load_existing_map(TEXTURES / "voxel_atlas_metalrough.tga"),
        "occlusion": load_existing_map(TEXTURES / "voxel_atlas_occlusion.tga"),
    }
    for name, image in maps.items():
        larger = Image.new("RGBA", ATLAS_SIZE, (128, 128, 255, 255) if name == "normal" else
                           ((0, 220, 0, 255) if name == "metalrough" else (255, 255, 255, 255)))
        larger.paste(image, (0, 0))
        maps[name] = larger

    preview = Image.new("RGB", (COLUMNS * TILE, ROWS * TILE), (46, 48, 54))
    for filename, index in TILES.items():
        source_path = BLOCKS / f"{filename}.png"
        if not source_path.exists():
            raise FileNotFoundError(source_path)
        tile = Image.open(source_path).convert("RGB")
        if tile.size != (TILE, TILE):
            raise ValueError(f"{source_path} is {tile.size}; all source textures must be 64x64")

        paste_tile(expanded, tile, index)
        for kind, atlas in maps.items():
            paste_tile(atlas, neutral_map(filename, kind), index)

        col, row = index % COLUMNS, index // COLUMNS
        preview.paste(tile, (col * TILE, row * TILE))

    expanded.save(base_path, format="TGA", compression=None)
    maps["normal"].save(TEXTURES / "voxel_atlas_normal.tga", format="TGA", compression=None)
    maps["metalrough"].save(TEXTURES / "voxel_atlas_metalrough.tga", format="TGA", compression=None)
    maps["occlusion"].save(TEXTURES / "voxel_atlas_occlusion.tga", format="TGA", compression=None)
    preview.resize((COLUMNS * 128, ROWS * 128), Image.Resampling.NEAREST).save(TEXTURES / "voxel_atlas_preview.png")

    # Export every populated atlas tile as a standalone 64x64 PNG as well.
    # This includes the legacy materials still used by existing block definitions.
    material_tiles = TEXTURES / "material_tiles"
    material_tiles.mkdir(parents=True, exist_ok=True)
    for index in range(69):
        col, row = index % COLUMNS, index // COLUMNS
        x, y = col * CELL + GUTTER, row * CELL + GUTTER
        expanded.crop((x, y, x + TILE, y + TILE)).save(material_tiles / f"tile_{index:02d}.png")

    print(f"Wrote {len(TILES)} ARKVION starter materials and exported 69 standalone atlas tiles")
    print("Existing material indices 0-63 are preserved; new ARKVION materials occupy 64-68.")
    print("The importer is idempotent and can be run again after editing source PNGs.")


if __name__ == "__main__":
    main()
