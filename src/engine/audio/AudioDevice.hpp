#pragma once

#include <memory>
#include <string>

namespace Engine::Audio {
class Mixer;

class AudioDevice {
   public:
    explicit AudioDevice(Mixer& mixer);
    ~AudioDevice();
    AudioDevice(const AudioDevice&) = delete;
    AudioDevice& operator=(const AudioDevice&) = delete;

    bool running() const noexcept { return stream != nullptr; }
    const std::string& name() const noexcept { return deviceName; }
    const std::string& problem() const noexcept { return failure; }

   private:
    struct Stream;

    std::unique_ptr<Stream> stream;
    std::string deviceName;
    std::string failure;
};
}
