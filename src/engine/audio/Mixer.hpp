#pragma once

#include "Echo.hpp"
#include "SoundBank.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>

namespace Engine::Audio {
struct Place {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

struct OneShot {
    const Clip* clip = nullptr;
    Place at;
    float gain = 1.0f;
    float pitch = 1.0f;
    float fullVolumeWithin = 2.5f;
    float cutoffHertz = 20000.0f;
};

struct Listener {
    Place at;
    std::array<float, 3> forward{ 0.0f, 0.0f, -1.0f };
    std::array<float, 3> right{ 1.0f, 0.0f, 0.0f };
    float echo = 0.0f;
    float echoSeconds = 0.5f;
    bool submerged = false;
    float volume = 1.0f;
};

struct LoopLevel {
    Loop loop = Loop::Rain;
    float gain = 0.0f;
    float cutoffHertz = 20000.0f;
    float pitch = 1.0f;
};

class Mixer {
   public:
    static constexpr std::size_t kVoices = 40;
    static constexpr std::size_t kQueueSize = 1024;
    static constexpr float kHighestPeak = 0.95f;

    explicit Mixer(std::span<const Clip, kLoopCount> loops);

    bool play(const OneShot& sound) noexcept { return send(sound); }
    bool listen(const Listener& heardFrom) noexcept { return send(heardFrom); }
    bool setLoop(const LoopLevel& wanted) noexcept { return send(wanted); }

    void mix(float* stereo, std::size_t frames) noexcept;

    int activeVoices() const noexcept { return voicesPlaying.load(std::memory_order_relaxed); }

   private:
    using Command = std::variant<OneShot, Listener, LoopLevel>;
    static constexpr std::size_t kBlock = 256;

    struct Voice {
        OneShot sound;
        double position = 0.0;
        float left = 0.0f;
        float right = 0.0f;
        OnePole tone;
        bool active = false;
        bool started = false;
    };

    struct LoopVoice {
        const Clip* clip = nullptr;
        LoopLevel wanted;
        double position = 0.0;
        float gain = 0.0f;
        std::array<OnePole, 2> tone;
    };

    struct Heard {
        float left = 0.0f;
        float right = 0.0f;
        float cutoff = 20000.0f;
    };

    bool send(const Command& command) noexcept;
    void receive() noexcept;
    void start(const OneShot& sound) noexcept;
    Heard hear(const OneShot& sound) const noexcept;
    void mixVoice(Voice& voice, std::size_t frames) noexcept;
    void mixLoop(LoopVoice& loop, float* target, std::size_t frames) noexcept;
    void mixBlock(float* stereo, std::size_t frames) noexcept;

    std::array<Command, kQueueSize> queue;
    std::atomic<std::size_t> written{ 0 };
    std::atomic<std::size_t> read{ 0 };
    std::atomic<int> voicesPlaying{ 0 };

    std::array<Voice, kVoices> voices;
    std::array<LoopVoice, kLoopCount> loopVoices;
    Listener listener;
    Echo echo;
    float echoAmount = 0.0f;
    float submersion = 0.0f;
    float volume = 0.0f;
    float limiter = 1.0f;
    std::array<OnePole, 2> water;
    std::array<OnePole, 2> deepWater;

    std::array<float, 2 * kBlock> dry{};
    std::array<float, 2 * kBlock> direct{};
    std::array<float, kBlock> sends{};
};
}
