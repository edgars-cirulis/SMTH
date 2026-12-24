#include "AudioDevice.hpp"

#include "Dsp.hpp"
#include "Mixer.hpp"

#include <miniaudio.h>

namespace Engine::Audio {
struct AudioDevice::Stream {
    ma_device device{};
    bool opened = false;

    ~Stream()
    {
        if (opened)
            ma_device_uninit(&device);
    }

    static void fill(ma_device* device, void* output, const void*, ma_uint32 frames)
    {
        static_cast<Mixer*>(device->pUserData)->mix(static_cast<float*>(output), frames);
    }
};

AudioDevice::AudioDevice(Mixer& mixer)
{
    auto opening = std::make_unique<Stream>();
    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = 2;
    config.sampleRate = kSampleRate;
    config.periodSizeInMilliseconds = 10;
    config.dataCallback = &Stream::fill;
    config.pUserData = &mixer;
    config.noPreSilencedOutputBuffer = MA_TRUE;

    ma_result result = ma_device_init(nullptr, &config, &opening->device);
    if (result != MA_SUCCESS) {
        failure = ma_result_description(result);
        return;
    }
    opening->opened = true;
    if (opening->device.pContext->backend == ma_backend_null) {
        failure = "no sound output was found";
        return;
    }
    result = ma_device_start(&opening->device);
    if (result != MA_SUCCESS) {
        failure = ma_result_description(result);
        return;
    }
    deviceName = opening->device.playback.name;
    stream = std::move(opening);
}

AudioDevice::~AudioDevice() = default;
}
