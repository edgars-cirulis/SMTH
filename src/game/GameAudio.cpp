#include "GameAudio.hpp"

#include "engine/core/Log.hpp"

#include <chrono>
#include <exception>

namespace Game {
GameAudio::GameAudio(SoundLevels levels) : levels(levels)
{
    if (levels.all > 0.0f)
        prepare();
}

GameAudio::~GameAudio() = default;

Soundscape* GameAudio::scene()
{
    if (preparing.valid() && preparing.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try {
            playback = preparing.get();
            if (playback->device.running()) {
                playback->scene.setMuted(muted);
                playback->scene.setLevels(levels);
                Engine::logInfo("Sound: {}, {:.1f} MB of generated sounds", playback->device.name(),
                                static_cast<double>(playback->bank.sampleCount() * sizeof(float)) / 1.0e6);
            } else {
                Engine::logWarning("The game runs without sound: {}", playback->device.problem());
                playback.reset();
            }
        } catch (const std::exception& problem) {
            Engine::logWarning("The game runs without sound: {}", problem.what());
        }
    }
    return playback ? &playback->scene : nullptr;
}

void GameAudio::setLevels(SoundLevels wanted)
{
    levels = wanted;
    if (playback)
        playback->scene.setLevels(levels);
    else if (levels.all > 0.0f && !preparing.valid() && !attempted)
        prepare();
}

void GameAudio::prepare()
{
    attempted = true;
    preparing = std::async(std::launch::async, [wanted = levels] { return std::make_unique<Playback>(wanted); });
}

void GameAudio::toggleMuted()
{
    muted = !muted;
    if (playback)
        playback->scene.setMuted(muted);
}
}
