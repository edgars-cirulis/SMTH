#include "Mixer.hpp"

#include <type_traits>

namespace Engine::Audio {
namespace {
constexpr float kPanWidth = 0.80f;
constexpr float kSilentGain = 0.0004f;
constexpr float kLoopFadeSeconds = 0.35f;
constexpr float kWaterFadeSeconds = 0.06f;
constexpr float kEchoFadeSeconds = 0.40f;
constexpr float kVolumeFadeSeconds = 0.05f;
constexpr float kLimiterRelease = 0.00012f;
constexpr float kWaterHertz = 480.0f;

float follow(std::size_t frames, float seconds) noexcept
{
    return 1.0f - std::exp(-static_cast<float>(frames) / (seconds * kSampleRateF));
}
}

static_assert(std::is_trivially_copyable_v<OneShot> && std::is_trivially_copyable_v<Listener> && std::is_trivially_copyable_v<LoopLevel>);

Mixer::Mixer(std::span<const Clip, kLoopCount> loops)
{
    for (std::size_t i = 0; i < kLoopCount; ++i) {
        loopVoices[i].clip = &loops[i];
        loopVoices[i].wanted.loop = static_cast<Loop>(i);
    }
    for (OnePole& pole : water)
        pole.setCutoff(kWaterHertz);
    for (OnePole& pole : deepWater)
        pole.setCutoff(1.8f * kWaterHertz);
}

bool Mixer::send(const Command& command) noexcept
{
    const std::size_t at = written.load(std::memory_order_relaxed);
    const std::size_t next = (at + 1) % kQueueSize;
    if (next == read.load(std::memory_order_acquire))
        return false;
    queue[at] = command;
    written.store(next, std::memory_order_release);
    return true;
}

void Mixer::receive() noexcept
{
    const std::size_t end = written.load(std::memory_order_acquire);
    std::size_t at = read.load(std::memory_order_relaxed);
    for (; at != end; at = (at + 1) % kQueueSize) {
        if (const auto* sound = std::get_if<OneShot>(&queue[at]))
            start(*sound);
        else if (const auto* moved = std::get_if<Listener>(&queue[at]))
            listener = *moved;
        else if (const auto* level = std::get_if<LoopLevel>(&queue[at]))
            loopVoices[static_cast<std::size_t>(level->loop)].wanted = *level;
    }
    read.store(at, std::memory_order_release);
}

void Mixer::start(const OneShot& sound) noexcept
{
    if (!sound.clip || sound.clip->channels != 1 || sound.clip->frames() < 2)
        return;
    Voice* chosen = nullptr;
    for (Voice& voice : voices) {
        if (!voice.active) {
            chosen = &voice;
            break;
        }
        if (!chosen || voice.left + voice.right < chosen->left + chosen->right)
            chosen = &voice;
    }
    *chosen = Voice{};
    chosen->sound = sound;
    chosen->active = true;
}

Mixer::Heard Mixer::hear(const OneShot& sound) const noexcept
{
    const auto x = static_cast<float>(sound.at.x - listener.at.x);
    const auto y = static_cast<float>(sound.at.y - listener.at.y);
    const auto z = static_cast<float>(sound.at.z - listener.at.z);
    const float distance = std::sqrt(x * x + y * y + z * z);
    const float beyond = std::max(distance - sound.fullVolumeWithin, 0.0f);
    const float gain = sound.gain * sound.fullVolumeWithin / (sound.fullVolumeWithin + beyond);

    const float away = distance / (distance + 0.6f);
    const float scale = distance > 0.001f ? away / distance : 0.0f;
    const float aside = scale * (x * listener.right[0] + y * listener.right[1] + z * listener.right[2]);
    const float ahead = scale * (x * listener.forward[0] + y * listener.forward[1] + z * listener.forward[2]);
    const float angle = 0.125f * kTau * (1.0f + kPanWidth * aside);
    const float behind = std::max(-ahead, 0.0f);
    return { gain * std::numbers::sqrt2_v<float> * std::cos(angle), gain * std::numbers::sqrt2_v<float> * std::sin(angle),
             std::min(sound.cutoffHertz, 19000.0f / (1.0f + beyond / 22.0f) * (1.0f - 0.55f * behind)) };
}

void Mixer::mixVoice(Voice& voice, std::size_t frames) noexcept
{
    const Heard heard = hear(voice.sound);
    if (!voice.started) {
        voice.started = true;
        voice.left = heard.left;
        voice.right = heard.right;
    }
    voice.tone.setCutoff(heard.cutoff);
    const float leftStep = (heard.left - voice.left) / static_cast<float>(frames);
    const float rightStep = (heard.right - voice.right) / static_cast<float>(frames);
    const std::vector<float>& samples = voice.sound.clip->samples;
    const double pitch = static_cast<double>(std::clamp(voice.sound.pitch, 0.25f, 4.0f));
    for (std::size_t i = 0; i < frames; ++i) {
        const auto index = static_cast<std::size_t>(voice.position);
        if (index + 1 >= samples.size()) {
            voice.active = false;
            break;
        }
        const float between = static_cast<float>(voice.position - static_cast<double>(index));
        const float sample = voice.tone.low(samples[index] + (samples[index + 1] - samples[index]) * between);
        voice.position += pitch;
        voice.left += leftStep;
        voice.right += rightStep;
        dry[2 * i] += sample * voice.left;
        dry[2 * i + 1] += sample * voice.right;
        sends[i] += 0.5f * sample * (voice.left + voice.right);
    }
}

void Mixer::mixLoop(LoopVoice& loop, float* target, std::size_t frames) noexcept
{
    const float next = loop.gain + (loop.wanted.gain - loop.gain) * follow(frames, kLoopFadeSeconds);
    if (loop.gain < kSilentGain && next < kSilentGain) {
        loop.gain = next;
        return;
    }
    for (OnePole& pole : loop.tone)
        pole.setCutoff(std::clamp(loop.wanted.cutoffHertz, 40.0f, 20000.0f));
    const std::size_t length = loop.clip->frames();
    const std::vector<float>& samples = loop.clip->samples;
    const double pitch = static_cast<double>(std::clamp(loop.wanted.pitch, 0.25f, 4.0f));
    const float gainStep = (next - loop.gain) / static_cast<float>(frames);
    for (std::size_t i = 0; i < frames; ++i) {
        const auto index = static_cast<std::size_t>(loop.position);
        const std::size_t after = index + 1 == length ? 0 : index + 1;
        const float between = static_cast<float>(loop.position - static_cast<double>(index));
        loop.gain += gainStep;
        for (std::size_t side = 0; side < 2; ++side) {
            const float a = samples[2 * index + side];
            const float b = samples[2 * after + side];
            target[2 * i + side] += loop.gain * loop.tone[side].low(a + (b - a) * between);
        }
        loop.position += pitch;
        if (loop.position >= static_cast<double>(length))
            loop.position -= static_cast<double>(length);
    }
}

void Mixer::mixBlock(float* stereo, std::size_t frames) noexcept
{
    std::fill_n(dry.begin(), 2 * frames, 0.0f);
    std::fill_n(direct.begin(), 2 * frames, 0.0f);
    std::fill_n(sends.begin(), frames, 0.0f);

    for (Voice& voice : voices)
        if (voice.active)
            mixVoice(voice, frames);

    const float wantedEcho = listener.submerged ? 0.0f : listener.echo;
    const float echoStep = (wantedEcho - echoAmount) * follow(frames, kEchoFadeSeconds) / static_cast<float>(frames);
    float heardEcho = 0.0f;
    for (std::size_t i = 0; i < frames; ++i) {
        echoAmount += echoStep;
        sends[i] *= echoAmount;
        heardEcho = std::max(heardEcho, std::abs(sends[i]));
    }
    if (heardEcho > 1.0e-6f || !echo.silent()) {
        echo.setDecay(listener.echoSeconds);
        echo.process(sends.data(), dry.data(), frames);
    }

    for (LoopVoice& loop : loopVoices)
        mixLoop(loop, loop.wanted.loop == Loop::Underwater ? direct.data() : dry.data(), frames);

    const float submersionStep =
        ((listener.submerged ? 1.0f : 0.0f) - submersion) * follow(frames, kWaterFadeSeconds) / static_cast<float>(frames);
    const float volumeStep = (listener.volume - volume) * follow(frames, kVolumeFadeSeconds) / static_cast<float>(frames);
    for (std::size_t i = 0; i < frames; ++i) {
        submersion += submersionStep;
        volume += volumeStep;
        std::array<float, 2> sides;
        for (std::size_t side = 0; side < 2; ++side) {
            const float open = dry[2 * i + side];
            const float muffled = deepWater[side].low(water[side].low(open));
            sides[side] = volume * (open + (muffled - open) * submersion + direct[2 * i + side]);
        }
        const float peak = std::max(std::abs(sides[0]), std::abs(sides[1]));
        limiter += (1.0f - limiter) * kLimiterRelease;
        if (peak * limiter > kHighestPeak)
            limiter = kHighestPeak / peak;
        stereo[2 * i] = sides[0] * limiter;
        stereo[2 * i + 1] = sides[1] * limiter;
    }
}

void Mixer::mix(float* stereo, std::size_t frames) noexcept
{
    receive();
    while (frames > 0) {
        const std::size_t now = std::min(frames, kBlock);
        mixBlock(stereo, now);
        stereo += 2 * now;
        frames -= now;
    }
    int playing = 0;
    for (const Voice& voice : voices)
        playing += voice.active ? 1 : 0;
    voicesPlaying.store(playing, std::memory_order_relaxed);
}
}
