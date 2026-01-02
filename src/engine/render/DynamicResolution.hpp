#pragma once

namespace Engine::Render {
class DynamicResolution {
   public:
    static constexpr float kStep = 0.05f;
    static constexpr float kLowestFraction = 0.5f;
    static constexpr float kMinSecondsBetweenChanges = 1.0f;
    static constexpr float kSecondsToSpareBeforeRaising = 3.0f;

    DynamicResolution(float maxScale, float targetFrameMs) noexcept;

    float scale() const noexcept { return current; }

    float update(float gpuMs, float seconds) noexcept;

   private:
    float maxScale;
    float lowest;
    float targetMs;
    float current;
    float sinceChange = 0.0f;
    float slowFor = 0.0f;
    float spareFor = 0.0f;
};
}
