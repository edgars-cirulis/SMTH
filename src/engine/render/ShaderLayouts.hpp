#pragma once

#include <cstddef>
#include <cstdint>
#include <glm/glm.hpp>

namespace ShaderLayout {

static constexpr uint32_t SET_FRAME = 0;
static constexpr uint32_t SET_MATERIAL = 1;

static constexpr uint32_t BIND_CAMERA = 0;
static constexpr uint32_t BIND_LIGHT = 1;
static constexpr uint32_t BIND_TRANSFORMS = 2;
static constexpr uint32_t BIND_SHADOW_MAP = 3;
static constexpr uint32_t BIND_GTAO = 4;

static constexpr uint32_t BIND_BASE_COLOR = 0;
static constexpr uint32_t BIND_NORMAL = 1;
static constexpr uint32_t BIND_METAL_ROUGH = 2;
static constexpr uint32_t BIND_OCCLUSION = 3;
static constexpr uint32_t BIND_EMISSIVE = 4;
static constexpr uint32_t BIND_MATERIAL = 5;

struct CameraUBO {
    glm::mat4 view{ 1.0f };
    glm::mat4 proj{ 1.0f };
    glm::vec3 camPos{ 0.0f };
    float _pad0 = 0.0f;
};

struct LightUBO {
    glm::vec3 lightDir{ 0.0f, 1.0f, 0.0f };
    float lightIntensity = 1.0f;
    glm::vec3 lightColor{ 1.0f };
    float exposure = 1.0f;
    glm::mat4 lightViewProj{ 1.0f };  // Compatibility alias for cascade 0.
    glm::mat4 cascadeViewProj[4]{ glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f) };
    glm::vec4 cascadeSplits{ 1.0f, 10.0f, 40.0f, 160.0f };
    // Orthographic light-space depth range (world units) for each cascade.
    glm::vec4 cascadeDepthRanges{ 128.0f };
    // World-space size of one shadow texel in each cascade. Used for stable
    // receiver normal bias so bias scales with the actual shadow-map footprint.
    glm::vec4 cascadeTexelWorldSizes{ 0.02f };
    // x = camera near plane; y = cascade transition fraction.
    // x=camera near; y=cascade blend fraction; z=manual sRGB transfer for UNORM swapchains.
    glm::vec4 cascadeBlendParams{ 0.1f, 0.10f, 0.0f, 0.0f };
    glm::vec4 fogColor{ 0.39f, 0.53f, 0.67f, 1.0f };
    // x=start distance; y=end distance; z=enabled; w=reserved.
    glm::vec4 fogParams{ 58.0f, 190.0f, 1.0f, 0.0f };
};

// Keep the CPU uniform layout byte-for-byte compatible with the std140
// LightUBO declaration in shaders/shared.glsl. Fail at compile time if GLM is
// configured with a different vector/matrix packing mode.
static_assert(sizeof(glm::vec3) == 12, "LightUBO expects default packed GLM vec3 types");
static_assert(sizeof(glm::mat4) == 64, "LightUBO expects 64-byte GLM mat4 types");
static_assert(offsetof(LightUBO, lightViewProj) == 32);
static_assert(offsetof(LightUBO, cascadeViewProj) == 96);
static_assert(offsetof(LightUBO, cascadeSplits) == 352);
static_assert(offsetof(LightUBO, cascadeDepthRanges) == 368);
static_assert(offsetof(LightUBO, cascadeTexelWorldSizes) == 384);
static_assert(offsetof(LightUBO, cascadeBlendParams) == 400);
static_assert(offsetof(LightUBO, fogColor) == 416);
static_assert(offsetof(LightUBO, fogParams) == 432);
static_assert(sizeof(LightUBO) == 448);

struct MaterialUBO {
    glm::vec4 baseColorFactor{ 1.0f };
    glm::vec2 metallicRoughnessFactor{ 1.0f, 1.0f };
    glm::vec2 _pad0{ 0.0f };
    glm::vec4 emissiveFactor{ 0.0f };
    glm::vec4 occlusionParams{ 1.0f, 0.0f, 0.0f, 0.0f };
    // x=cutoff, y=alpha-mask compatibility, z=double-sided, w=alphaMode (0/1/2).
    glm::vec4 surfaceParams{ 0.5f, 0.0f, 0.0f, 0.0f };
    // x=normalTexture.scale; remaining components reserved.
    glm::vec4 normalParams{ 1.0f, 0.0f, 0.0f, 0.0f };
};

struct SkyPC {
    glm::mat4 invViewProj{ 1.0f };
};

}  // namespace ShaderLayout
