#include "Echo.hpp"

namespace Engine::Audio {
namespace {
constexpr std::array<std::size_t, 8> kLengths{ 1447, 1801, 2137, 2579, 3121, 3631, 4297, 5003 };
constexpr float kDampingHertz = 4200.0f;
constexpr float kLevel = 0.42f;
}

Echo::Echo()
{
    static_assert(kLengths.size() == kLines);
    for (std::size_t i = 0; i < kLines; ++i) {
        lines[i].samples.assign(kLengths[i], 0.0f);
        lines[i].damping.setCutoff(kDampingHertz);
    }
    setDecay(0.5f);
}

void Echo::setDecay(float seconds) noexcept
{
    if (seconds == decaySeconds)
        return;
    decaySeconds = seconds;
    for (Line& line : lines)
        line.feedback = std::exp(-6.9078f * static_cast<float>(line.samples.size()) / (std::max(seconds, 0.05f) * kSampleRateF));
}

void Echo::process(const float* send, float* stereo, std::size_t frames) noexcept
{
    float loudest = 0.0f;
    for (std::size_t frame = 0; frame < frames; ++frame) {
        std::array<float, kLines> heard;
        float sum = 0.0f;
        for (std::size_t i = 0; i < kLines; ++i) {
            heard[i] = lines[i].samples[lines[i].position];
            sum += heard[i];
        }
        const float shared = sum * (2.0f / static_cast<float>(kLines));
        for (std::size_t i = 0; i < kLines; ++i) {
            Line& line = lines[i];
            line.samples[line.position] = send[frame] + line.feedback * line.damping.low(heard[i] - shared);
            line.position = line.position + 1 == line.samples.size() ? 0 : line.position + 1;
        }
        const float left = heard[0] - heard[2] + heard[4] - heard[6];
        const float right = heard[1] - heard[3] + heard[5] - heard[7];
        stereo[2 * frame] += kLevel * left;
        stereo[2 * frame + 1] += kLevel * right;
        loudest = std::max(loudest, std::abs(send[frame]) + std::abs(left) + std::abs(right));
    }
    energy = std::max(loudest * loudest, 0.98f * energy);
}
}
