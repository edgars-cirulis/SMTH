#include "AssetManager.hpp"

#include "engine/assets/ObjLoader.hpp"

#include <algorithm>
#include <cctype>
#include <limits>

namespace Engine {

std::string AssetManager::cacheKey(const std::filesystem::path& path)
{
    std::error_code ec;
    auto absolute = std::filesystem::absolute(path, ec);
    if (ec)
        absolute = path;
    auto normalized = absolute.lexically_normal().generic_string();
#ifdef _WIN32
    std::transform(normalized.begin(), normalized.end(), normalized.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
#endif
    return normalized;
}

bool AssetManager::loadMeshFile(const std::filesystem::path& path, MeshAsset& out, std::string& error)
{
    out = {};
    auto ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (ext == ".gltf") {
        GltfSceneData scene;
        if (!loadGltfScene(path.string(), scene, error))
            return false;
        out.vertices = std::move(scene.vertices);
        out.indices = std::move(scene.indices);
        const auto dir = path.parent_path();
        out.materials.reserve(scene.materials.size());
        for (const auto& source : scene.materials) {
            MaterialAsset material;
            material.baseColorFactor = source.baseColorFactor;
            material.metallicFactor = source.metallicFactor;
            material.roughnessFactor = source.roughnessFactor;
            if (!source.baseColorUri.empty())
                material.baseColorTexture = dir / source.baseColorUri;
            if (!source.normalUri.empty())
                material.normalTexture = dir / source.normalUri;
            if (!source.metallicRoughnessUri.empty())
                material.metallicRoughnessTexture = dir / source.metallicRoughnessUri;
            if (!source.occlusionUri.empty())
                material.occlusionTexture = dir / source.occlusionUri;
            if (!source.emissiveUri.empty())
                material.emissiveTexture = dir / source.emissiveUri;
            material.emissiveFactor = source.emissiveFactor;
            material.occlusionStrength = source.occlusionStrength;
            material.normalScale = source.normalScale;
            material.alphaCutoff = source.alphaCutoff;
            material.alphaMode = source.alphaMode;
            material.doubleSided = source.doubleSided;
            out.materials.push_back(std::move(material));
        }
        out.submeshes.reserve(scene.submeshes.size());
        for (const auto& source : scene.submeshes)
            out.submeshes.push_back(SubmeshAsset{ source.firstIndex, source.indexCount, source.materialIndex });
    } else if (ext == ".obj") {
        ObjMeshData mesh;
        if (!loadObj(path.string(), mesh, error))
            return false;
        out.vertices.reserve(mesh.vertices.size());
        for (const auto& v : mesh.vertices) {
            Vertex dst{};
            dst.pos = v.pos;
            dst.nrm = v.nrm;
            dst.uv = v.uv;
            out.vertices.push_back(dst);
        }
        out.indices = std::move(mesh.indices);
        out.materials.push_back(MaterialAsset{});
        out.submeshes.push_back(SubmeshAsset{ 0, static_cast<std::uint32_t>(out.indices.size()), 0 });
    } else {
        error = "Unsupported mesh format: " + path.extension().string() + " (supported: .gltf, .obj)";
        return false;
    }

    if (out.materials.empty())
        out.materials.push_back(MaterialAsset{});
    if (out.submeshes.empty())
        out.submeshes.push_back(SubmeshAsset{ 0, static_cast<std::uint32_t>(out.indices.size()), 0 });
    if (out.vertices.empty() || out.indices.empty()) {
        error = "Mesh contains no renderable geometry: " + path.string();
        return false;
    }
    for (const auto& submesh : out.submeshes) {
        if (submesh.indexCount == 0 || static_cast<std::uint64_t>(submesh.firstIndex) + submesh.indexCount > out.indices.size() ||
            submesh.materialIndex >= out.materials.size()) {
            error = "Invalid submesh range or material index: " + path.string();
            return false;
        }
    }
    for (const auto index : out.indices) {
        if (index >= out.vertices.size()) {
            error = "Mesh index is out of range: " + path.string();
            return false;
        }
    }
    out.boundsMin = out.boundsMax = out.vertices.front().pos;
    for (const auto& vertex : out.vertices) {
        out.boundsMin = glm::min(out.boundsMin, vertex.pos);
        out.boundsMax = glm::max(out.boundsMax, vertex.pos);
    }
    out.sourcePath = cacheKey(path);
    return true;
}

AssetHandle AssetManager::loadMesh(const std::filesystem::path& path, std::string& error)
{
    const auto key = cacheKey(path);
    if (const auto it = meshCache_.find(key); it != meshCache_.end() && getMesh(it->second))
        return it->second;

    MeshAsset asset;
    if (!loadMeshFile(path, asset, error))
        return {};

    std::uint32_t index;
    if (!freeSlots_.empty()) {
        index = freeSlots_.back();
        freeSlots_.pop_back();
    } else {
        if (meshes_.size() >= UINT32_MAX) {
            error = "Asset handle capacity exhausted";
            return {};
        }
        index = static_cast<std::uint32_t>(meshes_.size());
        meshes_.emplace_back();
    }
    auto& slot = meshes_[index];
    slot.asset = std::move(asset);
    slot.occupied = true;
    AssetHandle handle{ index, slot.generation };
    meshCache_[key] = handle;
    return handle;
}

const MeshAsset* AssetManager::getMesh(AssetHandle handle) const noexcept
{
    if (!handle || handle.index >= meshes_.size())
        return nullptr;
    const auto& slot = meshes_[handle.index];
    return slot.occupied && slot.generation == handle.generation ? &slot.asset : nullptr;
}

bool AssetManager::unloadMesh(AssetHandle handle)
{
    if (!handle || handle.index >= meshes_.size())
        return false;
    auto& slot = meshes_[handle.index];
    if (!slot.occupied || slot.generation != handle.generation)
        return false;
    meshCache_.erase(slot.asset.sourcePath);
    slot.asset = {};
    slot.occupied = false;
    if (++slot.generation == 0)
        ++slot.generation;
    freeSlots_.push_back(handle.index);
    return true;
}

void AssetManager::clear()
{
    meshCache_.clear();
    freeSlots_.clear();
    for (std::uint32_t i = 0; i < meshes_.size(); ++i) {
        auto& slot = meshes_[i];
        slot.asset = {};
        slot.occupied = false;
        if (++slot.generation == 0)
            ++slot.generation;
        freeSlots_.push_back(i);
    }
    clearTextureCache();
}

const ImageRGBA8* AssetManager::loadTexture(const std::filesystem::path& path, std::string& error)
{
    const auto key = cacheKey(path);
    if (const auto it = textureCache_.find(key); it != textureCache_.end())
        return &it->second;
    ImageRGBA8 image;
    if (!loadImageRGBA8_WIC(key, image, error))
        return nullptr;
    if (!image.valid()) {
        error = "Image decoder returned invalid RGBA8 data: " + key;
        return nullptr;
    }
    return &textureCache_.emplace(key, std::move(image)).first->second;
}

void AssetManager::clearTextureCache() noexcept
{
    textureCache_.clear();
}

std::size_t AssetManager::meshCount() const noexcept
{
    return static_cast<std::size_t>(std::count_if(meshes_.begin(), meshes_.end(), [](const MeshSlot& slot) { return slot.occupied; }));
}
std::size_t AssetManager::textureCount() const noexcept
{
    return textureCache_.size();
}

}  // namespace Engine
