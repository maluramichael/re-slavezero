// A DirectSound that only keeps books. The sound library of the game (wDSound.dll) computes volume and balance itself
// and tells its buffers; every start, stop and change goes to sounds.log with the frame it happened in. No device is
// opened, so nothing can be heard. The names come from the messages the game sends the library.
#define _CRT_SECURE_NO_WARNINGS
#define DIRECTSOUND_VERSION 0x0600
#include <windows.h>

#include <mmsystem.h>
#include <dsound.h>

#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "sound.h"

namespace {

constexpr long kFramesPerSecond = 30;  // as in dll.cpp

const char* g_out = "";
const long* g_frame = nullptr;
CRITICAL_SECTION g_lock;  // streams refill their buffers from threads of their own

struct Locked {
    Locked() { EnterCriticalSection(&g_lock); }
    ~Locked() { LeaveCriticalSection(&g_lock); }
};

// What the game is talking about while this thread is inside its sound library.
thread_local const std::string* t_name = nullptr;
thread_local const float* t_place = nullptr;
thread_local int t_loop = -1;  // of a "play" message: music and speech play on a ring buffer that always loops

void line(const char* text) {
    char path[MAX_PATH + 16];
    wsprintfA(path, "%s\\sounds.log", g_out);
    HANDLE file = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    DWORD done = 0;
    WriteFile(file, text, static_cast<DWORD>(strlen(text)), &done, nullptr);
    CloseHandle(file);
}

struct Buffer;
std::map<int, Buffer*> g_buffers;  // by id: the log has the same order in every run
int g_ids = 0;

struct Buffer : IDirectSoundBuffer, IDirectSoundNotify {
    ULONG refs = 1;
    int id = ++g_ids;
    DWORD flags = 0;
    std::shared_ptr<std::vector<BYTE>> data;  // shared with its duplicates
    WAVEFORMATEX format = {};
    LONG volume = 0, pan = 0;  // millibels, as DirectSound takes them
    DWORD frequency = 0;       // 0: as the format says
    DWORD cursor = 0;
    bool playing = false, looping = false;
    bool loops = false;  // as the log says it
    std::string name = t_name ? *t_name : "?";  // buffers are made while the game talks about their sound
    float place[3] = {};
    bool placed = false;
    std::vector<DSBPOSITIONNOTIFY> notify;

    bool primary() const { return (flags & DSBCAPS_PRIMARYBUFFER) != 0; }
    DWORD rate() const { return frequency ? frequency : format.nSamplesPerSec; }

    // One line of the log. While it works on one sound the library also turns others down, so the name and the place
    // of the message are only taken for the buffer of that sound.
    void report(const char* what, bool values) {
        if (primary()) return;
        if (t_name && name == "?") name = *t_name;
        const bool own = t_name && name == *t_name;
        if (own && t_place) {
            memcpy(place, t_place, sizeof(place));
            placed = true;
        }
        char text[256];
        int length = _snprintf(text, sizeof(text) - 2, "%ld %s #%d %s", *g_frame, what, id, name.c_str());
        if (values) {
            if (own && t_loop >= 0) loops = t_loop != 0;
            length += _snprintf(text + length, sizeof(text) - 2 - length, " loop=%d vol=%ld pan=%ld", loops, volume,
                                pan);
            if (rate() != format.nSamplesPerSec)
                length += _snprintf(text + length, sizeof(text) - 2 - length, " rate=%lu", rate());
            if (placed)
                length += _snprintf(text + length, sizeof(text) - 2 - length, " at=%.0f,%.0f,%.0f", place[0], place[1],
                                    place[2]);
        }
        strcpy(text + length, "\n");
        line(text);
    }

    void signal(DWORD from, DWORD to) {
        for (const DSBPOSITIONNOTIFY& at : notify)
            if (at.dwOffset != DSBPN_OFFSETSTOP && at.dwOffset >= from && at.dwOffset < to) SetEvent(at.hEventNotify);
    }
    void halt() {
        playing = false;
        for (const DSBPOSITIONNOTIFY& at : notify)
            if (at.dwOffset == DSBPN_OFFSETSTOP) SetEvent(at.hEventNotify);
    }
    void advance() {
        if (!playing || primary() || !data || data->empty()) return;
        const DWORD size = static_cast<DWORD>(data->size());
        const DWORD step = rate() / kFramesPerSecond * format.nBlockAlign;
        DWORD next = cursor + step;
        signal(cursor, next < size ? next : size);
        if (next >= size) {
            if (!looping) {
                cursor = 0;
                report("end", false);
                halt();
                return;
            }
            next %= size;
            signal(0, next);
        }
        cursor = next;
    }

    HRESULT WINAPI QueryInterface(REFIID iid, void** out) override;
    ULONG WINAPI AddRef() override { return ++refs; }
    ULONG WINAPI Release() override {
        Locked held;
        const ULONG left = --refs;
        if (left == 0) {
            if (playing) report("stop", false);
            g_buffers.erase(id);
            delete this;
        }
        return left;
    }
    HRESULT WINAPI GetCaps(LPDSBCAPS caps) override {
        caps->dwFlags = flags | DSBCAPS_LOCSOFTWARE;
        caps->dwBufferBytes = data ? static_cast<DWORD>(data->size()) : 0;
        caps->dwUnlockTransferRate = 0;
        caps->dwPlayCpuOverhead = 0;
        return DS_OK;
    }
    HRESULT WINAPI GetCurrentPosition(LPDWORD play, LPDWORD write) override {
        if (play) *play = cursor;
        if (write) *write = cursor;
        return DS_OK;
    }
    HRESULT WINAPI GetFormat(LPWAVEFORMATEX out, DWORD size, LPDWORD written) override {
        const DWORD bytes = size < sizeof(format) ? size : sizeof(format);
        if (out) memcpy(out, &format, bytes);
        if (written) *written = bytes;
        return DS_OK;
    }
    HRESULT WINAPI GetVolume(LPLONG out) override {
        *out = volume;
        return DS_OK;
    }
    HRESULT WINAPI GetPan(LPLONG out) override {
        *out = pan;
        return DS_OK;
    }
    HRESULT WINAPI GetFrequency(LPDWORD out) override {
        *out = rate();
        return DS_OK;
    }
    HRESULT WINAPI GetStatus(LPDWORD out) override {
        *out = playing ? DSBSTATUS_PLAYING | (looping ? DSBSTATUS_LOOPING : 0) : 0;
        return DS_OK;
    }
    HRESULT WINAPI Initialize(LPDIRECTSOUND, LPCDSBUFFERDESC) override { return DS_OK; }
    HRESULT WINAPI Lock(DWORD offset, DWORD bytes, LPVOID* first, LPDWORD first_size, LPVOID* second,
                        LPDWORD second_size, DWORD how) override {
        if (!data || data->empty()) return DSERR_INVALIDCALL;
        const DWORD size = static_cast<DWORD>(data->size());
        if (how & DSBLOCK_ENTIREBUFFER) bytes = size;
        offset %= size;
        if (bytes > size) bytes = size;
        const DWORD head = bytes < size - offset ? bytes : size - offset;
        *first = data->data() + offset;
        *first_size = head;
        if (second) *second = bytes > head ? data->data() : nullptr;
        if (second_size) *second_size = bytes - head;
        return DS_OK;
    }
    HRESULT WINAPI Play(DWORD, DWORD, DWORD how) override {
        Locked held;
        const bool loop = (how & DSBPLAY_LOOPING) != 0;
        const bool news = !playing || loop != looping;
        playing = true;
        looping = loops = loop;
        if (news) report("play", true);
        return DS_OK;
    }
    HRESULT WINAPI SetCurrentPosition(DWORD to) override {
        cursor = data && !data->empty() ? to % static_cast<DWORD>(data->size()) : 0;
        return DS_OK;
    }
    HRESULT WINAPI SetFormat(LPCWAVEFORMATEX to) override {
        format = *to;
        return DS_OK;
    }
    // A change is only news while the sound is heard; what it starts with is on its "play" line.
    void change(LONG& value, LONG to) {
        Locked held;
        if (value == to) return;
        value = to;
        if (playing) report("set", true);
    }
    HRESULT WINAPI SetVolume(LONG to) override {
        change(volume, to);
        return DS_OK;
    }
    HRESULT WINAPI SetPan(LONG to) override {
        change(pan, to);
        return DS_OK;
    }
    HRESULT WINAPI SetFrequency(DWORD to) override {
        Locked held;
        if (frequency == to) return DS_OK;
        frequency = to;
        if (playing) report("set", true);
        return DS_OK;
    }
    HRESULT WINAPI Stop() override {
        Locked held;
        if (playing) {
            report("stop", false);
            halt();
        }
        return DS_OK;
    }
    HRESULT WINAPI Unlock(LPVOID, DWORD, LPVOID, DWORD) override { return DS_OK; }
    HRESULT WINAPI Restore() override { return DS_OK; }
    HRESULT WINAPI SetNotificationPositions(DWORD count, LPCDSBPOSITIONNOTIFY positions) override {
        Locked held;
        notify.assign(positions, positions + count);
        return DS_OK;
    }
};

// The library asks the primary buffer for the listener and does not start without it. It gets one that takes anything.
struct Listener : IDirectSound3DListener {
    HRESULT WINAPI QueryInterface(REFIID, void** out) override {
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG WINAPI AddRef() override { return 1; }
    ULONG WINAPI Release() override { return 1; }
    HRESULT WINAPI GetAllParameters(LPDS3DLISTENER) override { return DS_OK; }
    HRESULT WINAPI GetDistanceFactor(D3DVALUE* out) override { return *out = 1, DS_OK; }
    HRESULT WINAPI GetDopplerFactor(D3DVALUE* out) override { return *out = 1, DS_OK; }
    HRESULT WINAPI GetOrientation(D3DVECTOR*, D3DVECTOR*) override { return DS_OK; }
    HRESULT WINAPI GetPosition(D3DVECTOR*) override { return DS_OK; }
    HRESULT WINAPI GetRolloffFactor(D3DVALUE* out) override { return *out = 1, DS_OK; }
    HRESULT WINAPI GetVelocity(D3DVECTOR*) override { return DS_OK; }
    HRESULT WINAPI SetAllParameters(LPCDS3DLISTENER, DWORD) override { return DS_OK; }
    HRESULT WINAPI SetDistanceFactor(D3DVALUE, DWORD) override { return DS_OK; }
    HRESULT WINAPI SetDopplerFactor(D3DVALUE, DWORD) override { return DS_OK; }
    HRESULT WINAPI SetOrientation(D3DVALUE, D3DVALUE, D3DVALUE, D3DVALUE, D3DVALUE, D3DVALUE, DWORD) override {
        return DS_OK;
    }
    HRESULT WINAPI SetPosition(D3DVALUE, D3DVALUE, D3DVALUE, DWORD) override { return DS_OK; }
    HRESULT WINAPI SetRolloffFactor(D3DVALUE, DWORD) override { return DS_OK; }
    HRESULT WINAPI SetVelocity(D3DVALUE, D3DVALUE, D3DVALUE, DWORD) override { return DS_OK; }
    HRESULT WINAPI CommitDeferredSettings() override { return DS_OK; }
} g_listener;

HRESULT WINAPI Buffer::QueryInterface(REFIID iid, void** out) {
    if (iid == IID_IDirectSound3DListener && primary()) {
        *out = static_cast<IDirectSound3DListener*>(&g_listener);
        return DS_OK;
    }
    if (iid == IID_IDirectSoundNotify) {
        *out = static_cast<IDirectSoundNotify*>(this);
        AddRef();
        return DS_OK;
    }
    *out = nullptr;
    return E_NOINTERFACE;
}

struct Device : IDirectSound {
    HRESULT WINAPI QueryInterface(REFIID, void** out) override {
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG WINAPI AddRef() override { return 1; }
    ULONG WINAPI Release() override { return 1; }
    HRESULT WINAPI CreateSoundBuffer(LPCDSBUFFERDESC wanted, LPDIRECTSOUNDBUFFER* out, LPUNKNOWN) override {
        Locked held;
        auto* buffer = new Buffer;
        buffer->flags = wanted->dwFlags;
        if (wanted->lpwfxFormat) buffer->format = *wanted->lpwfxFormat;
        if (!buffer->primary()) buffer->data = std::make_shared<std::vector<BYTE>>(wanted->dwBufferBytes);
        g_buffers[buffer->id] = buffer;
        *out = buffer;
        return DS_OK;
    }
    // No hardware voices: the library then mixes distance and side itself, which is what the log shall hold.
    HRESULT WINAPI GetCaps(LPDSCAPS caps) override {
        const DWORD size = caps->dwSize;
        memset(caps, 0, size);
        caps->dwSize = size;
        caps->dwFlags = DSCAPS_PRIMARYSTEREO | DSCAPS_PRIMARY16BIT | DSCAPS_SECONDARYSTEREO | DSCAPS_SECONDARY16BIT;
        caps->dwMinSecondarySampleRate = 100;
        caps->dwMaxSecondarySampleRate = 100000;
        return DS_OK;
    }
    HRESULT WINAPI DuplicateSoundBuffer(LPDIRECTSOUNDBUFFER of, LPDIRECTSOUNDBUFFER* out) override {
        Locked held;
        const Buffer* source = static_cast<Buffer*>(of);
        auto* buffer = new Buffer;
        buffer->flags = source->flags;
        buffer->format = source->format;
        buffer->data = source->data;
        buffer->volume = source->volume;
        buffer->pan = source->pan;
        buffer->name = source->name;
        if (t_name) buffer->name = *t_name;
        g_buffers[buffer->id] = buffer;
        *out = buffer;
        return DS_OK;
    }
    HRESULT WINAPI SetCooperativeLevel(HWND, DWORD) override { return DS_OK; }
    HRESULT WINAPI Compact() override { return DS_OK; }
    HRESULT WINAPI GetSpeakerConfig(LPDWORD out) override { return *out = DSSPEAKER_STEREO, DS_OK; }
    HRESULT WINAPI SetSpeakerConfig(DWORD) override { return DS_OK; }
    HRESULT WINAPI Initialize(LPCGUID) override { return DS_OK; }
} g_device;

// ---- The messages of the game to its sound library ----
// message[0] says what; message[6] is the sound it is about (the game keeps one handle per sound).
constexpr unsigned kDestroy = 0x837, kCreate = 0x838, kPlay = 0x839, kPosition = 0x83C;

struct Sound {
    std::string name;
    float place[3] = {};
    bool placed = false;
};
std::map<unsigned, Sound> g_sounds;  // by handle

using Gateway = int(__cdecl*)(void* object, unsigned* message);
Gateway g_gateway = nullptr;  // the original

int __cdecl watched_gateway(void* object, unsigned* message) {
    const unsigned what = message[0];
    if (what < 0x835 || what > 0x860) return g_gateway(object, message);
    std::string creating;
    Sound* sound = nullptr;
    {
        Locked held;
        if (what == kCreate) {
            creating = reinterpret_cast<const char*>(message[8]);
        } else {
            const auto found = g_sounds.find(message[6]);
            if (found != g_sounds.end()) sound = &found->second;
        }
        if (sound && what == kPosition) {
            memcpy(sound->place, reinterpret_cast<const float*>(message[2]), sizeof(sound->place));
            sound->placed = true;
        }
    }
    const std::string* const name_before = t_name;
    const float* const place_before = t_place;
    const int loop_before = t_loop;
    t_loop = what == kPlay ? static_cast<int>(message[9] & 1) : -1;
    t_name = what == kCreate ? &creating : sound ? &sound->name : name_before;
    t_place = sound && sound->placed ? sound->place : nullptr;
    const int result = g_gateway(object, message);
    t_name = name_before;
    t_place = place_before;
    t_loop = loop_before;
    Locked held;
    if (what == kCreate && message[6]) g_sounds[message[6]] = {creating};
    if (what == kDestroy) g_sounds.erase(message[6]);
    return result;
}

// Puts watched_gateway in front of the one function wDSound.dll exports. Its first six bytes are three whole
// instructions that may be run from anywhere (push ebx; push ebp; mov ebp,[esp+0x10]).
void watch_library() {
    HMODULE library = LoadLibraryA("Scripts\\wDSound.dll");
    BYTE* start = library ? reinterpret_cast<BYTE*>(GetProcAddress(library, "WDSOUND_Gateway_Callback")) : nullptr;
    const BYTE expected[6] = {0x53, 0x55, 0x8B, 0x6C, 0x24, 0x10};
    auto* copy = static_cast<BYTE*>(VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    DWORD old = 0;
    if (!start || !copy || memcmp(start, expected, sizeof(expected)) != 0 ||
        !VirtualProtect(start, sizeof(expected), PAGE_EXECUTE_READWRITE, &old)) {
        line("unknown wDSound.dll: no names in this log\n");
        return;
    }
    memcpy(copy, start, sizeof(expected));
    copy[6] = 0xE9;
    *reinterpret_cast<INT32*>(copy + 7) = static_cast<INT32>((start + 6) - (copy + 11));
    g_gateway = reinterpret_cast<Gateway>(copy);
    start[0] = 0xE9;
    *reinterpret_cast<INT32*>(start + 1) =
        static_cast<INT32>(reinterpret_cast<BYTE*>(watched_gateway) - (start + 5));
    start[5] = 0x90;
    VirtualProtect(start, sizeof(expected), old, &old);
    FlushInstructionCache(GetCurrentProcess(), start, sizeof(expected));
}

}  // namespace

void sound_setup(const char* out, const long* frame) {
    InitializeCriticalSection(&g_lock);
    g_out = out;
    g_frame = frame;
    watch_library();
}

void sound_frame() {
    Locked held;
    for (const auto& buffer : g_buffers) buffer.second->advance();
}

HRESULT WINAPI fake_DirectSoundCreate(const GUID*, void** out, void*) {
    *out = static_cast<IDirectSound*>(&g_device);
    return DS_OK;
}
