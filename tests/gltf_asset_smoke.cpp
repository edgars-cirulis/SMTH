#include "engine/assets/GltfLoader.hpp"

#include <cstdint>
#include <iostream>
#include <string>

int main()
{
    GltfSceneData scene;
    std::string error;
    if (!loadGltfScene("assets/Sponza.gltf", scene, error)) {
        std::cerr << "Sponza glTF load failed: " << error << '\n';
        return 1;
    }
    if (scene.vertices.empty() || scene.indices.empty() || scene.submeshes.empty() || scene.materials.empty()) {
        std::cerr << "Sponza scene is missing geometry, submeshes, or materials\n";
        return 2;
    }
    for (const auto& submesh : scene.submeshes) {
        const std::uint64_t end = static_cast<std::uint64_t>(submesh.firstIndex) + submesh.indexCount;
        if (submesh.indexCount == 0 || end > scene.indices.size() || submesh.materialIndex >= scene.materials.size()) {
            std::cerr << "Invalid submesh range or material reference\n";
            return 3;
        }
    }
    for (const auto index : scene.indices) {
        if (index >= scene.vertices.size()) {
            std::cerr << "Index references a vertex outside the vertex array\n";
            return 4;
        }
    }
    std::cout << "Sponza: " << scene.vertices.size() << " vertices, " << scene.indices.size() << " indices, "
              << scene.submeshes.size() << " submeshes, " << scene.materials.size() << " materials\n";
    return 0;
}
