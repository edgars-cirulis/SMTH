#ifndef PLANT_TILE_GLSL
#define PLANT_TILE_GLSL

const uint FIRST_PLANT_TILE = 69u;
const uint LAST_PLANT_TILE = 83u;
bool isPlantTile(uint tileIndex) {
    return tileIndex >= FIRST_PLANT_TILE && tileIndex <= LAST_PLANT_TILE;
}

#endif
