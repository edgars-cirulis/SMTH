#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/PrecipitationCeiling.hpp"

#include <cassert>
#include <functional>
#include <iostream>

using namespace Engine::Voxel;

namespace {
struct Scene {
    std::function<BlockId(int, int, int)> extra = [](int, int, int) { return Air; };
    BlockId operator()(int x, int y, int z) const { return y <= 60 ? Blocks::Stone : extra(x, y, z); }
};

void testEncoding()
{
    for (int y = PrecipitationCeiling::kFloorY; y < PrecipitationCeiling::kFloorY + PrecipitationCeiling::kRangeY; ++y) {
        const std::uint16_t texel = PrecipitationCeiling::encode(y);
        assert(texel > 0);
        assert(PrecipitationCeiling::decode(texel) == y);
    }
    assert(PrecipitationCeiling::decode(0) < PrecipitationCeiling::kFloorY);
    assert(PrecipitationCeiling::encode(100) > PrecipitationCeiling::encode(99));
    const float top = static_cast<float>(PrecipitationCeiling::encode(80)) / 65535.0f * static_cast<float>(PrecipitationCeiling::kRangeY) +
                      static_cast<float>(PrecipitationCeiling::kFloorY);
    assert(top > 80.9f && top < 81.1f);
}

void testWhatStops()
{
    assert(PrecipitationCeiling::stopsPrecipitation(Blocks::Stone));
    assert(PrecipitationCeiling::stopsPrecipitation(Blocks::Leaves));
    assert(PrecipitationCeiling::stopsPrecipitation(Blocks::Water));
    assert(!PrecipitationCeiling::stopsPrecipitation(Air));
    assert(!PrecipitationCeiling::stopsPrecipitation(Blocks::ShortGrass));
    assert(!PrecipitationCeiling::stopsPrecipitation(Blocks::OakFence));
    assert(!PrecipitationCeiling::stopsPrecipitation(Blocks::GlassPane));
    assert(!PrecipitationCeiling::stopsPrecipitation(Blocks::Ladder));
    assert(!PrecipitationCeiling::stopsPrecipitation(Blocks::Torch));
    assert(PrecipitationCeiling::stopsPrecipitation(Blocks::FirstSlab));
    assert(PrecipitationCeiling::stopsPrecipitation(Blocks::Glass));
    assert(!PrecipitationCeiling::stopsPrecipitation(Blocks::Poppy));
}

void testColumns()
{
    Scene scene;
    scene.extra = [](int x, int y, int z) {
        if (y == 64 && x >= 8 && x <= 12 && z >= 8 && z <= 12)
            return Blocks::Brick;
        if (x == 14 && z == 10 && y == 61)
            return Blocks::ShortGrass;
        if (x == 20 && z == 10 && y >= 61 && y <= 70)
            return y < 68 ? Blocks::Wood : Blocks::Leaves;
        return Air;
    };
    const int top = 100;
    const int bottom = 0;
    assert(PrecipitationCeiling::ceilingAt(scene, 0, 0, top, bottom) == 60);
    assert(PrecipitationCeiling::ceilingAt(scene, 14, 10, top, bottom) == 60);
    assert(PrecipitationCeiling::ceilingAt(scene, 10, 10, top, bottom) == 64);
    assert(PrecipitationCeiling::ceilingAt(scene, 20, 10, top, bottom) == 70);
    assert(PrecipitationCeiling::ceilingAt(scene, 0, 0, 100, 70) == 69);
    assert(PrecipitationCeiling::ceilingAt(scene, 0, 0, 50, 40) == 50);
}

void testRefresh()
{
    Scene scene;
    scene.extra = [](int x, int y, int z) { return (y == 64 && x >= 8 && x <= 12 && z >= 8 && z <= 12) ? Blocks::Brick : Air; };
    PrecipitationCeiling map;
    assert(map.refresh(scene, 10, 62, 10, 0));
    assert(!map.refresh(scene, 10, 62, 10, 0));
    assert(PrecipitationCeiling::decode(map.at(10, 10)) == 64);
    assert(PrecipitationCeiling::decode(map.at(8, 8)) == 64);
    assert(PrecipitationCeiling::decode(map.at(9, 12)) == 64);

    for (int i = 0; i < 4096 / 160 + 2; ++i)
        map.refresh(scene, 10, 62, 10, 160);
    for (int z = 10 - 31; z <= 10 + 31; ++z) {
        for (int x = 10 - 31; x <= 10 + 31; ++x) {
            const int expected = (x >= 8 && x <= 12 && z >= 8 && z <= 12) ? 64 : 60;
            assert(PrecipitationCeiling::decode(map.at(x, z)) == expected);
        }
    }

    for (int i = 0; i < 4096 / 160 + 2; ++i)
        map.refresh(scene, 10 + 64, 62, 10, 160);
    assert(PrecipitationCeiling::decode(map.at(10 + 64, 10)) == 60);

    Scene built = scene;
    built.extra = [](int x, int y, int z) { return (y == 70 && x >= -2 && x <= 2 && z >= -2 && z <= 2) ? Blocks::Brick : Air; };
    map.refresh(built, 0, 62, 0, 0);
    assert(PrecipitationCeiling::decode(map.at(0, 0)) == 70);
}
}

int main()
{
    testEncoding();
    testWhatStops();
    testColumns();
    testRefresh();
    std::cout << "precipitation_ceiling_smoke passed\n";
    return 0;
}
