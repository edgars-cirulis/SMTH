#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/FaceCulling.hpp"
#include "engine/render/Frustum.hpp"
#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "engine/voxel/ChunkVisibility.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <random>
#include <unordered_map>
#include <vector>

using namespace Engine::Voxel;
using Engine::Render::Aabb;

namespace {
constexpr int kRadius = 5;
constexpr float kSize = float(ChunkSize);
constexpr float kFar = float(kRadius * ChunkSize);

int floorDiv(int value, int divisor)
{
    int quotient = value / divisor;
    if ((value % divisor != 0) && ((value < 0) != (divisor < 0)))
        --quotient;
    return quotient;
}

struct Camera {
    glm::vec3 eye;
    glm::vec3 forward;
    float fov = glm::radians(70.0f);
    float aspect = 16.0f / 9.0f;
};

glm::mat4 viewProjection(const Camera& camera)
{
    const glm::mat4 view = glm::lookAt(camera.eye, camera.eye + camera.forward, glm::vec3(0.0f, 1.0f, 0.0f));
    return glm::perspectiveRH_ZO(camera.fov, camera.aspect, 0.1f, kFar) * view;
}

glm::vec3 direction(float yawDegrees, float pitchDegrees)
{
    const float yaw = glm::radians(yawDegrees);
    const float pitch = glm::radians(pitchDegrees);
    return glm::vec3(std::cos(yaw) * std::cos(pitch), std::sin(pitch), std::sin(yaw) * std::cos(pitch));
}

struct Scene {
    ChunkManager manager{ 2 };
    std::unordered_map<Int3, VoxelMeshData, Int3Hash> meshes;
    ChunkVisibilityGraph graph{ kRadius + 4 };
    std::unordered_map<Int3, Aabb, Int3Hash> bounds;

    Scene()
    {
        manager.initializeStarterWorld();
        manager.loadAround({ 0, 4, 0 }, kRadius);
        manager.scheduleDirtyMeshes(std::numeric_limits<std::size_t>::max());
        manager.waitForMeshingIdle();
        for (ChunkMeshBuildResult& result : manager.takeCompletedMeshResults()) {
            assert(result.buildSucceeded);
            graph.set(result.coordinate, result.mesh.visibility);
            if (result.mesh.empty())
                continue;
            Aabb box{ glm::vec3(1.0e9f), glm::vec3(-1.0e9f) };
            const glm::vec3 offset = glm::vec3(float(result.coordinate.x), float(result.coordinate.y), float(result.coordinate.z)) * kSize;
            for (const VoxelVertex& vertex : result.mesh.vertices) {
                const glm::vec3 p{ vertex.position.x, vertex.position.y, vertex.position.z };
                box.min = glm::min(box.min, p + offset);
                box.max = glm::max(box.max, p + offset);
            }
            bounds[result.coordinate] = box;
            meshes[result.coordinate] = std::move(result.mesh);
        }
    }

    int groundY(int x, int z) const
    {
        for (int y = WorldMaxY; y >= WorldMinY; --y) {
            const BlockId id = manager.getBlock(x, y, z);
            if (id != Air && !isWater(id))
                return y;
        }
        return WorldMinY;
    }
    bool opaque(int x, int y, int z) const { return blockDefinition(manager.getBlock(x, y, z)).occludesFaces; }
};

struct Counts {
    std::size_t inFrustum = 0;
    std::size_t reached = 0;
    std::size_t trianglesInFrustum = 0;
    std::size_t trianglesDrawn = 0;
};

Counts checkCamera(Scene& scene, const Camera& camera, std::size_t* raysCast)
{
    const Engine::Render::Frustum frustum(viewProjection(camera));
    const ChunkManager::StreamArea area{ { 0, 4, 0 }, kRadius };
    const Int3 start{ floorDiv(int(std::floor(camera.eye.x)), ChunkSize), floorDiv(int(std::floor(camera.eye.y)), ChunkSize),
                      floorDiv(int(std::floor(camera.eye.z)), ChunkSize) };
    assert(area.contains(start) && start.y >= WorldMinChunkY && start.y <= WorldMaxChunkY);
    scene.graph.search(start, [&](Int3 coord) {
        if (!area.contains(coord))
            return false;
        const glm::vec3 low = glm::vec3(float(coord.x), float(coord.y), float(coord.z)) * kSize;
        return frustum.intersects(low, low + glm::vec3(kSize));
    });

    const glm::vec3 right = glm::normalize(glm::cross(camera.forward, glm::vec3(0.0f, 1.0f, 0.0f)));
    const glm::vec3 up = glm::cross(right, camera.forward);
    const float tanHalf = std::tan(camera.fov * 0.5f);
    constexpr int kColumns = 40;
    constexpr int kRows = 24;
    for (int row = 0; row < kRows; ++row)
        for (int column = 0; column < kColumns; ++column) {
            const float ndcX = (float(column) / float(kColumns - 1) * 2.0f - 1.0f) * 0.97f;
            const float ndcY = (float(row) / float(kRows - 1) * 2.0f - 1.0f) * 0.97f;
            const glm::dvec3 d =
                glm::normalize(glm::dvec3(camera.forward + right * (ndcX * tanHalf * camera.aspect) + up * (ndcY * tanHalf)));
            const glm::dvec3 o = camera.eye;
            int bx = int(std::floor(o.x)), by = int(std::floor(o.y)), bz = int(std::floor(o.z));
            const int sx = d.x > 0 ? 1 : -1, sy = d.y > 0 ? 1 : -1, sz = d.z > 0 ? 1 : -1;
            const auto toNext = [](double position, int block, int step, double dir) {
                if (std::abs(dir) < 1e-12)
                    return 1e30;
                return (step > 0 ? double(block + 1) - position : position - double(block)) / std::abs(dir);
            };
            double tx = toNext(o.x, bx, sx, d.x), ty = toNext(o.y, by, sy, d.y), tz = toNext(o.z, bz, sz, d.z);
            const double dx = std::abs(d.x) < 1e-12 ? 1e30 : 1.0 / std::abs(d.x);
            const double dy = std::abs(d.y) < 1e-12 ? 1e30 : 1.0 / std::abs(d.y);
            const double dz = std::abs(d.z) < 1e-12 ? 1e30 : 1.0 / std::abs(d.z);
            if (raysCast)
                ++*raysCast;
            for (int step = 0; step < 600; ++step) {
                const Int3 chunk{ floorDiv(bx, ChunkSize), floorDiv(by, ChunkSize), floorDiv(bz, ChunkSize) };
                const glm::vec3 blockCenter(float(bx) + 0.5f, float(by) + 0.5f, float(bz) + 0.5f);
                if (glm::dot(blockCenter - camera.eye, camera.forward) > kFar - 2.0f)
                    break;
                if (!area.contains(chunk) || chunk.y < WorldMinChunkY || chunk.y > WorldMaxChunkY)
                    break;
                if (!scene.graph.reached(chunk)) {
                    std::cerr << "chunk (" << chunk.x << ", " << chunk.y << ", " << chunk.z << ") lies on a line of sight from ("
                              << camera.eye.x << ", " << camera.eye.y << ", " << camera.eye.z << ") but was culled\n";
                    assert(false);
                }
                if (scene.opaque(bx, by, bz))
                    break;
                if (tx < ty && tx < tz) {
                    bx += sx;
                    tx += dx;
                } else if (ty < tz) {
                    by += sy;
                    ty += dy;
                } else {
                    bz += sz;
                    tz += dz;
                }
            }
        }

    Counts counts;
    for (const auto& [coord, mesh] : scene.meshes) {
        const Aabb& box = scene.bounds[coord];
        if (!area.contains(coord) || !frustum.intersects(box.min, box.max))
            continue;
        const std::size_t triangles = mesh.indices.size() / 3 + mesh.waterIndices.size() / 3;
        ++counts.inFrustum;
        counts.trianglesInFrustum += triangles;
        if (!scene.graph.reached(coord))
            continue;
        ++counts.reached;
        std::array<Engine::Render::IndexRange, Engine::Render::kMaxIndexRanges> ranges;
        const std::size_t n = Engine::Render::solidRanges(0, mesh.groupStart, Engine::Render::groupsFacing(box, camera.eye), ranges);
        std::size_t drawn = mesh.waterIndices.size();
        for (std::size_t r = 0; r < n; ++r)
            drawn += ranges[r].count;
        counts.trianglesDrawn += drawn / 3;
    }
    return counts;
}

void checkFaceGroups(const Scene& scene)
{
    std::mt19937 random(31337);
    const auto uniform = [&](float low, float high) { return low + (high - low) * float(random() % 100001) / 100000.0f; };
    std::size_t groupsChecked = 0;
    std::size_t groupsLeftOut = 0;
    for (const auto& [coord, mesh] : scene.meshes) {
        const Aabb& box = scene.bounds.at(coord);
        const glm::vec3 offset = glm::vec3(float(coord.x), float(coord.y), float(coord.z)) * kSize;
        for (int trial = 0; trial < 12; ++trial) {
            const glm::vec3 eye = trial < 4   ? glm::mix(box.min, box.max, glm::vec3(uniform(0, 1), uniform(0, 1), uniform(0, 1)))
                                  : trial < 8 ? box.min + glm::vec3(uniform(-40, 56), uniform(-40, 56), uniform(-40, 56))
                                              : glm::vec3(uniform(-300, 300), uniform(-100, 300), uniform(-300, 300));
            glm::vec3 sun = glm::normalize(glm::vec3(uniform(-1, 1), uniform(-1, 1), uniform(-1, 1)));
            if (trial % 5 == 0)
                sun.x = 0.0f;
            const std::uint8_t seen = Engine::Render::groupsFacing(box, eye);
            const std::uint8_t lit = Engine::Render::groupsLitBy(sun);
            for (int group = 0; group < kChunkFaces; ++group) {
                const int axis = group / 2;
                const float sign = group % 2 == 1 ? 1.0f : -1.0f;
                glm::vec3 normal(0.0f);
                normal[axis] = sign;
                ++groupsChecked;
                const bool seenOut = (seen & (1u << group)) == 0;
                const bool litOut = (lit & (1u << group)) == 0;
                if (litOut)
                    assert(glm::dot(normal, sun) <= 1.0e-4f);
                if (seenOut)
                    ++groupsLeftOut;
                if (!seenOut && !litOut)
                    continue;
                for (std::uint32_t i = mesh.groupStart[static_cast<std::size_t>(group)];
                     i < mesh.groupStart[static_cast<std::size_t>(group) + 1]; ++i) {
                    const VoxelVertex& vertex = mesh.vertices[mesh.indices[i]];
                    const glm::vec3 position = glm::vec3(vertex.position.x, vertex.position.y, vertex.position.z) + offset;
                    if (seenOut)
                        assert(glm::dot(normal, eye - position) <= 1.0e-3f);
                }
            }
            std::array<Engine::Render::IndexRange, Engine::Render::kMaxIndexRanges> ranges;
            const std::uint8_t groups = static_cast<std::uint8_t>(random() & 0xFF);
            const std::size_t count = Engine::Render::solidRanges(7, mesh.groupStart, groups, ranges);
            std::size_t expected = 0;
            for (int group = 0; group < kFaceGroups; ++group)
                if (groups & (1u << group))
                    expected += mesh.groupStart[static_cast<std::size_t>(group) + 1] - mesh.groupStart[static_cast<std::size_t>(group)];
            std::size_t got = 0;
            for (std::size_t r = 0; r < count; ++r) {
                got += ranges[r].count;
                assert(ranges[r].first >= 7 && ranges[r].first + ranges[r].count <= 7 + mesh.indices.size());
                if (r > 0)
                    assert(ranges[r].first > ranges[r - 1].first + ranges[r - 1].count);
            }
            assert(got == expected);
        }
    }
    assert(groupsLeftOut > groupsChecked / 4);
    std::cout << "face groups: " << groupsChecked << " checked, " << groupsLeftOut << " left out, none of them facing the eye\n";
}
}

int main()
{
    Scene scene;
    assert(scene.meshes.size() > 200);
    checkFaceGroups(scene);

    std::mt19937 random(2025);
    const auto uniform = [&](float low, float high) { return low + (high - low) * float(random() % 100001) / 100000.0f; };
    std::size_t rays = 0;

    const auto report = [](const char* name, const Counts& total, int poses) {
        const double chunks = total.inFrustum ? 100.0 * double(total.inFrustum - total.reached) / double(total.inFrustum) : 0.0;
        const double triangles =
            total.trianglesInFrustum ? 100.0 * (1.0 - double(total.trianglesDrawn) / double(total.trianglesInFrustum)) : 0.0;
        std::cout << name << " (" << poses << " views): " << total.inFrustum << " meshes in the frustum, " << chunks
                  << "% hidden behind terrain; triangles drawn " << total.trianglesDrawn << " of " << total.trianglesInFrustum << " ("
                  << triangles << "% fewer)\n";
        return chunks;
    };

    Counts surface;
    int surfaceViews = 0;
    for (int i = 0; i < 24; ++i) {
        const int x = int(random() % 60) - 30;
        const int z = int(random() % 60) - 30;
        const int ground = scene.groundY(x, z);
        const bool high = i % 3 == 2;
        const Camera camera{ glm::vec3(float(x) + 0.5f, float(ground) + (high ? 30.0f : 2.6f), float(z) + 0.5f),
                             direction(float(i) * 41.0f, high ? -25.0f : uniform(-20, 20)) };
        const Counts counts = checkCamera(scene, camera, &rays);
        surface.inFrustum += counts.inFrustum;
        surface.reached += counts.reached;
        surface.trianglesInFrustum += counts.trianglesInFrustum;
        surface.trianglesDrawn += counts.trianglesDrawn;
        ++surfaceViews;
    }
    report("ground and sky", surface, surfaceViews);

    Counts underground;
    int undergroundViews = 0;
    for (int attempts = 0; attempts < 4000 && undergroundViews < 40; ++attempts) {
        const int x = int(random() % 120) - 60;
        const int z = int(random() % 120) - 60;
        const int ground = scene.groundY(x, z);
        const int y = WorldMinY + 4 + int(random() % std::max(1, ground - 14 - WorldMinY - 4));
        if (y + 1 >= ground - 8 || scene.opaque(x, y, z) || scene.opaque(x, y + 1, z))
            continue;
        const Camera camera{ glm::vec3(float(x) + 0.5f, float(y) + 1.6f, float(z) + 0.5f), direction(uniform(0, 360), uniform(-40, 40)) };
        const Counts counts = checkCamera(scene, camera, &rays);
        underground.inFrustum += counts.inFrustum;
        underground.reached += counts.reached;
        underground.trianglesInFrustum += counts.trianglesInFrustum;
        underground.trianglesDrawn += counts.trianglesDrawn;
        ++undergroundViews;
    }
    assert(undergroundViews >= 20);
    const double hiddenUnderground = report("caves", underground, undergroundViews);
    std::cout << "rays cast: " << rays << "\n";
    assert(hiddenUnderground > 30.0);
    std::cout << "terrain_culling_smoke ok\n";
    return 0;
}
