#pragma once

#include <cstddef>
#include <cstdint>
#include <glm/glm.hpp>

// CPU mirrors of the uniform and push constant blocks declared in shaders/.
namespace Engine::Render {

// std140 block `FrameUniforms` in shaders/shared.glsl.
struct FrameUniforms {
    glm::mat4 view{ 1.0f };
    glm::mat4 proj{ 1.0f };
    glm::mat4 cascadeViewProj[4]{ glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f) };
    glm::vec4 cameraPosition{ 0.0f };  // xyz
    glm::vec4 sunDirection{ 0.0f };    // xyz towards the sun, w intensity
    glm::vec4 sunColor{ 1.0f };        // rgb, w exposure
    glm::vec4 cascadeSplits{ 0.0f };   // Far view depth of each cascade.
    float cameraNear = 0.1f;
    float cascadeBlendFraction = 0.0f;
    float shadowDepthRange = 1.0f;  // Light-space depth range, same in every cascade.
    std::uint32_t debugView = 0;
    std::uint32_t manualSrgb = 0;
    std::uint32_t padding[3]{};
};
static_assert(offsetof(FrameUniforms, cascadeViewProj) == 128);
static_assert(offsetof(FrameUniforms, cameraPosition) == 384);
static_assert(offsetof(FrameUniforms, cascadeSplits) == 432);
static_assert(offsetof(FrameUniforms, cameraNear) == 448);
static_assert(offsetof(FrameUniforms, manualSrgb) == 464);
static_assert(sizeof(FrameUniforms) == 480);

// Push constants shared by the mesh and shadow pipelines (vertex stage).
struct VoxelPush {
    glm::mat4 shadowViewProj{ 1.0f };  // Set once per cascade; unused by the mesh pass.
    glm::vec4 chunkOffset{ 0.0f };     // Set per chunk, relative to the render origin.
};
static_assert(sizeof(VoxelPush) == 80);

// Push constants of the sky pipeline (fragment stage).
struct SkyPush {
    glm::vec3 forward{};
    float tanHalfFov = 0.0f;
    glm::vec3 right{};
    float aspect = 1.0f;
    glm::vec3 up{};
    float time = 0.0f;
    glm::vec3 sunDirection{};
    float manualSrgb = 0.0f;
};
static_assert(sizeof(SkyPush) == 64);

// Push constants of the overlay pipeline.
struct OverlayPush {
    glm::vec2 viewportSize{};
};

}  // namespace Engine::Render
