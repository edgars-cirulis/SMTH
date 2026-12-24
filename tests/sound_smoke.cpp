#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/audio/Dsp.hpp"
#include "engine/audio/Impact.hpp"
#include "engine/audio/Mixer.hpp"
#include "engine/audio/SoundBank.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

using namespace Engine::Audio;

namespace {
float peakOf(const std::vector<float>& samples)
{
    float peak = 0.0f;
    for (const float sample : samples) {
        assert(std::isfinite(sample));
        peak = std::max(peak, std::abs(sample));
    }
    return peak;
}

double powerOf(const std::vector<float>& stereo, std::size_t side)
{
    double sum = 0.0;
    for (std::size_t i = side; i < stereo.size(); i += 2)
        sum += static_cast<double>(stereo[i]) * static_cast<double>(stereo[i]);
    return sum / static_cast<double>(stereo.size() / 2);
}

double brightness(const std::vector<float>& samples, std::size_t stride = 1)
{
    double change = 0.0;
    double level = 0.0;
    for (std::size_t i = stride; i < samples.size(); i += stride) {
        const double step = static_cast<double>(samples[i] - samples[i - stride]);
        change += step * step;
        level += static_cast<double>(samples[i]) * static_cast<double>(samples[i]);
    }
    return std::sqrt(change / std::max(level, 1.0e-12));
}

double buzzOf(const std::vector<float>& samples)
{
    constexpr std::size_t kStep = 8;
    std::vector<double> slow;
    double low = 0.0;
    for (std::size_t i = 0; i + kStep < samples.size() && i < samplesIn(3.0f); i += kStep) {
        double sum = 0.0;
        for (std::size_t k = 0; k < kStep; ++k)
            sum += static_cast<double>(samples[i + k]);
        low += 0.06 * (sum - low);
        slow.push_back(sum - low);
    }
    double level = 1.0e-12;
    for (const double sample : slow)
        level += sample * sample;
    double strongest = 0.0;
    for (std::size_t lag = samplesIn(0.006f) / kStep; lag < samplesIn(0.040f) / kStep; ++lag) {
        double shared = 0.0;
        for (std::size_t i = lag; i < slow.size(); ++i)
            shared += slow[i] * slow[i - lag];
        strongest = std::max(strongest, shared / level);
    }
    return strongest;
}

std::vector<float> render(Mixer& mixer, float seconds)
{
    std::vector<float> out(2 * samplesIn(seconds));
    for (std::size_t frame = 0; frame < out.size() / 2; frame += 480)
        mixer.mix(out.data() + 2 * frame, std::min<std::size_t>(480, out.size() / 2 - frame));
    peakOf(out);
    return out;
}

void checkClip(const Clip& clip, float shortest, float longest)
{
    const float seconds = static_cast<float>(clip.frames()) / kSampleRateF;
    assert(clip.channels == 1 && seconds > shortest && seconds < longest);
    const float peak = peakOf(clip.samples);
    assert(peak > 0.10f && peak <= 0.93f);
    assert(std::abs(clip.samples.front()) < 0.02f && std::abs(clip.samples.back()) < 0.01f);
}

void testClips(const SoundBank& bank)
{
    for (std::size_t i = 0; i < kSoundMaterialCount; ++i) {
        const auto material = static_cast<SoundMaterial>(i);
        for (const Clip& clip : bank.steps(material))
            checkClip(clip, 0.06f, 0.95f);
        for (const Clip& clip : bank.places(material))
            checkClip(clip, 0.06f, 1.25f);
        for (const Clip& clip : bank.breaks(material))
            checkClip(clip, 0.12f, 1.85f);
        assert(bank.steps(material)[0].samples != bank.steps(material)[1].samples);
        assert(loudness(bank.breaks(material)[0].samples) > 1.6f * loudness(bank.steps(material)[0].samples));
        assert(makeStep(material, 3).samples == bank.steps(material)[2].samples);
    }
    for (std::size_t i = 0; i < kCueCount; ++i)
        for (const Clip& clip : bank.cue(static_cast<Cue>(i)))
            checkClip(clip, i < static_cast<std::size_t>(Cue::Bite) ? 0.2f : 0.05f, 14.0f);
    for (std::size_t speaker = 0; speaker < kSpeakerCount; ++speaker) {
        for (std::size_t mood = 0; mood < kMoodCount; ++mood) {
            const std::span<const Clip> voices = bank.voice(static_cast<Speaker>(speaker), static_cast<Mood>(mood));
            for (const Clip& clip : voices)
                checkClip(clip, 0.12f, 3.0f);
            assert(voices[0].samples != voices[1].samples);
        }
    }
    const auto voiceBrightness = [&](Speaker speaker) { return brightness(bank.voice(speaker, Mood::Idle)[0].samples); };
    assert(voiceBrightness(Speaker::Chicken) > voiceBrightness(Speaker::Cow));
    assert(voiceBrightness(Speaker::Spider) > voiceBrightness(Speaker::Zombie));
    assert(voiceBrightness(Speaker::Zombie) > voiceBrightness(Speaker::Warden));

    const auto stepBrightness = [&](SoundMaterial material) { return brightness(bank.steps(material)[0].samples); };
    assert(stepBrightness(SoundMaterial::Leaves) > stepBrightness(SoundMaterial::Soil));
    assert(stepBrightness(SoundMaterial::Glass) > stepBrightness(SoundMaterial::Wood));
    assert(stepBrightness(SoundMaterial::Sand) > stepBrightness(SoundMaterial::Cloth));
    for (std::size_t i = 0; i < SoundBank::kCueVariants; ++i) {
        const auto thunder = [&](Cue cue) { return brightness(bank.cue(cue)[i].samples); };
        assert(thunder(Cue::ThunderCrack) > 2.0 * thunder(Cue::ThunderRoll) && thunder(Cue::ThunderRoll) > thunder(Cue::ThunderRumble));
        for (const Cue cue : { Cue::ThunderCrack, Cue::ThunderRoll, Cue::ThunderRumble })
            assert(buzzOf(bank.cue(cue)[i].samples) < 0.30);
        assert(bank.cue(Cue::ThunderRoll)[i].frames() > samplesIn(5.0f) && bank.cue(Cue::ThunderRumble)[i].frames() > samplesIn(5.0f));
    }
}

void testLoops(const SoundBank& bank)
{
    for (const Clip& loop : bank.loops()) {
        assert(loop.channels == 2 && loop.frames() > samplesIn(5.0f));
        assert(peakOf(loop.samples) <= 0.98f);
        const std::size_t size = loop.samples.size();
        for (std::size_t side = 0; side < 2; ++side) {
            float usual = 0.0f;
            for (std::size_t i = side + 2; i < size; i += 2)
                usual = std::max(usual, std::abs(loop.samples[i] - loop.samples[i - 2]));
            assert(std::abs(loop.samples[side] - loop.samples[size - 2 + side]) <= 1.05f * usual);
        }
        double shared = 0.0;
        for (std::size_t i = 0; i < size; i += 2)
            shared += static_cast<double>(loop.samples[i]) * static_cast<double>(loop.samples[i + 1]);
        shared /= static_cast<double>(size / 2) * std::sqrt(powerOf(loop.samples, 0) * powerOf(loop.samples, 1));
        assert(std::abs(shared) < 0.5);
    }
}

Listener listenerAt(double x, float echo = 0.0f, float echoSeconds = 0.5f)
{
    return { .at = { x, 0.0, 0.0 }, .echo = echo, .echoSeconds = echoSeconds };
}

void testMixer(const SoundBank& bank)
{
    const Clip& stone = bank.breaks(SoundMaterial::Stone)[0];
    const auto fresh = [&bank](const Listener& listener) {
        auto mixer = std::make_unique<Mixer>(bank.loops());
        assert(mixer->listen(listener));
        render(*mixer, 0.6f);
        return mixer;
    };

    {
        const auto mixer = fresh(listenerAt(0.0));
        assert(peakOf(render(*mixer, 0.2f)) < 1.0e-6f);
        assert(mixer->play({ .clip = &stone, .at = { 4.0, 0.0, 0.0 } }));
        const std::vector<float> right = render(*mixer, 0.05f);
        assert(mixer->activeVoices() == 1);
        assert(powerOf(right, 1) > 4.0 * powerOf(right, 0));
        render(*mixer, 2.5f);
        assert(mixer->activeVoices() == 0);
        mixer->play({ .clip = &stone, .at = { -4.0, 0.0, 0.0 } });
        const std::vector<float> left = render(*mixer, 0.5f);
        assert(powerOf(left, 0) > 4.0 * powerOf(left, 1));
    }

    const auto powerAt = [&](double distance) {
        const auto mixer = fresh(listenerAt(0.0));
        mixer->play({ .clip = &stone, .at = { 0.0, 0.0, -distance } });
        return powerOf(render(*mixer, 0.5f), 0);
    };
    assert(std::abs(powerAt(0.5) / powerAt(2.0) - 1.0) < 0.05);
    assert(powerAt(2.0) > 3.0 * powerAt(8.0) && powerAt(8.0) > 3.0 * powerAt(30.0));

    const auto tail = [&](float echo, float seconds) {
        const auto mixer = fresh(listenerAt(0.0, echo, seconds));
        mixer->play({ .clip = &stone });
        render(*mixer, 1.0f);
        return powerOf(render(*mixer, 0.4f), 0);
    };
    assert(tail(0.0f, 2.0f) < 1.0e-12);
    assert(tail(0.5f, 2.5f) > 20.0 * tail(0.5f, 0.4f));

    {
        const auto mixer = fresh(listenerAt(0.0));
        for (int i = 0; i < 80; ++i)
            mixer->play({ .clip = &stone, .gain = 2.0f });
        assert(peakOf(render(*mixer, 1.0f)) <= Mixer::kHighestPeak + 1.0e-4f);
        assert(mixer->activeVoices() <= static_cast<int>(Mixer::kVoices));
    }

    {
        const auto mixer = fresh(listenerAt(0.0));
        assert(mixer->setLoop({ .loop = Loop::Rain, .gain = 1.0f }));
        render(*mixer, 2.0f);
        const double open = brightness(render(*mixer, 0.5f), 2);
        Listener below = listenerAt(0.0);
        below.submerged = true;
        mixer->listen(below);
        render(*mixer, 0.5f);
        assert(brightness(render(*mixer, 0.5f), 2) < 0.3 * open);
        Listener silent = listenerAt(0.0);
        silent.volume = 0.0f;
        mixer->listen(silent);
        render(*mixer, 1.0f);
        assert(peakOf(render(*mixer, 0.2f)) < 1.0e-5f);
    }

    {
        Mixer full(bank.loops());
        std::size_t accepted = 0;
        while (full.play({ .clip = &stone }) && accepted <= Mixer::kQueueSize)
            ++accepted;
        assert(accepted == Mixer::kQueueSize - 1);
        render(full, 0.01f);
        assert(full.play({ .clip = &stone }));
        Mixer empty(bank.loops());
        empty.play({});
        render(empty, 0.02f);
        assert(empty.activeVoices() == 0);
    }
}
}

int main()
{
    const auto bank = std::make_unique<SoundBank>();
    testClips(*bank);
    testLoops(*bank);
    testMixer(*bank);
    std::cout << "Sound smoke passed: " << static_cast<double>(bank->sampleCount() * sizeof(float)) / 1.0e6 << " MB of sounds\n";
    return 0;
}
