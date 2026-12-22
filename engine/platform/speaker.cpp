#include "platform/speaker.h"

#include <windows.h>

#include <mmsystem.h>

#include <atomic>
#include <chrono>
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
    // No card: at its speed by the clock, and nowhere with it.
    void drain() {
        const auto begin = std::chrono::steady_clock::now();
        size_t taken = 0;
        while (!stop) {
            WaitForSingleObject(done, 20);
            const double due = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
            for (; static_cast<double>(taken) < due * Mixer::kRate && !stop; taken += kFrames)
                mixer.mix(samples[0], kFrames);
        }
    }
    void run() {
        if (!out) return drain();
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

Speaker::Speaker(Mixer& mixer) : device_(std::make_unique<Device>(mixer)) {
    Device& device = *device_;
    device.done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!device.done) return;
    WAVEFORMATEX format = {};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 2;
    format.nSamplesPerSec = Mixer::kRate;
    format.wBitsPerSample = 16;
    format.nBlockAlign = 4;
    format.nAvgBytesPerSec = Mixer::kRate * 4;
    if (!background_mode() && waveOutOpen(&device.out, WAVE_MAPPER, &format, reinterpret_cast<DWORD_PTR>(device.done),
                                          0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        re::log_line("no sound card: silent");
        device.out = nullptr;
    }
    for (int i = 0; i < kBuffers && device.out; ++i) {
        device.headers[i].lpData = reinterpret_cast<LPSTR>(device.samples[i]);
        device.headers[i].dwBufferLength = sizeof(device.samples[i]);
        waveOutPrepareHeader(device.out, &device.headers[i], sizeof(WAVEHDR));
        device.fill(i);
    }
    device.thread = std::thread(&Device::run, &device);
}

Speaker::~Speaker() {
    device_->stop = true;
    if (device_->thread.joinable()) {
        SetEvent(device_->done);
        device_->thread.join();
    }
    if (device_->out) {
        waveOutReset(device_->out);
        for (WAVEHDR& header : device_->headers) waveOutUnprepareHeader(device_->out, &header, sizeof(WAVEHDR));
        waveOutClose(device_->out);
    }
    if (device_->done) CloseHandle(device_->done);
}

bool Speaker::sounds() const {
    return device_->out != nullptr;
}

}  // namespace sz
