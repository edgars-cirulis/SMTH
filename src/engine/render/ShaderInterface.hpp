#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/voxel/Blocks.hpp"

#include <glm/glm.hpp>

namespace Engine::Render {
inline constexpr std::size_t kMaxLamps = 12;

struct FrameUniforms {
    glm::mat4 view{ 1.0f };
    glm::mat4 proj{ 1.0f };
    glm::mat4 cascadeViewProj[4]{ glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f) };
    glm::vec4 cameraPosition{ 0.0f };
    glm::vec4 sunDirection{ 0.0f };
    glm::vec4 sunColor{ 1.0f };
    glm::vec4 cascadeSplits{ 0.0f };
    float cameraNear = 0.1f;
    float cascadeBlendFraction = 0.0f;
    float shadowDepthRange = 1.0f;
    std::uint32_t debugView = 0;
    glm::vec4 skyZenith{ 0.0f };
    glm::vec4 skyHorizon{ 0.0f };
    glm::vec4 fogColor{ 0.0f };
    glm::vec4 fogRange{ 0.0f };
    glm::vec4 ambientSky{ 0.0f };
    glm::vec4 ambientGround{ 0.0f };
    glm::vec4 worldOrigin{ 0.0f };
    glm::vec4 weather{ 0.0f };
    glm::vec4 weatherSky{ 0.0f };
    glm::vec4 airLight{ 0.0f };
    glm::vec4 airDirection{ 0.0f };
    glm::vec4 wind{ 0.0f };
    glm::vec4 windDrift{ 0.0f };
    glm::vec4 storm{ 0.0f };
    glm::vec4 strikeA{ 0.0f };
    glm::vec4 strikeB{ 0.0f };
    glm::vec4 strikeInfo{ 0.0f };
    glm::vec4 lampInfo{ 0.0f };
    glm::vec4 lampSpots[kMaxLamps]{};
    glm::vec4 lampGlow[kMaxLamps]{};
};
static_assert(offsetof(FrameUniforms, cascadeViewProj) == 128);
static_assert(offsetof(FrameUniforms, cameraPosition) == 384);
static_assert(offsetof(FrameUniforms, cascadeSplits) == 432);
static_assert(offsetof(FrameUniforms, cameraNear) == 448);
static_assert(offsetof(FrameUniforms, debugView) == 460);
static_assert(offsetof(FrameUniforms, skyZenith) == 464);
static_assert(offsetof(FrameUniforms, wind) == 640);
static_assert(offsetof(FrameUniforms, lampInfo) == 736);
static_assert(sizeof(FrameUniforms) == 752 + kMaxLamps * 32);

struct MaterialRecord {
    glm::vec4 base0{ 0.0f };
    glm::vec4 base1{ 0.0f };
    glm::vec4 accent{ 0.0f };
    glm::vec4 detail{ 0.0f };
    glm::vec4 shape{ 0.0f };
    glm::vec4 extra{ 0.0f };
};
static_assert(sizeof(MaterialRecord) == 96);

inline constexpr std::uint32_t kSpriteVectors = 8;

struct MaterialBlock {
    MaterialRecord records[Voxel::kBlockTileCount]{};
    glm::uvec4 sprites[Voxel::kPlantTileCount * kSpriteVectors]{};
};
static_assert(sizeof(MaterialBlock) == Voxel::kBlockTileCount * 96 + Voxel::kPlantTileCount * kSpriteVectors * 16);

inline constexpr std::size_t kAvatarPartCount = 15;
inline constexpr std::size_t kMaxFigures = 2048;
inline constexpr std::size_t kMaxProps = 768;

struct AvatarInstance {
    glm::vec4 rotation{ 0.0f, 0.0f, 0.0f, 1.0f };
    glm::vec3 position{ 0.0f };
    float scale = 1.0f;
    glm::vec3 size{ 1.0f };
    float skyLight = 1.0f;
    glm::vec3 base{ 0.0f };
    float blockLight = 0.0f;
    std::uint32_t tilesLow = 0;
    std::uint32_t tilesHigh = 0;
    std::uint32_t tint = 0;
    std::uint32_t form = 0;
};
static_assert(sizeof(AvatarInstance) == 80);

constexpr std::uint32_t packForm(float roundness, float detail = 1.0f) noexcept
{
    const auto byte = [](float value) {
        return static_cast<std::uint32_t>(value < 0.0f ? 0.0f : (value > 255.0f ? 255.0f : value + 0.5f));
    };
    return byte(roundness * 16.0f) | byte(detail * 16.0f) << 8u;
}

inline constexpr std::uint32_t kInFrontForm = 1u << 16u;

inline std::uint32_t softForm(const glm::vec3& size, float share = 0.20f, float most = 1.1f) noexcept
{
    const float smallest = size.x < size.y ? (size.x < size.z ? size.x : size.z) : (size.y < size.z ? size.y : size.z);
    return packForm(share * smallest < most ? share * smallest : most);
}

struct VoxelPush {
    glm::mat4 shadowViewProj{ 1.0f };
};
static_assert(sizeof(VoxelPush) == 64);

struct SkyPush {
    glm::vec3 forward{};
    float tanHalfFov = 0.0f;
    glm::vec3 right{};
    float aspect = 1.0f;
    glm::vec3 up{};
    float time = 0.0f;
    glm::vec3 sunDirection{};
    float padding = 0.0f;
    glm::vec3 moonDirection{};
    float starVisibility = 0.0f;
    glm::vec3 zenith{};
    float twilight = 0.0f;
    glm::vec3 horizon{};
    float dayAmount = 1.0f;
    glm::vec3 underwaterColor{};
    float underwater = 0.0f;
};
static_assert(sizeof(SkyPush) == 128);

struct PostPush {
    glm::vec2 texelSize{};
    float bloomStrength = 0.0f;
    std::uint32_t debugView = 0;
    std::uint32_t manualSrgb = 0;
    float threshold = 1.0f;
    float knee = 0.5f;
    std::uint32_t prefilter = 0;
};
static_assert(sizeof(PostPush) == 32);

struct EffectPush {
    glm::mat4 reproject{ 1.0f };
    glm::vec4 projection{ 1.0f };
    glm::vec4 depthTerms{ 0.0f };
    glm::vec2 texelSize{ 1.0f };
    float historyWeight = 0.0f;
    std::uint32_t flags = 0;
    glm::vec4 reflection{ 0.0f };
};
static_assert(sizeof(EffectPush) == 128);
inline constexpr std::uint32_t kEffectHistoryValid = 1u;
inline constexpr std::uint32_t kEffectBlurVertical = 4u;
inline constexpr std::uint32_t kEffectPlain = 8u;

struct OutlinePush {
    glm::mat4 viewProj{ 1.0f };
    glm::vec4 block{ 0.0f };
    glm::vec4 camera{ 0.0f };
    glm::vec2 viewport{ 1.0f };
    glm::vec2 unused{ 0.0f };
    glm::vec4 size{ 1.0f, 1.0f, 1.0f, 0.0f };
};
static_assert(sizeof(OutlinePush) == 128);
inline constexpr std::uint32_t kOutlineVertexCount = 12 * 6;

struct OverlayPush {
    glm::vec2 viewportSize{};
    std::uint32_t manualSrgb = 0;
};
}
