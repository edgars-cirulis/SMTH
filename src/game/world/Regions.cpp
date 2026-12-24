#include "Regions.hpp"

#include "engine/voxel/Noise.hpp"
#include "engine/voxel/VoxelTypes.hpp"

#include <array>
#include <string_view>

namespace Game {
namespace {
using Engine::Voxel::Biome;

constexpr int kRegionSize = 448;
using Words = std::array<std::string_view, 4>;

struct Land {
    std::string_view kind;
    Words places;
    Words moods;
};

const Land& landOf(Biome biome)
{
    static const Land open{ "Open country", { "Fields", "Reach", "Downs", "Meadows" }, { "Golden", "Windsong", "Gentle", "Lark's" } };
    static const Land wood{ "Woodland", { "Wood", "Thicket", "Grove", "Weald" }, { "Whispering", "Elder", "Mossback", "Lantern" } };
    static const Land dark{ "Deep forest", { "Gloom", "Tangle", "Hollow", "Shade" }, { "Raven's", "Sunless", "Nameless", "Old King's" } };
    static const Land cold{ "Northern forest", { "Pines", "Watch", "Stand", "Wilds" }, { "Wolfsong", "Frostbark", "Silent", "Grey" } };
    static const Land snow{ "Frozen land", { "Waste", "Expanse", "Drift", "Quiet" }, { "Pale", "Winterborn", "Glass", "Endless" } };
    static const Land dry{ "Dry land", { "Sands", "Dunes", "Barrens", "Basin" }, { "Sunscar", "Amber", "Thirsting", "Buried" } };
    static const Land red{ "Painted land", { "Mesa", "Terraces", "Canyons", "Steps" }, { "Ember", "Rustfall", "Painted", "Giant's" } };
    static const Land wet{ "Wetland", { "Mire", "Fen", "Marsh", "Shallows" }, { "Drowned", "Firefly", "Croaking", "Veiled" } };
    static const Land wild{ "Jungle", { "Canopy", "Tangle", "Green", "Deep" }, { "Emerald", "Drumming", "Serpent", "Howling" } };
    static const Land high{ "High country", { "Peaks", "Crown", "Heights", "Spires" }, { "Stormbreak", "Skyward", "Broken", "Titan's" } };
    static const Land shore{ "Coast", { "Shore", "Strand", "Landing", "Cape" }, { "Gull's", "Driftwood", "Saltwind", "Castaway" } };
    static const Land water{ "Open water", { "Sea", "Deep", "Waters", "Gulf" }, { "Wandering", "Starless", "Sapphire", "Restless" } };
    static const Land bloom{ "Blossom grove",
                             { "Blossoms", "Garden", "Orchard", "Petals" },
                             { "Rose", "Dreaming", "Falling", "First Light" } };
    switch (biome) {
        case Biome::Plains:
        case Biome::Meadow:
        case Biome::Savanna:
            return open;
        case Biome::Forest:
        case Biome::BirchForest:
            return wood;
        case Biome::DarkForest:
            return dark;
        case Biome::Taiga:
        case Biome::SnowyTaiga:
        case Biome::Grove:
            return cold;
        case Biome::SnowyPlains:
        case Biome::IceSpikes:
        case Biome::FrozenRiver:
        case Biome::FrozenOcean:
            return snow;
        case Biome::Desert:
            return dry;
        case Biome::Badlands:
            return red;
        case Biome::Swamp:
            return wet;
        case Biome::Jungle:
            return wild;
        case Biome::WindsweptHills:
        case Biome::SnowySlopes:
        case Biome::JaggedPeaks:
        case Biome::FrozenPeaks:
        case Biome::StonyPeaks:
            return high;
        case Biome::Beach:
        case Biome::SnowyBeach:
        case Biome::StonyShore:
            return shore;
        case Biome::CherryGrove:
            return bloom;
        default:
            return water;
    }
}

constexpr std::array<std::string_view, 16> kFirstNames{ "Oren", "Vael", "Isk", "Tamar", "Corr", "Ilva", "Dusk", "Mere",
                                                        "Hal",  "Sorn", "Eir", "Bram",  "Lune", "Kest", "Ruun", "Ash" };
constexpr std::array<std::string_view, 8> kLastNames{ "fall", "mark", "watch", "stead", "reach", "vow", "light", "hold" };
}

Region regionAt(std::uint32_t seed, Biome biome, int x, int z)
{
    const Land& land = landOf(biome);
    std::uint32_t kind = 2166136261u;
    for (const char c : land.kind)
        kind = (kind ^ static_cast<unsigned char>(c)) * 16777619u;
    const std::uint32_t roll =
        Engine::Voxel::hashCoords(seed ^ kind, Engine::Voxel::floorDiv(x, kRegionSize), 7, Engine::Voxel::floorDiv(z, kRegionSize));
    Region region;
    region.id = roll | 1u;
    region.kind = std::string(land.kind);
    region.name = "The " + std::string(land.moods[(roll >> 3) % land.moods.size()]) + " " +
                  std::string(land.places[(roll >> 11) % land.places.size()]);
    if (land.moods[(roll >> 3) % land.moods.size()].ends_with("'s"))
        region.name = region.name.substr(4);
    return region;
}

std::string waystoneName(std::uint32_t seed, int x, int z)
{
    const std::uint32_t roll = Engine::Voxel::hashCoords(seed ^ 0x51f15eu, x, 3, z);
    return std::string(kFirstNames[roll % kFirstNames.size()]) + std::string(kLastNames[(roll >> 8) % kLastNames.size()]);
}
}
