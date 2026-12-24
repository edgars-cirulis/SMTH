#pragma once

#include "Soundscape.hpp"
#include "engine/audio/AudioDevice.hpp"

#include <future>
#include <memory>

namespace Game {
class GameAudio {
   public:
    explicit GameAudio(SoundLevels levels);
    ~GameAudio();

    Soundscape* scene();

    void toggleMuted();
    bool isMuted() const noexcept { return muted; }
    bool available() const noexcept { return playback != nullptr; }

   private:
    struct Playback {
        explicit Playback(SoundLevels levels) : scene(bank, mixer, levels) {}

        Engine::Audio::SoundBank bank;
        Engine::Audio::Mixer mixer{ bank.loops() };
        Soundscape scene;
        Engine::Audio::AudioDevice device{ mixer };
    };

    std::future<std::unique_ptr<Playback>> preparing;
    std::unique_ptr<Playback> playback;
    bool muted = false;
};
}
