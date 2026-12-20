#include "platform/speaker.h"

#include <windows.h>

#include <mmsystem.h>

#include <atomic>
#include <thread>

#include "platform/window.h"
#include "re/log.h"

namespace sz {
namespace {

// Four buffers of 23 ms: that far the sound is behind the picture.
constexpr int kBuffers = 4;
constexpr size_t kFrames = 512;

}  // namespace

struct Speaker::Device {
    explicit Device(Mixer& from) : mixer(from) {}

    void fill(int i) {
        mixer.mix(samples[i], kFrames);
        waveOutWrite(out, &headers[i], sizeof(WAVEHDR));
    }
    void run() {
        while (!stop) {
            WaitForSingleObject(done, 100);
            for (int i = 0; i < kBuffers && !stop; ++i)
                if (headers[i].dwFlags & WHDR_DONE) fill(i);
        }
    }

    Mixer& mixer;
    HWAVEOUT out = nullptr;
    HANDLE done = nullptr;
    WAVEHDR headers[kBuffers] = {};
    int16_t samples[kBuffers][kFrames * 2] = {};
    std::atomic<bool> stop{false};
    std::thread thread;
};

Speaker::Speaker(Mixer& mixer) {
    if (background_mode()) return;
    auto device = std::make_unique<Device>(mixer);
    WAVEFORMATEX format = {};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 2;
    format.nSamplesPerSec = Mixer::kRate;
    format.wBitsPerSample = 16;
    format.nBlockAlign = 4;
    format.nAvgBytesPerSec = Mixer::kRate * 4;
    device->done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!device->done || waveOutOpen(&device->out, WAVE_MAPPER, &format, reinterpret_cast<DWORD_PTR>(device->done), 0,
                                     CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        re::log_line("no sound card: silent");
        if (device->done) CloseHandle(device->done);
        return;
    }
    for (int i = 0; i < kBuffers; ++i) {
        device->headers[i].lpData = reinterpret_cast<LPSTR>(device->samples[i]);
        device->headers[i].dwBufferLength = sizeof(device->samples[i]);
        waveOutPrepareHeader(device->out, &device->headers[i], sizeof(WAVEHDR));
        device->fill(i);
    }
    device->thread = std::thread(&Device::run, device.get());
    device_ = std::move(device);
}

Speaker::~Speaker() {
    if (!device_) return;
    device_->stop = true;
    SetEvent(device_->done);
    device_->thread.join();
    waveOutReset(device_->out);
    for (WAVEHDR& header : device_->headers) waveOutUnprepareHeader(device_->out, &header, sizeof(WAVEHDR));
    waveOutClose(device_->out);
    CloseHandle(device_->done);
}

}  // namespace sz
