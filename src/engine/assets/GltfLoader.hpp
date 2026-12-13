
#pragma once
#include "AssetTypes.hpp"

#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <vector>

struct GltfMaterialData {
    glm::vec4 baseColorFactor{ 1.0f };
    float metallicFactor = 1.0f;
    float roughnessFactor = 1.0f;

    std::string baseColorUri;
    std::string normalUri;
    std::string metallicRoughnessUri;
    std::string occlusionUri;
    std::string emissiveUri;
    glm::vec3 emissiveFactor{ 0.0f };
    float occlusionStrength = 1.0f;
    float normalScale = 1.0f;
    float alphaCutoff = 0.5f;
    // glTF alphaMode: 0=OPAQUE, 1=MASK, 2=BLEND.
    uint32_t alphaMode = 0;
    bool doubleSided = false;
};

struct GltfSubmeshData {
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    uint32_t materialIndex = 0;
};

struct GltfSceneData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<GltfMaterialData> materials;
    std::vector<GltfSubmeshData> submeshes;
};

bool loadGltfScene(const std::string& path, GltfSceneData& out, std::string& err);
