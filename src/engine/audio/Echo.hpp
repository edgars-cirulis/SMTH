#pragma once

#include "Dsp.hpp"

#include <array>
#include <cstddef>
#include <vector>

namespace Engine::Audio {
class Echo {
   public:
    Echo();

    void setDecay(float seconds) noexcept;
    void process(const float* send, float* stereo, std::size_t frames) noexcept;
    bool silent() const noexcept { return energy < 1.0e-9f; }

   private:
    static constexpr std::size_t kLines = 8;

    struct Line {
        std::vector<float> samples;
        std::size_t position = 0;
        float feedback = 0.0f;
        OnePole damping;
    };

    std::array<Line, kLines> lines;
    float energy = 0.0f;
    float decaySeconds = 0.0f;
};
}
