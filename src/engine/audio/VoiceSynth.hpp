#pragma once

#include "SoundSynth.hpp"

namespace Engine::Audio {
enum class Speaker : std::uint8_t { Cow, Pig, Sheep, Chicken, Deer, Wolf, Zombie, Skeleton, Spider, Warden, Person };
inline constexpr std::size_t kSpeakerCount = static_cast<std::size_t>(Speaker::Person) + 1;

enum class Mood : std::uint8_t { Idle, Hurt, Death, Attack };
inline constexpr std::size_t kMoodCount = static_cast<std::size_t>(Mood::Attack) + 1;

Clip makeVoice(Speaker speaker, Mood mood, std::uint32_t seed);

Clip makeBite(std::uint32_t seed);
Clip makePickup(std::uint32_t seed);
Clip makeSparkle(std::uint32_t seed);
Clip makeFanfare(bool grand, std::uint32_t seed);
Clip makeBowShot(std::uint32_t seed);
Clip makeArrowHit(std::uint32_t seed);
Clip makeToolBreak(std::uint32_t seed);
Clip makeSlam(std::uint32_t seed);
Clip makeWarp(std::uint32_t seed);
Clip makeTick(std::uint32_t seed);
Clip makePunch(std::uint32_t seed);
Clip makeSwish(std::uint32_t seed);
Clip makeClang(std::uint32_t seed);
Clip makeParry(std::uint32_t seed);
Clip makeBolt(std::uint32_t seed);
Clip makeRiftHum(std::uint32_t seed);
Clip makeChime(std::uint32_t seed);
}
