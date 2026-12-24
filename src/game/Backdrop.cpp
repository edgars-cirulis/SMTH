#include "Backdrop.hpp"

#include "Player.hpp"
#include "engine/render/Atmosphere.hpp"
#include "engine/voxel/WorldGenerator.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Game {
namespace {
constexpr float kTurnSpeed = 0.022f;
constexpr float kFieldOfView = 62.0f;
constexpr float kHoursPerSecond = 0.006f;
constexpr double kAboveGround = 17.0;
}

void Backdrop::raise(Engine::Voxel::ChunkManager& world)
{
    world.closeWorld();
    const Engine::Voxel::StarterWorldStats start = world.initializeStarterWorld(Engine::Voxel::kDefaultWorldSeed);
    int highest = start.spawnGroundY;
    for (int z = -48; z <= 48; z += 12)
        for (int x = -48; x <= 48; x += 12)
            highest = std::max(highest, Engine::Voxel::sampleSurface(world.overworldConfig(), start.spawnX + x, start.spawnZ + z).height);
    centre = { start.spawnX + 0.5, highest + kAboveGround, start.spawnZ + 0.5 };
    hours = 7.4f;
}

void Backdrop::update(float seconds)
{
    turn = std::remainder(turn + seconds * kTurnSpeed, 2.0f * std::numbers::pi_v<float>);
    hours = std::fmod(hours + seconds * kHoursPerSecond, Engine::Render::kHoursPerDay);
    weather.update(seconds, 0.1f, 0.0f, { centre.x, centre.y, centre.z });
}

Engine::Render::RenderScene Backdrop::scene(float aspect, float timeSeconds, float lightningFlash) const
{
    using namespace Engine::Voxel;
    const Pose pose{ centre, turn, -0.13f };
    Engine::Render::RenderScene scene;
    scene.originChunk = { floorDiv(static_cast<int>(std::floor(centre.x)), ChunkSize), 0,
                          floorDiv(static_cast<int>(std::floor(centre.z)), ChunkSize) };
    const glm::dvec3 origin = glm::dvec3(scene.originChunk.x, 0, scene.originChunk.z) * static_cast<double>(ChunkSize);
    scene.camera = { .view = pose.viewMatrix(origin),
                     .proj = projectionMatrix(aspect, kFieldOfView),
                     .position = glm::vec3(centre - origin),
                     .forward = pose.forward(),
                     .right = pose.right(),
                     .up = pose.up(),
                     .fovRadians = glm::radians(kFieldOfView),
                     .aspect = aspect,
                     .nearPlane = kNearPlane,
                     .farPlane = kFarPlane };
    Engine::Render::SkyState sky = Engine::Render::skyAtHour(hours);
    Engine::Render::applyHaze(sky, 0.1f, 0.1f);
    Engine::Render::applyWeather(sky, weather.state().overcast, 0.0f);
    Engine::Render::applyLightning(sky, weather.state().flash * lightningFlash);
    scene.weather = weather.state();
    scene.sun = sky.light;
    scene.atmosphere = sky.atmosphere;
    scene.exposure = 0.88f;
    scene.timeSeconds = timeSeconds;
    return scene;
}
}
