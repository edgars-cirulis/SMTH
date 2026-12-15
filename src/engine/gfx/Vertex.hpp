#pragma once

#include <cstdint>
#include <glm/glm.hpp>

// CPU-side vertex layout shared by voxel meshing and the GPU mesh uploader.
// This header deliberately has no Vulkan dependency.
struct Vertex {
    glm::vec3 pos{};
    glm::vec3 nrm{ 0.0f, 1.0f, 0.0f };
    glm::vec2 uv{};
    glm::vec4 tangent{ 1.0f, 0.0f, 0.0f, 1.0f };
    glm::vec4 color{ 1.0f };
    std::uint32_t textureTile = 0;
    float voxelAo = 1.0f;
};
