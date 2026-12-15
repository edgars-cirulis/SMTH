#pragma once

namespace Engine::Render {

// The overlay reports FPS for the same frame interval shown in milliseconds.
// This avoids mixing an instantaneous frame-time readout with a slow FPS EMA.
constexpr float fpsFromFrameTimeMs(float frameTimeMs) noexcept
{
    return (frameTimeMs > 0.0f && frameTimeMs < 1.0e9f) ? (1000.0f / frameTimeMs) : 0.0f;
}

}  // namespace Engine::Render
