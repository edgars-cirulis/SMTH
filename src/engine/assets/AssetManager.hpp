#pragma once

#include "AssetTypes.hpp"
#include "engine/assets/GltfLoader.hpp"
#include "engine/assets/ImageLoaderWIC.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace Engine {

struct AssetHandle {
    std::uint32_t index = UINT32_MAX;
    std::uint32_t generation = 0;
    [[nodiscard]] explicit operator bool() const noexcept { return index != UINT32_MAX; }
    friend bool operator==(AssetHandle, AssetHandle) = default;
};

struct MaterialAsset {
    glm::vec4 baseColorFactor{ 1.0f };
    float metallicFactor = 1.0f;
    float roughnessFactor = 1.0f;
    std::filesystem::path baseColorTexture;
    std::filesystem::path normalTexture;
    std::filesystem::path metallicRoughnessTexture;
    std::filesystem::path occlusionTexture;
    std::filesystem::path emissiveTexture;
    glm::vec3 emissiveFactor{ 0.0f };
    float occlusionStrength = 1.0f;
    float normalScale = 1.0f;
    float alphaCutoff = 0.5f;
    std::uint32_t alphaMode = 0;
    bool doubleSided = false;
};

struct SubmeshAsset {
    std::uint32_t firstIndex = 0;
    std::uint32_t indexCount = 0;
    std::uint32_t materialIndex = 0;
};

struct MeshAsset {
    std::string sourcePath;
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<MaterialAsset> materials;
    std::vector<SubmeshAsset> submeshes;
    glm::vec3 boundsMin{ 0.0f };
    glm::vec3 boundsMax{ 0.0f };
};

class AssetManager {
   public:
    // Repeated loads of the same normalized path return the same live handle.
    [[nodiscard]] AssetHandle loadMesh(const std::filesystem::path& path, std::string& error);
    [[nodiscard]] const MeshAsset* getMesh(AssetHandle handle) const noexcept;
    [[nodiscard]] bool unloadMesh(AssetHandle handle);
    void clear();

    // Decoded RGBA8 images are cached by normalized absolute path.
    [[nodiscard]] const ImageRGBA8* loadTexture(const std::filesystem::path& path, std::string& error);
    void clearTextureCache() noexcept;

    [[nodiscard]] std::size_t meshCount() const noexcept;
    [[nodiscard]] std::size_t textureCount() const noexcept;

   private:
    struct MeshSlot {
        std::uint32_t generation = 1;
        bool occupied = false;
        MeshAsset asset;
    };
    static std::string cacheKey(const std::filesystem::path& path);
    static bool loadMeshFile(const std::filesystem::path& path, MeshAsset& out, std::string& error);

    std::vector<MeshSlot> meshes_;
    std::vector<std::uint32_t> freeSlots_;
    std::unordered_map<std::string, AssetHandle> meshCache_;
    std::unordered_map<std::string, ImageRGBA8> textureCache_;
};

}  // namespace Engine
