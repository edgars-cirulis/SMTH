#pragma once

#include "SoundSynth.hpp"
#include "VoiceSynth.hpp"

#include <array>
#include <span>
#include <vector>

namespace Engine::Audio {
enum class Cue : std::uint8_t {
    DoorOpen,
    DoorClose,
    SplashSmall,
    SplashBig,
    SwimStroke,
    ThunderCrack,
    ThunderRoll,
    ThunderRumble,
    Bite,
    Pickup,
    Sparkle,
    LevelUp,
    GoalReached,
    BowShot,
    ArrowHit,
    ToolBreak,
    Slam,
    Warp,
    Tick,
    Punch,
    Swish,
    Clang,
    Parry,
    Bolt,
    RiftHum,
    Chime,
};
inline constexpr std::size_t kCueCount = static_cast<std::size_t>(Cue::Chime) + 1;

enum class Loop : std::uint8_t {
    Rain,
    RoofRain,
    Wind,
    Underwater,
};
inline constexpr std::size_t kLoopCount = static_cast<std::size_t>(Loop::Underwater) + 1;

class SoundBank {
   public:
    static constexpr std::size_t kStepVariants = 6;
    static constexpr std::size_t kPlaceVariants = 3;
    static constexpr std::size_t kBreakVariants = 3;
    static constexpr std::size_t kCueVariants = 2;

    SoundBank();

    std::span<const Clip> steps(SoundMaterial material) const noexcept { return table[static_cast<std::size_t>(material)].steps; }
    std::span<const Clip> places(SoundMaterial material) const noexcept { return table[static_cast<std::size_t>(material)].places; }
    std::span<const Clip> breaks(SoundMaterial material) const noexcept { return table[static_cast<std::size_t>(material)].breaks; }
    std::span<const Clip> cue(Cue which) const noexcept { return cues[static_cast<std::size_t>(which)]; }
    std::span<const Clip> voice(Speaker speaker, Mood mood) const noexcept
    {
        return voices[static_cast<std::size_t>(speaker)][static_cast<std::size_t>(mood)];
    }
    std::span<const Clip, kLoopCount> loops() const noexcept { return loopClips; }

    std::size_t sampleCount() const noexcept;

   private:
    struct MaterialClips {
        std::array<Clip, kStepVariants> steps;
        std::array<Clip, kPlaceVariants> places;
        std::array<Clip, kBreakVariants> breaks;
    };

    std::array<MaterialClips, kSoundMaterialCount> table;
    std::array<std::array<Clip, kCueVariants>, kCueCount> cues;
    std::array<std::array<std::array<Clip, kCueVariants>, kMoodCount>, kSpeakerCount> voices;
    std::array<Clip, kLoopCount> loopClips;
};
}
