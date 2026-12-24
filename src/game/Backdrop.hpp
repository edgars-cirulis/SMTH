#pragma once

#include "engine/render/RenderScene.hpp"
#include "engine/render/Weather.hpp"
#include "engine/voxel/ChunkManager.hpp"

namespace Game {
class Backdrop {
   public:
    void raise(Engine::Voxel::ChunkManager& world);
    void update(float seconds);
    Engine::Render::RenderScene scene(float aspect, float timeSeconds, float lightningFlash) const;

   private:
    glm::dvec3 centre{ 0.0 };
    float turn = 0.6f;
    float hours = 7.4f;
    Engine::Render::Weather weather{ 7, Engine::WeatherMode::Clear, 0.8f };
};
}
