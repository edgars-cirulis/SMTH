#include "VillageBuilders.hpp"

#include "BlockShapes.hpp"
#include "Random.hpp"

#include <algorithm>
#include <array>

namespace Engine::Voxel {
namespace {
constexpr int kFoundationDepth = 10;

constexpr int kOakFamily = 0;
constexpr int kSpruceFamily = 2;
constexpr int kAcaciaFamily = 6;
constexpr int kCobbleFamily = 9;
constexpr int kStoneBrickFamily = 11;
constexpr int kSandstoneFamily = 14;
constexpr int kSlateFamily = 21;

static_assert(detail::kFamilies[kOakFamily].full == "oak_planks");
static_assert(detail::kFamilies[kSpruceFamily].full == "spruce_planks");
static_assert(detail::kFamilies[kAcaciaFamily].full == "acacia_planks");
static_assert(detail::kFamilies[kCobbleFamily].full == "cobblestone");
static_assert(detail::kFamilies[kStoneBrickFamily].full == "stone_bricks");
static_assert(detail::kFamilies[kSandstoneFamily].full == "sandstone");
static_assert(detail::kFamilies[kSlateFamily].full == "slate_roof_tiles");

constexpr BlockId fullOf(int family)
{
    return detail::idOfName(detail::kFamilies[static_cast<std::size_t>(family)].full);
}

constexpr BlockId slabOf(int family, bool upper = false)
{
    return static_cast<BlockId>(detail::kFirstSlab + static_cast<std::size_t>(family) * detail::kSlabStates + (upper ? 1 : 0));
}

constexpr BlockId stairsOf(int family, std::uint8_t facing, bool upper = false)
{
    return static_cast<BlockId>(detail::kFirstStairs + static_cast<std::size_t>(family) * detail::kStairStates +
                                makeStairState(facing, upper ? 1 : 0));
}

constexpr BlockId fenceOf(int wood)
{
    return static_cast<BlockId>(detail::kFirstFence + wood);
}

constexpr BlockId gateOf(int wood, std::uint8_t facing)
{
    return static_cast<BlockId>(detail::kFirstGate + static_cast<std::size_t>(wood) * detail::kGateStates + makeGateState(facing, false));
}

constexpr BlockId doorOf(int wood, std::uint8_t facing, bool upper)
{
    return static_cast<BlockId>(detail::kFirstDoor + static_cast<std::size_t>(wood) * detail::kDoorStates +
                                makeDoorState(facing, false, false, upper));
}

constexpr BlockId torchOf(std::uint8_t facing)
{
    return static_cast<BlockId>(detail::kFirstTorch + 1 + facing);
}

constexpr BlockId ladderOf(std::uint8_t facing)
{
    return static_cast<BlockId>(detail::kFirstLadder + facing);
}

constexpr BlockId kPlaster = detail::idOfName("plaster");
constexpr BlockId kTimberPlaster = detail::idOfName("timber_plaster");
constexpr BlockId kCrossTimber = detail::idOfName("cross_timber_plaster");
constexpr BlockId kStoneBricks = detail::idOfName("stone_bricks");
constexpr BlockId kPolishedAndesite = detail::idOfName("polished_andesite");
constexpr BlockId kCutSandstone = detail::idOfName("cut_sandstone");
constexpr BlockId kSmoothSandstone = detail::idOfName("smooth_sandstone");
constexpr BlockId kAcaciaLog = detail::idOfName("acacia_log");
constexpr BlockId kAcaciaPlanks = detail::idOfName("acacia_planks");
constexpr BlockId kSprucePlanks = detail::idOfName("spruce_planks");
constexpr BlockId kHayBale = detail::idOfName("hay_bale");
constexpr BlockId kBookshelf = detail::idOfName("bookshelf");
constexpr BlockId kWhiteTerracotta = detail::idOfName("white_terracotta");
constexpr BlockId kOrangeTerracotta = detail::idOfName("orange_terracotta");
constexpr BlockId kRedWool = detail::idOfName("red_wool");
constexpr BlockId kWhiteWool = detail::idOfName("white_wool");
constexpr BlockId kBlueWool = detail::idOfName("blue_wool");
constexpr BlockId kYellowWool = detail::idOfName("yellow_wool");
constexpr BlockId kGreenWool = detail::idOfName("green_wool");

constexpr std::array kFlowers{
    Blocks::Dandelion, Blocks::Poppy, Blocks::Cornflower, Blocks::OxeyeDaisy, Blocks::Allium, Blocks::PinkTulip
};

struct Palette {
    BlockId log = Blocks::Wood;
    BlockId wall = Blocks::OakPlanks;
    BlockId base = Blocks::Cobblestone;
    BlockId floor = Blocks::OakPlanks;
    BlockId apron = Blocks::CoarseDirt;
    BlockId chimney = Blocks::Cobblestone;
    BlockId surface = Blocks::Grass;
    int plankFamily = kOakFamily;
    int wood = 0;
    bool flat = false;
};

Palette paletteFor(VillageStyle style, Random& random)
{
    Palette palette;
    const float roll = random.unit();
    switch (style) {
        case VillageStyle::Timber:
            palette.wall = roll < 0.3f ? kPlaster : roll < 0.55f ? kTimberPlaster : roll < 0.75f ? kCrossTimber : Blocks::OakPlanks;
            palette.floor = random.chance(0.7f) ? Blocks::OakPlanks : kSprucePlanks;
            break;
        case VillageStyle::Spruce:
            palette.log = Blocks::PineWood;
            palette.wall = roll < 0.4f ? kSprucePlanks : roll < 0.6f ? Blocks::Cobblestone : roll < 0.8f ? kPlaster : kStoneBricks;
            palette.floor = kSprucePlanks;
            palette.plankFamily = kSpruceFamily;
            palette.wood = 2;
            break;
        case VillageStyle::Acacia:
            palette.log = kAcaciaLog;
            palette.wall = roll < 0.35f ? kAcaciaPlanks : roll < 0.6f ? kWhiteTerracotta : roll < 0.85f ? kPlaster : kOrangeTerracotta;
            palette.floor = kAcaciaPlanks;
            palette.plankFamily = kAcaciaFamily;
            palette.wood = 6;
            break;
        case VillageStyle::Sandstone:
            palette.log = kCutSandstone;
            palette.wall = roll < 0.4f ? Blocks::Sandstone : roll < 0.75f ? kCutSandstone : kSmoothSandstone;
            palette.base = Blocks::Sandstone;
            palette.floor = kSmoothSandstone;
            palette.apron = Blocks::Sand;
            palette.chimney = Blocks::Sandstone;
            palette.surface = Blocks::Sand;
            palette.plankFamily = kAcaciaFamily;
            palette.wood = 6;
            palette.flat = true;
            break;
    }
    return palette;
}

class Builder {
   public:
    Builder(ColumnBuffer& target, const VillagePiece& source, bool withPlants)
        : column(target)
        , piece(source)
        , plants(withPlants)
        , rightX(kFacingX[(source.facing + 1) & 3])
        , rightZ(kFacingZ[(source.facing + 1) & 3])
        , frontX(kFacingX[source.facing])
        , frontZ(kFacingZ[source.facing])
    {}

    int width() const noexcept { return piece.width; }
    int depth() const noexcept { return piece.depth; }
    std::uint8_t dir(int local) const noexcept { return static_cast<std::uint8_t>((piece.facing + local) & 3); }
    int worldX(int u, int v) const noexcept { return piece.anchorX + u * rightX - v * frontX; }
    int worldZ(int u, int v) const noexcept { return piece.anchorZ + u * rightZ - v * frontZ; }
    bool inColumn(int u, int v) const noexcept { return column.contains(worldX(u, v), piece.groundY, worldZ(u, v)); }

    BlockId get(int u, int h, int v) const noexcept { return column.get(worldX(u, v), piece.groundY + h, worldZ(u, v)); }

    void put(int u, int h, int v, BlockId id) const noexcept { column.set(worldX(u, v), piece.groundY + h, worldZ(u, v), id); }

    void plant(int u, int h, int v, BlockId id) const noexcept
    {
        if (plants)
            put(u, h, v, id);
    }

    void box(int u0, int h0, int v0, int u1, int h1, int v1, BlockId id) const noexcept
    {
        for (int v = v0; v <= v1; ++v)
            for (int u = u0; u <= u1; ++u)
                if (inColumn(u, v))
                    for (int h = h0; h <= h1; ++h)
                        put(u, h, v, id);
    }

    void ring(int u0, int v0, int u1, int v1, int h0, int h1, BlockId id) const noexcept
    {
        box(u0, h0, v0, u1, h1, v0, id);
        box(u0, h0, v1, u1, h1, v1, id);
        box(u0, h0, v0, u0, h1, v1, id);
        box(u1, h0, v0, u1, h1, v1, id);
    }

   private:
    ColumnBuffer& column;
    const VillagePiece& piece;
    bool plants;
    int rightX;
    int rightZ;
    int frontX;
    int frontZ;
};

bool isGround(BlockId id) noexcept
{
    return id != Air && !isPlant(id) && !isWater(id) && blockDefinition(id).solid;
}

void fillDown(const Builder& b, int u, int v, BlockId filler)
{
    for (int h = -1; h >= -kFoundationDepth; --h) {
        if (isGround(b.get(u, h, v)))
            break;
        b.put(u, h, v, filler);
    }
}

void prepare(const Builder& b, const Palette& palette, int height, bool foundation = true)
{
    for (int v = -1; v <= b.depth(); ++v) {
        for (int u = -1; u <= b.width(); ++u) {
            if (!b.inColumn(u, v))
                continue;
            const bool inside = u >= 0 && u < b.width() && v >= 0 && v < b.depth();
            b.box(u, 1, v, u, height, v, Air);
            if (inside && foundation) {
                fillDown(b, u, v, palette.base);
                b.put(u, 0, v, palette.floor);
            } else if (!inside) {
                fillDown(b, u, v, Blocks::Dirt);
                b.put(u, 0, v, palette.apron);
            }
        }
    }
}

void gableRoof(const Builder& b, int family, int u0, int v0, int u1, int v1, int eave, bool ridgeAlongU, BlockId gableWall)
{
    const int lengthU = u1 - u0 + 1;
    const int lengthV = v1 - v0 + 1;
    const int along = ridgeAlongU ? lengthU : lengthV;
    const int across = ridgeAlongU ? lengthV : lengthU;
    const int rows = across / 2 + 1;
    const std::uint8_t lowFacing = b.dir(ridgeAlongU ? 2 : 1);
    const std::uint8_t highFacing = b.dir(ridgeAlongU ? 0 : 3);
    const auto place = [&](int a, int c, int h, BlockId id) {
        if (ridgeAlongU)
            b.put(u0 + a, h, v0 + c, id);
        else
            b.put(u0 + c, h, v0 + a, id);
    };
    for (int k = 0; k < rows; ++k) {
        for (int a = -1; a <= along; ++a) {
            place(a, k - 1, eave + k, stairsOf(family, lowFacing));
            place(a, across - k, eave + k, stairsOf(family, highFacing));
        }
    }
    if (across % 2 == 1) {
        const int mid = across / 2;
        for (int a = -1; a <= along; ++a)
            place(a, mid, eave + mid, fullOf(family));
    }
    for (int k = 1; k < rows; ++k) {
        for (int c = k; c <= across - 1 - k; ++c) {
            place(0, c, eave + k, gableWall);
            place(along - 1, c, eave + k, gableWall);
        }
    }
}

void flatRoof(const Builder& b, const Palette& palette, int eave)
{
    b.box(0, eave + 1, 0, b.width() - 1, eave + 1, b.depth() - 1, palette.floor);
    b.ring(0, 0, b.width() - 1, b.depth() - 1, eave + 2, eave + 2, slabOf(kSandstoneFamily));
}

void placeWindow(const Builder& b, int u, int h, int v)
{
    b.put(u, h, v, Blocks::GlassPane);
}

struct HouseShape {
    int wallHeight = 3;
    bool twoFloors = false;
    int windowRows = 1;
};

void furnishTable(const Builder& b, const Palette& palette, int u, int v)
{
    b.put(u, 1, v, fenceOf(palette.wood));
    b.put(u, 2, v, slabOf(palette.plankFamily));
    b.put(u, 1, v + 1, stairsOf(palette.plankFamily, b.dir(2)));
}

void furnishBed(const Builder& b, int u, int h, int v)
{
    const std::uint8_t towardsWall = b.dir(2);
    b.put(u, h, v, withState(Blocks::Bed, towardsWall));
    b.put(u, h, v + 1, withState(Blocks::Bed, static_cast<std::uint8_t>(towardsWall | 4u)));
}

void buildHouse(const Builder& b, const Palette& palette, const VillagePiece& piece, Random& random, const HouseShape& shape, bool chimney)
{
    const int w = b.width();
    const int d = b.depth();
    const int wh = shape.wallHeight;
    const int doorU = (w - 1) / 2;
    const bool ridgeAlongU = w == d ? random.chance(0.5f) : w > d;
    const int across = ridgeAlongU ? d : w;
    const int roofRise = across / 2 + 1;

    prepare(b, palette, wh + roofRise + 3);

    for (int h = 1; h <= wh; ++h) {
        const BlockId wallBlock = h == 1 ? palette.base : palette.wall;
        b.ring(0, 0, w - 1, d - 1, h, h, wallBlock);
    }
    for (const int u : { 0, w - 1 })
        for (const int v : { 0, d - 1 })
            b.box(u, 1, v, u, wh, v, palette.log);

    b.put(doorU, 1, 0, doorOf(palette.wood, b.dir(2), false));
    b.put(doorU, 2, 0, doorOf(palette.wood, b.dir(2), true));

    const int lowerWindow = 2;
    const int upperWindow = shape.twoFloors ? 6 : lowerWindow;
    for (const int h : { lowerWindow, upperWindow }) {
        for (int row = 0; row < shape.windowRows; ++row) {
            for (const int u : { doorU - 2, doorU + 2 })
                if (u >= 1 && u <= w - 2)
                    placeWindow(b, u, h + row, 0);
            placeWindow(b, 0, h + row, d / 2);
            placeWindow(b, w - 1, h + row, d / 2);
            placeWindow(b, doorU, h + row, d - 1);
        }
        if (!shape.twoFloors)
            break;
    }

    if (palette.flat)
        flatRoof(b, palette, wh);
    else
        gableRoof(b, piece.roofFamily, 0, 0, w - 1, d - 1, wh, ridgeAlongU, palette.wall);
    if (!ridgeAlongU && !palette.flat && across >= 5)
        placeWindow(b, doorU, wh + 1, 0);

    b.put(doorU + 1, 2, -1, torchOf(b.dir(0)));
    if (doorU - 1 >= 1)
        b.put(doorU - 1, 2, -1, torchOf(b.dir(0)));

    if (shape.twoFloors) {
        b.box(1, 4, 1, w - 2, 4, d - 2, palette.floor);
        b.put(1, 4, d - 2, Air);
        b.box(1, 1, d - 2, 1, 5, d - 2, ladderOf(b.dir(0)));
        furnishBed(b, w - 2, 5, d - 3);
        b.put(w - 3, 1, d - 2, Blocks::Chest);
        b.put(2, 6, d - 2, torchOf(b.dir(0)));
        b.put(w - 3, 6, d - 2, torchOf(b.dir(0)));
        b.put(2, 3, d - 2, torchOf(b.dir(0)));
        furnishTable(b, palette, w - 2, 1);
        b.box(w - 2, 1, d - 2, w - 2, 2, d - 2, kBookshelf);
        return;
    }

    if (random.chance(0.8f)) {
        furnishBed(b, 1, 1, d - 3);
    }
    if (chimney) {
        const int top = wh + 3;
        b.box(w - 2, 1, d - 2, w - 2, top, d - 2, palette.chimney);
        b.put(w - 2, top + 1, d - 2, slabOf(kCobbleFamily));
    }
    furnishTable(b, palette, w - 2, 1);
    if (random.chance(0.6f))
        b.put(1, 1, 1, Blocks::Chest);
    else
        b.put(1, 1, 1, Blocks::CraftingTable);
    b.put(2, 3, d - 2, torchOf(b.dir(0)));
    if (w - 3 != 2 && !chimney)
        b.put(w - 3, 3, d - 2, torchOf(b.dir(0)));
}

void buildHall(const Builder& b, const Palette& palette, const VillagePiece& piece, Random& random)
{
    const int w = b.width();
    const int d = b.depth();
    const int wh = 4;
    const int doorU = (w - 1) / 2;
    prepare(b, palette, wh + w / 2 + 4);

    for (int h = 1; h <= wh; ++h)
        b.ring(0, 0, w - 1, d - 1, h, h, h == 1 ? palette.base : palette.wall);
    for (const int u : { 0, w - 1 })
        for (const int v : { 0, d - 1 })
            b.box(u, 1, v, u, wh, v, palette.log);
    for (int v = 3; v < d - 1; v += 3) {
        b.box(0, 1, v, 0, wh, v, palette.log);
        b.box(w - 1, 1, v, w - 1, wh, v, palette.log);
    }

    b.put(doorU, 1, 0, doorOf(palette.wood, b.dir(2), false));
    b.put(doorU, 2, 0, doorOf(palette.wood, b.dir(2), true));
    for (const int u : { doorU - 3, doorU - 2, doorU + 2, doorU + 3 })
        if (u >= 1 && u <= w - 2)
            for (int h = 2; h <= 3; ++h)
                placeWindow(b, u, h, 0);
    for (int v = 1; v < d - 1; ++v) {
        if (v % 3 == 0)
            continue;
        for (int h = 2; h <= 3; ++h) {
            placeWindow(b, 0, h, v);
            placeWindow(b, w - 1, h, v);
        }
    }

    if (palette.flat)
        flatRoof(b, palette, wh);
    else
        gableRoof(b, piece.roofFamily, 0, 0, w - 1, d - 1, wh, w > d, palette.wall);

    b.put(doorU + 1, 2, -1, torchOf(b.dir(0)));
    b.put(doorU - 1, 2, -1, torchOf(b.dir(0)));

    for (int u = 2; u <= w - 3; ++u) {
        if (u == doorU)
            continue;
        if ((u & 1) == 0)
            b.put(u, 1, 3, fenceOf(palette.wood));
        b.put(u, 2, 3, slabOf(palette.plankFamily));
        b.put(u, 1, 2, stairsOf(palette.plankFamily, b.dir(0)));
        b.put(u, 1, 4, stairsOf(palette.plankFamily, b.dir(2)));
    }
    for (int u = 1; u <= w - 3; ++u)
        if (random.chance(0.75f))
            b.box(u, 1, d - 2, u, 2, d - 2, kBookshelf);
    b.box(w - 2, 1, d - 2, w - 2, wh + 3, d - 2, palette.chimney);
    b.put(w - 2, wh + 4, d - 2, slabOf(kCobbleFamily));
    b.put(1, 3, 3, torchOf(b.dir(1)));
    b.put(w - 2, 3, 3, torchOf(b.dir(3)));
}

void buildChurch(const Builder& b, const Palette& palette, Random& random)
{
    const int w = b.width();
    const int d = b.depth();
    const int naveStart = 3;
    const int wh = 6;
    const BlockId wall = palette.flat ? Blocks::Sandstone : kStoneBricks;
    const BlockId pillar = palette.flat ? kCutSandstone : kPolishedAndesite;
    const int roofFamily = palette.flat ? kSandstoneFamily : kSlateFamily;
    const BlockId roofBlock = fullOf(roofFamily);
    Palette church = palette;
    church.floor = palette.flat ? kSmoothSandstone : kPolishedAndesite;
    prepare(b, church, 20);

    for (int h = 1; h <= wh; ++h)
        b.ring(0, naveStart, w - 1, d - 1, h, h, h == 1 ? palette.base : wall);
    for (const int u : { 0, w - 1 }) {
        for (const int v : { naveStart, 5, 8, d - 1 })
            b.box(u, 1, v, u, wh, v, pillar);
    }
    for (const int v : { 4, 9 }) {
        for (const int u : { 0, w - 1 })
            b.box(u, 3, v, u, 5, v, Blocks::GlassPane);
    }
    for (const int v : { 6, 7 }) {
        for (const int u : { 0, w - 1 })
            b.box(u, 3, v, u, 5, v, Blocks::GlassPane);
    }
    b.box(w / 2, 3, d - 1, w / 2, 5, d - 1, Blocks::GlassPane);
    b.box(w / 2 - 1, 4, d - 1, w / 2 + 1, 4, d - 1, Blocks::GlassPane);

    gableRoof(b, roofFamily, 0, naveStart, w - 1, d - 1, wh, false, wall);

    const int tu0 = 2;
    const int tu1 = w - 3;
    for (int h = 1; h <= 12; ++h)
        b.ring(tu0, 0, tu1, 2, h, h, h == 1 ? palette.base : wall);
    for (const int u : { tu0, tu1 })
        for (const int v : { 0, 2 })
            b.box(u, 1, v, u, 12, v, pillar);
    const int doorU = w / 2;
    b.put(doorU, 1, 0, doorOf(palette.wood, b.dir(2), false));
    b.put(doorU, 2, 0, doorOf(palette.wood, b.dir(2), true));
    b.box(doorU, 1, 2, doorU, 2, 2, Air);
    b.box(doorU, 1, naveStart, doorU, 2, naveStart, Air);
    b.box(doorU, 1, 1, doorU, 11, 1, ladderOf(b.dir(3)));
    for (const int h : { 9, 10 }) {
        b.put(doorU, h, 0, Blocks::GlassPane);
        b.put(doorU, h, 2, Blocks::GlassPane);
        b.put(tu0, h, 1, Blocks::GlassPane);
    }
    for (int v = 0; v <= 2; ++v) {
        for (int u = tu0; u <= tu1; ++u) {
            if (u == tu0)
                b.put(u, 13, v, stairsOf(roofFamily, b.dir(1)));
            else if (u == tu1)
                b.put(u, 13, v, stairsOf(roofFamily, b.dir(3)));
            else if (v == 0)
                b.put(u, 13, v, stairsOf(roofFamily, b.dir(2)));
            else if (v == 2)
                b.put(u, 13, v, stairsOf(roofFamily, b.dir(0)));
            else
                b.put(u, 13, v, roofBlock);
        }
    }
    b.put(doorU, 14, 1, roofBlock);
    b.put(doorU, 15, 1, fenceOf(palette.wood));
    b.put(doorU, 16, 1, fenceOf(palette.wood));

    b.put(doorU - 1, 2, -1, torchOf(b.dir(0)));
    b.put(doorU + 1, 2, -1, torchOf(b.dir(0)));

    for (int v = naveStart + 1; v <= d - 2; ++v)
        b.put(doorU, 0, v, kRedWool);
    for (const int v : { 5, 7 }) {
        for (const int u : { 1, 2 })
            b.put(u, 1, v, stairsOf(palette.plankFamily, b.dir(0)));
        for (const int u : { w - 3, w - 2 })
            b.put(u, 1, v, stairsOf(palette.plankFamily, b.dir(0)));
    }
    b.put(doorU - 1, 1, d - 2, kBookshelf);
    b.put(doorU + 1, 1, d - 2, kBookshelf);
    b.put(doorU, 1, d - 2, slabOf(kStoneBrickFamily));
    for (const int v : { 5, 8 }) {
        b.put(1, 3, v, torchOf(b.dir(1)));
        b.put(w - 2, 3, v, torchOf(b.dir(3)));
    }
    if (random.chance(0.5f))
        b.put(doorU, 2, d - 2, Blocks::Glowstone);
}

void buildGarden(const Builder& b, const Palette& palette, Random& random)
{
    const int w = b.width();
    const int d = b.depth();
    Palette garden = palette;
    garden.floor = palette.surface;
    garden.base = Blocks::Dirt;
    prepare(b, garden, 4);

    b.ring(0, 0, w - 1, d - 1, 1, 1, fenceOf(palette.wood));
    const int gateU = (w - 1) / 2;
    b.put(gateU, 1, 0, gateOf(palette.wood, b.dir(0)));
    b.put(gateU, 0, 0, Blocks::CoarseDirt);

    if (palette.surface == Blocks::Sand) {
        for (int v = 1; v < d - 1; ++v)
            for (int u = 1; u < w - 1; ++u)
                b.put(u, 0, v, random.chance(0.5f) ? Blocks::Sand : Blocks::CoarseDirt);
        b.put(w / 2, 0, d / 2, Blocks::Water);
        b.put(1, 0, 1, Blocks::Sand);
        b.put(w - 2, 0, d - 2, Blocks::Sand);
        b.plant(1, 1, 1, Blocks::Cactus);
        b.plant(w - 2, 1, d - 2, Blocks::Cactus);
        b.plant(w - 2, 1, 1, Blocks::DeadBush);
        return;
    }

    for (int u = 2; u <= w - 3; u += 2) {
        const BlockId flower = kFlowers[random.next() % kFlowers.size()];
        for (int v = 1; v <= d - 2; ++v)
            if (!(u == w / 2 && v == d / 2) && random.chance(0.85f))
                b.plant(u, 1, v, flower);
    }
    b.put(w / 2, 0, d / 2, Blocks::Water);
    b.put(1, 1, d - 2, kHayBale);
    b.put(w - 2, 1, d - 2, kHayBale);
    b.put(w - 2, 2, d - 2, kHayBale);
}

void buildStall(const Builder& b, const Palette& palette, Random& random)
{
    Palette stall = palette;
    stall.base = Blocks::Cobblestone;
    prepare(b, stall, 5);
    const std::array<BlockId, 4> colors{ kRedWool, kBlueWool, kYellowWool, kGreenWool };
    const BlockId stripe = colors[random.next() % colors.size()];
    for (const int u : { 0, 2 })
        for (const int v : { 0, 2 })
            b.box(u, 1, v, u, 2, v, fenceOf(palette.wood));
    for (int v = 0; v <= 2; ++v)
        for (int u = 0; u <= 2; ++u)
            b.put(u, 3, v, ((u + v) & 1) == 0 ? stripe : kWhiteWool);
    for (int u = 0; u <= 2; ++u) {
        b.put(u, 1, 2, slabOf(palette.plankFamily));
        const std::array<BlockId, 3> goods{ kHayBale, kBookshelf, Blocks::Glowstone };
        if (random.chance(0.7f))
            b.put(u, 2, 2, goods[random.next() % goods.size()]);
    }
}

void buildWell(const Builder& b, const Palette& palette)
{
    Palette well = palette;
    well.floor = palette.flat ? Blocks::Sandstone : Blocks::Cobblestone;
    prepare(b, well, 6);
    const int family = palette.flat ? kSandstoneFamily : kCobbleFamily;
    b.ring(0, 0, 2, 2, 1, 1, fullOf(family));
    b.put(1, 0, 1, Blocks::Water);
    for (const int u : { 0, 2 })
        for (const int v : { 0, 2 })
            b.box(u, 2, v, u, 3, v, fenceOf(palette.wood));
    b.box(0, 4, 0, 2, 4, 2, slabOf(family));
}

void buildLamp(const Builder& b, const Palette& palette)
{
    b.box(0, 1, 0, 0, 5, 0, Air);
    b.put(0, 0, 0, palette.base);
    b.box(0, 1, 0, 0, 3, 0, fenceOf(palette.wood));
    b.put(0, 4, 0, Blocks::Glowstone);
}
}

void buildVillagePiece(ColumnBuffer& column, const VillagePiece& piece, VillageStyle style, bool plants)
{
    Random random(piece.seed);
    const Palette palette = paletteFor(style, random);
    const Builder builder(column, piece, plants);
    switch (piece.kind) {
        case PieceKind::Cottage:
            buildHouse(builder, palette, piece, random, { 3, false, 1 }, true);
            break;
        case PieceKind::House:
            buildHouse(builder, palette, piece, random, { 3, false, 1 }, random.chance(0.6f));
            break;
        case PieceKind::TallHouse:
            buildHouse(builder, palette, piece, random, { 7, true, 1 }, false);
            break;
        case PieceKind::Hall:
            buildHall(builder, palette, piece, random);
            break;
        case PieceKind::Church:
            buildChurch(builder, palette, random);
            break;
        case PieceKind::Garden:
            buildGarden(builder, palette, random);
            break;
        case PieceKind::Stall:
            buildStall(builder, palette, random);
            break;
        case PieceKind::Well:
            buildWell(builder, palette);
            break;
        case PieceKind::Lamp:
            buildLamp(builder, palette);
            break;
    }
}
}
