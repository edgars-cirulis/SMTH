#include "SoundBank.hpp"

#include "Thunder.hpp"

namespace Engine::Audio {
namespace {
Clip makeCue(Cue cue, std::uint32_t seed)
{
    switch (cue) {
        case Cue::DoorOpen:
            return makeDoorOpen(seed);
        case Cue::DoorClose:
            return makeDoorClose(seed);
        case Cue::SplashSmall:
            return makeSplash(0.2f, seed);
        case Cue::SplashBig:
            return makeSplash(1.0f, seed);
        case Cue::SwimStroke:
            return makeSwimStroke(seed);
        case Cue::ThunderCrack:
            return makeThunderCrack(seed);
        case Cue::ThunderRoll:
            return makeThunderRoll(seed);
        case Cue::ThunderRumble:
            return makeThunderRumble(seed);
        case Cue::Bite:
            return makeBite(seed);
        case Cue::Pickup:
            return makePickup(seed);
        case Cue::Sparkle:
            return makeSparkle(seed);
        case Cue::LevelUp:
            return makeFanfare(false, seed);
        case Cue::GoalReached:
            return makeFanfare(true, seed);
        case Cue::BowShot:
            return makeBowShot(seed);
        case Cue::ArrowHit:
            return makeArrowHit(seed);
        case Cue::ToolBreak:
            return makeToolBreak(seed);
        case Cue::Slam:
            return makeSlam(seed);
        case Cue::Warp:
            return makeWarp(seed);
        case Cue::Tick:
            return makeTick(seed);
        case Cue::Punch:
            return makePunch(seed);
        case Cue::Swish:
            return makeSwish(seed);
        case Cue::Clang:
            return makeClang(seed);
        case Cue::Parry:
            return makeParry(seed);
        case Cue::Bolt:
            return makeBolt(seed);
        case Cue::RiftHum:
            return makeRiftHum(seed);
        case Cue::Chime:
            return makeChime(seed);
    }
    return {};
}

template <std::size_t Count, typename Make>
void fill(std::array<Clip, Count>& clips, const Make& make)
{
    for (std::size_t i = 0; i < Count; ++i)
        clips[i] = make(static_cast<std::uint32_t>(i + 1));
}
}

SoundBank::SoundBank()
{
    for (std::size_t i = 0; i < kSoundMaterialCount; ++i) {
        const auto material = static_cast<SoundMaterial>(i);
        fill(table[i].steps, [material](std::uint32_t seed) { return makeStep(material, seed); });
        fill(table[i].places, [material](std::uint32_t seed) { return makePlace(material, seed); });
        fill(table[i].breaks, [material](std::uint32_t seed) { return makeBreak(material, seed); });
    }
    for (std::size_t i = 0; i < kCueCount; ++i)
        fill(cues[i], [cue = static_cast<Cue>(i)](std::uint32_t seed) { return makeCue(cue, seed); });
    for (std::size_t speaker = 0; speaker < kSpeakerCount; ++speaker)
        for (std::size_t mood = 0; mood < kMoodCount; ++mood)
            fill(voices[speaker][mood],
                 [speaker, mood](std::uint32_t seed) { return makeVoice(static_cast<Speaker>(speaker), static_cast<Mood>(mood), seed); });
    loopClips = { makeRainLoop(1), makeRoofRainLoop(1), makeWindLoop(1), makeUnderwaterLoop(1) };
}

std::size_t SoundBank::sampleCount() const noexcept
{
    std::size_t total = 0;
    const auto add = [&total](std::span<const Clip> clips) {
        for (const Clip& clip : clips)
            total += clip.samples.size();
    };
    for (const MaterialClips& clips : table) {
        add(clips.steps);
        add(clips.places);
        add(clips.breaks);
    }
    for (const auto& clips : cues)
        add(clips);
    for (const auto& moods : voices)
        for (const auto& clips : moods)
            add(clips);
    add(loopClips);
    return total;
}
}
