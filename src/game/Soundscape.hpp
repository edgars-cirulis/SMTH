#pragma once

#include "Player.hpp"
#include "RoomSense.hpp"
#include "Stride.hpp"
#include "engine/audio/Mixer.hpp"
#include "engine/audio/SoundBank.hpp"
#include "engine/render/Weather.hpp"
#include "engine/voxel/ChunkManager.hpp"

#include <array>
#include <span>
#include <vector>

namespace Game {
struct SoundLevels {
    float all = 0.7f;
    float weather = 0.8f;
};

struct Hearing {
    Pose ears;
    glm::dvec3 feet{ 0.0 };
    bool submerged = false;
    bool sneaking = false;
};

class Soundscape {
   public:
    Soundscape(const Engine::Audio::SoundBank& bank, Engine::Audio::Mixer& mixer, SoundLevels levels);

    void setMuted(bool silent) noexcept { muted = silent; }

    void blocksChanged(std::span<const Engine::Voxel::BlockChange> changes);
    void blocksLanded(std::span<const Engine::Voxel::BlockChange> landings);
    void moved(std::span<const MovementEvent> events,
               const Hearing& hearing,
               const Engine::Render::WeatherState& weather,
               Engine::Voxel::ChunkManager& world);
    void update(float seconds, const Hearing& hearing, const Engine::Render::WeatherState& weather, Engine::Voxel::ChunkManager& world);

    const Room& room() const noexcept { return around; }

   private:
    struct Thunderclap {
        float delay = 0.0f;
        Engine::Audio::OneShot sound;
    };

    float random() noexcept;
    void play(std::span<const Engine::Audio::Clip> clips, const glm::dvec3& at, float gain, float pitch = 1.0f);
    void playGroundStep(const MovementEvent& event,
                        const Hearing& hearing,
                        const Engine::Render::WeatherState& weather,
                        Engine::Voxel::ChunkManager& world);
    void listenForThunder(float seconds, const Hearing& hearing, const Engine::Render::WeatherState& weather);
    void setWeatherLoops(const Hearing& hearing, const Engine::Render::WeatherState& weather);

    const Engine::Audio::SoundBank& bank;
    Engine::Audio::Mixer& mixer;
    SoundLevels levels;
    bool muted = false;
    glm::dvec3 ears{ 0.0 };
    Room around;
    Room sensed;
    float sinceSensed = 1.0e9f;
    std::array<std::uint32_t, Engine::Render::kStrikeSlots> heardStrikes{};
    std::vector<Thunderclap> thunder;
    const Engine::Audio::Clip* lastClip = nullptr;
    std::uint32_t state = 0x2545f491u;
};

Engine::Voxel::BlockId groundUnder(Engine::Voxel::BlockView& blocks, const glm::dvec3& feet);
}
