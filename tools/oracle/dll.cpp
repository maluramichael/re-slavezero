// oracle.dll: runs inside the original game, only for comparison pictures. Never part of the engine.
//
// The runner loads it before the entry point of the game. It replaces the one renderer call of d3d.dll that shows a
// frame: that frame never reaches the screen. Instead the call counts the frame, moves the game clock on by a fixed
// step, applies the scenario and reads pictures from the back buffer. So a run depends on frames, not on wall time.
//
// It also locks everything that could be heard (sound.cpp only writes it down), seen or felt outside: sound, message boxes, display modes, the real
// mouse and keyboard.
#define _CRT_SECURE_NO_WARNINGS
#define DIRECTINPUT_VERSION 0x0500
#include <windows.h>

#include <mmsystem.h>
#include <ddraw.h>
#include <dinput.h>
#include <intrin.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "sound.h"

namespace {

constexpr unsigned kFramesPerSecond = 30;  // of game time, one step of the clock per frame shown
constexpr int kTapFrames = 3;              // how long "key" and "click" hold their button

struct Step {
    long frame;
    char command[16];
    char argument[64];
    int x, y;
};

char g_dir[MAX_PATH];  // folder of the game, with the trailing backslash
char g_out[MAX_PATH];  // pictures and log of this run
std::vector<Step> g_steps;
size_t g_next = 0;
std::string g_track;  // not empty: the camera goes to the log every frame
long g_frame = 0;
volatile LONG g_spins = 0;  // clock queries since the last frame
volatile LONG g_extra_ms = 0;
unsigned char g_keys[256];
long g_release[256];  // frame at which a tapped key goes up, 0 = none
POINT g_mouse = {320, 240};

// GetModuleFileNameA of the game is replaced below, this one always tells the truth.
DWORD real_module_path(HMODULE module, char* out, DWORD size) {
    wchar_t wide[MAX_PATH] = {};
    GetModuleFileNameW(module, wide, MAX_PATH);
    const int length = WideCharToMultiByte(CP_ACP, 0, wide, -1, out, size, nullptr, nullptr);
    return length > 0 ? length - 1 : 0;
}

void logf(const char* format, ...) {
    char line[512];
    va_list arguments;
    va_start(arguments, format);
    int length = _vsnprintf(line, sizeof(line) - 2, format, arguments);
    va_end(arguments);
    if (length < 0) length = sizeof(line) - 2;
    line[length++] = '\n';
    char path[MAX_PATH + 16];
    wsprintfA(path, "%s\\game.log", g_out);
    HANDLE file = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    DWORD done = 0;
    WriteFile(file, line, length, &done, nullptr);
    CloseHandle(file);
}

[[noreturn]] void fatal(const char* why) {
    logf("STOP: %s", why);
    TerminateProcess(GetCurrentProcess(), 97);
    __assume(0);
}

// A crash of the game ends the run; the log says where.
LONG CALLBACK on_crash(EXCEPTION_POINTERS* info) {
    const DWORD code = info->ExceptionRecord->ExceptionCode;
    if (code < 0xC0000000 || code == 0xE06D7363) return EXCEPTION_CONTINUE_SEARCH;
    void* address = info->ExceptionRecord->ExceptionAddress;
    HMODULE module = nullptr;
    char path[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCSTR>(address), &module))
        real_module_path(module, path, MAX_PATH);
    logf("exception 0x%08lx at %p (%s +0x%x), frame %ld", code, address, path,
         static_cast<unsigned>(static_cast<BYTE*>(address) - reinterpret_cast<BYTE*>(module)), g_frame);
    return EXCEPTION_CONTINUE_SEARCH;
}

// Overwrites the start of a function with a jump. The original is never called again.
void replace(const char* module, const char* name, void* replacement) {
    HMODULE loaded = LoadLibraryA(module);
    BYTE* start = loaded ? reinterpret_cast<BYTE*>(GetProcAddress(loaded, name)) : nullptr;
    DWORD old = 0;
    if (!start || !VirtualProtect(start, 5, PAGE_EXECUTE_READWRITE, &old)) fatal(name);
    start[0] = 0xE9;
    *reinterpret_cast<INT32*>(start + 1) = static_cast<INT32>(static_cast<BYTE*>(replacement) - (start + 5));
    VirtualProtect(start, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), start, 5);
}

// ---- Paths ----
// The game builds "<folder of the exe>\prologue.txt" and the like in buffers of 64 bytes. It runs in its own folder,
// so it gets "." as that folder, however deep the folder really lies.
DWORD WINAPI my_GetModuleFileNameA(HMODULE module, char* out, DWORD size) {
    if (!module || module == GetModuleHandleA(nullptr)) {
        lstrcpynA(out, ".\\SlaveZero.exe", size);
        return lstrlenA(out);
    }
    return real_module_path(module, out, size);
}

// ---- Clock ----
// Code of the game sees a clock that moves per frame. Everyone else (graphics wrapper, Windows) sees the real one.
bool from_game(void* address) {
    HMODULE module = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            static_cast<LPCSTR>(address), &module))
        return false;
    char path[MAX_PATH] = {};
    real_module_path(module, path, MAX_PATH);
    if (_strnicmp(path, g_dir, strlen(g_dir)) != 0) return false;
    const char* file = path + strlen(g_dir);
    return _stricmp(file, "oracle.dll") != 0 && _stricmp(file, "ddraw.dll") != 0 && _stricmp(file, "d3dimm.dll") != 0;
}

DWORD game_ms() {
    // A loop that waits for the clock without drawing would never end: move on after many queries.
    if (InterlockedIncrement(&g_spins) % 100 == 0) InterlockedIncrement(&g_extra_ms);
    return 100000 + static_cast<DWORD>(g_frame * 1000 / kFramesPerSecond) + g_extra_ms;
}

DWORD WINAPI my_GetTickCount() {
    return from_game(_ReturnAddress()) ? game_ms() : static_cast<DWORD>(GetTickCount64());
}
DWORD WINAPI my_timeGetTime() {
    return from_game(_ReturnAddress()) ? game_ms() : static_cast<DWORD>(GetTickCount64());
}
BOOL WINAPI my_QueryPerformanceCounter(LARGE_INTEGER* out) {
    if (from_game(_ReturnAddress())) {
        LARGE_INTEGER frequency = {};
        QueryPerformanceFrequency(&frequency);
        out->QuadPart = game_ms() * frequency.QuadPart / 1000;
        return TRUE;
    }
    typedef LONG(WINAPI * Query)(LARGE_INTEGER*, LARGE_INTEGER*);
    static Query query =
        reinterpret_cast<Query>(GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQueryPerformanceCounter"));
    return query(out, nullptr) >= 0;
}
long __cdecl my_time(long* out) {
    const long fixed = 946684800;  // the seed of the random numbers is the same in every run
    if (out) *out = fixed;
    return fixed;
}

// ---- Locks ----
int WINAPI no_MessageBoxA(HWND, LPCSTR text, LPCSTR caption, UINT type) {
    logf("message box: [%s] %s", caption ? caption : "", text ? text : "");
    return (type & 0xF) == MB_YESNO ? IDYES : (type & 0xF) == MB_OK ? IDOK : IDCANCEL;
}
LONG WINAPI no_ChangeDisplaySettings(void*, DWORD) {
    return DISP_CHANGE_SUCCESSFUL;
}
LONG WINAPI no_ChangeDisplaySettingsEx(void*, void*, HWND, DWORD, LPVOID) {
    return DISP_CHANGE_SUCCESSFUL;
}
BOOL WINAPI no_ClipCursor(const RECT*) {
    return TRUE;
}
BOOL WINAPI no_SetCursorPos(int, int) {
    return TRUE;
}
BOOL WINAPI no_SetForegroundWindow(HWND) {
    return TRUE;
}
BOOL WINAPI no_MessageBeep(UINT) {
    return TRUE;
}
BOOL WINAPI no_PlaySound(const void*, HMODULE, DWORD) {
    return TRUE;
}
MMRESULT WINAPI no_waveOutOpen(void*, UINT, const void*, DWORD_PTR, DWORD_PTR, DWORD) {
    return MMSYSERR_NODRIVER;
}
MCIERROR WINAPI no_mciSendString(const void*, void*, UINT, HANDLE) {
    return MCIERR_DEVICE_NOT_INSTALLED;
}
// DirectInput with a mouse and a keyboard that only know what the scenario says. The input library of the game asks it
// for the buttons; it takes the position of the mouse from GetCursorPos.
struct FakeDevice : IDirectInputDeviceA {
    HRESULT WINAPI QueryInterface(REFIID, void** out) override {
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG WINAPI AddRef() override { return 1; }
    ULONG WINAPI Release() override { return 1; }
    HRESULT WINAPI GetCapabilities(LPDIDEVCAPS) override { return DI_OK; }
    HRESULT WINAPI EnumObjects(LPDIENUMDEVICEOBJECTSCALLBACKA, LPVOID, DWORD) override { return DI_OK; }
    HRESULT WINAPI GetProperty(REFGUID, LPDIPROPHEADER) override { return DI_OK; }
    HRESULT WINAPI SetProperty(REFGUID, LPCDIPROPHEADER) override { return DI_OK; }
    HRESULT WINAPI Acquire() override { return DI_OK; }
    HRESULT WINAPI Unacquire() override { return DI_OK; }
    HRESULT WINAPI GetDeviceState(DWORD size, LPVOID state) override {
        memset(state, 0, size);
        BYTE* bytes = static_cast<BYTE*>(state);
        if (size == sizeof(DIMOUSESTATE)) {
            const int buttons[] = {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON};
            for (int i = 0; i < 3; ++i)
                static_cast<DIMOUSESTATE*>(state)->rgbButtons[i] = g_keys[buttons[i]] ? 0x80 : 0;
        } else if (size == 256) {  // keyboard, by scan code
            for (int key = 8; key < 256; ++key)
                if (g_keys[key]) bytes[MapVirtualKeyA(key, MAPVK_VK_TO_VSC) & 255] = 0x80;
        }
        return DI_OK;
    }
    HRESULT WINAPI GetDeviceData(DWORD, LPDIDEVICEOBJECTDATA, LPDWORD count, DWORD) override {
        *count = 0;
        return DI_OK;
    }
    HRESULT WINAPI SetDataFormat(LPCDIDATAFORMAT) override { return DI_OK; }
    HRESULT WINAPI SetEventNotification(HANDLE) override { return DI_OK; }
    HRESULT WINAPI SetCooperativeLevel(HWND, DWORD) override { return DI_OK; }
    HRESULT WINAPI GetObjectInfo(LPDIDEVICEOBJECTINSTANCEA, DWORD, DWORD) override { return E_FAIL; }
    HRESULT WINAPI GetDeviceInfo(LPDIDEVICEINSTANCEA) override { return E_FAIL; }
    HRESULT WINAPI RunControlPanel(HWND, DWORD) override { return DI_OK; }
    HRESULT WINAPI Initialize(HINSTANCE, DWORD, REFGUID) override { return DI_OK; }
};

struct FakeDirectInput : IDirectInputA {
    HRESULT WINAPI QueryInterface(REFIID, void** out) override {
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG WINAPI AddRef() override { return 1; }
    ULONG WINAPI Release() override { return 1; }
    HRESULT WINAPI CreateDevice(REFGUID, LPDIRECTINPUTDEVICEA* device, LPUNKNOWN) override {
        static FakeDevice both;
        *device = &both;
        return DI_OK;
    }
    HRESULT WINAPI EnumDevices(DWORD type, LPDIENUMDEVICESCALLBACKA found, LPVOID context, DWORD) override {
        for (DWORD kind : {DIDEVTYPE_MOUSE, DIDEVTYPE_KEYBOARD}) {
            DIDEVICEINSTANCEA device = {};
            device.dwSize = sizeof(device);
            device.dwDevType = kind;
            if ((type == 0 || type == kind) && found(&device, context) == DIENUM_STOP) break;
        }
        return DI_OK;
    }
    HRESULT WINAPI GetDeviceStatus(REFGUID) override { return DI_OK; }
    HRESULT WINAPI RunControlPanel(HWND, DWORD) override { return DI_OK; }
    HRESULT WINAPI Initialize(HINSTANCE, DWORD) override { return DI_OK; }
};

HRESULT WINAPI no_DirectInputCreate(HINSTANCE, DWORD, void** out, void*) {
    static FakeDirectInput input;
    *out = &input;
    return DI_OK;
}

// ---- The one change to the program in memory ----
// At start the CD version measures the CPU clock between "cli" and "sti" (0x41d840). Windows NT forbids both, the
// process would end there. Answer with a fixed clock instead; the file stays as it is.
void skip_speed_measurement() {
    BYTE* code = reinterpret_cast<BYTE*>(0x41D840);
    const BYTE expected[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08, 0x53, 0x56, 0x57, 0xFA};
    DWORD old = 0;
    if (memcmp(code, expected, sizeof(expected)) != 0) fatal("unknown SlaveZero.exe");
    const BYTE fixed[] = {0xB8, 0x00, 0x65, 0xCD, 0x1D, 0xC3};  // mov eax, 500000000; ret
    if (!VirtualProtect(code, sizeof(fixed), PAGE_EXECUTE_READWRITE, &old)) fatal("cannot change the code");
    memcpy(code, fixed, sizeof(fixed));
    VirtualProtect(code, sizeof(fixed), old, &old);
}

// The script libraries seed the random numbers of an object with time() plus the address of the object, and the address
// differs from run to run. The one function that draws them (0x4048c0, float range(lo, hi, unsigned* seed)) numbers
// every new seed instead: a seed above RAND_MAX has not been used yet, after the first draw it is a result of rand().
volatile LONG g_seeds = 0;
__declspec(naked) void number_the_seed() {
    __asm {
        mov eax, [esp + 12]
        cmp dword ptr [eax], 7FFFh
        jbe draw
        mov ecx, 1
        lock xadd g_seeds, ecx
        mov [eax], ecx
    draw:
        push esi  // the first two instructions of the function, then on with the third
        mov esi, [esp + 10h]
        mov eax, 4048C5h
        jmp eax
    }
}

void fixed_random_seeds() {
    BYTE* code = reinterpret_cast<BYTE*>(0x4048C0);
    const BYTE expected[] = {0x56, 0x8B, 0x74, 0x24, 0x10};
    DWORD old = 0;
    if (memcmp(code, expected, sizeof(expected)) != 0) fatal("unknown SlaveZero.exe");
    if (!VirtualProtect(code, sizeof(expected), PAGE_EXECUTE_READWRITE, &old)) fatal("cannot change the code");
    code[0] = 0xE9;
    *reinterpret_cast<INT32*>(code + 1) = static_cast<INT32>(reinterpret_cast<BYTE*>(number_the_seed) - (code + 5));
    VirtualProtect(code, sizeof(expected), old, &old);
}

// `eye x y z` holds the camera at a place, where it looks stays the game's: UpdateCameraRegion (0x40bd60) asks for the
// camera (0x40cac0) before it looks up the region there, and the picture is drawn from the same numbers.
float g_eye[3];
bool g_eye_set = false;
float* __cdecl held_camera() {
    float* camera = reinterpret_cast<float*(__cdecl*)()>(0x40CAC0)();
    if (g_eye_set) memcpy(camera + 12, g_eye, sizeof(g_eye));
    return camera;
}

void hold_camera() {
    BYTE* call = reinterpret_cast<BYTE*>(0x40BD61);
    const BYTE expected[] = {0xE8, 0x5A, 0x0D, 0x00, 0x00};
    DWORD old = 0;
    if (memcmp(call, expected, sizeof(expected)) != 0) fatal("unknown SlaveZero.exe");
    if (!VirtualProtect(call, sizeof(expected), PAGE_EXECUTE_READWRITE, &old)) fatal("cannot change the code");
    *reinterpret_cast<INT32*>(call + 1) = static_cast<INT32>(reinterpret_cast<BYTE*>(held_camera) - (call + 5));
    VirtualProtect(call, sizeof(expected), old, &old);
}

// ---- Input from the scenario only ----
// The game only uses the distance the mouse moved. The offset keeps the pointer away from the screen edge, where the
// input library would wrap it around.
BOOL WINAPI my_GetCursorPos(POINT* out) {
    *out = {g_mouse.x + 100, g_mouse.y + 100};
    return TRUE;
}
SHORT WINAPI my_GetKeyState(int key) {
    return g_keys[key & 255] ? static_cast<SHORT>(0x8000) : 0;
}

BOOL CALLBACK first_window(HWND window, LPARAM out) {
    if (!IsWindowVisible(window)) return TRUE;
    *reinterpret_cast<HWND*>(out) = window;
    return FALSE;
}

void key_event(HWND window, int key, bool down) {
    g_keys[key & 255] = down;
    const LPARAM mouse = MAKELPARAM(g_mouse.x, g_mouse.y);
    if (key == VK_LBUTTON)
        PostMessageA(window, down ? WM_LBUTTONDOWN : WM_LBUTTONUP, down ? MK_LBUTTON : 0, mouse);
    else if (key == VK_RBUTTON)
        PostMessageA(window, down ? WM_RBUTTONDOWN : WM_RBUTTONUP, down ? MK_RBUTTON : 0, mouse);
    else {
        const LPARAM scan = static_cast<LPARAM>(MapVirtualKeyA(key, MAPVK_VK_TO_VSC)) << 16;
        PostMessageA(window, down ? WM_KEYDOWN : WM_KEYUP, key, down ? scan | 1 : scan | 0xC0000001);
    }
}

// Where the camera stood for a picture, so that the engine can be set to the same place. The camera of the CD version
// lies at 0x4e28c0 + index * 0x5c, the index at 0x4e28b8: a 4x4 matrix (columns right, up, forward; y up), then the
// position x, y, z (z up), its projection at 0x4e2a30 + index * 0xf8.
void log_camera(const char* name) {
    const int index = *reinterpret_cast<const int*>(0x4E28B8);
    if (index < 0 || index > 4) return;
    const float* c = reinterpret_cast<const float*>(0x4E28C0 + index * 0x5C);
    const float* p = reinterpret_cast<const float*>(0x4E2A30 + index * 0xF8);
    char line[512];
    int length = 0;
    for (int i = 0; i < 16; ++i) length += _snprintf(line + length, sizeof(line) - length, " %g", c[i]);
    logf("camera %s %g %g %g matrix%s", name, c[12], c[13], c[14], line);
    length = 0;
    for (int i = 0; i < 16; ++i) length += _snprintf(line + length, sizeof(line) - length, " %g", p[i]);
    logf("perspective %s%s", name, line);
}

// The picture of the game, never of the screen: read from the back buffer surface.
void take_picture(IDirectDrawSurface4* surface, const char* name) {
    DDSURFACEDESC2 description = {};
    description.dwSize = sizeof(description);
    if (FAILED(surface->GetSurfaceDesc(&description))) fatal("no size of the back buffer");
    const int width = description.dwWidth, height = description.dwHeight;
    HDC source = nullptr;
    if (FAILED(surface->GetDC(&source))) fatal("cannot read the back buffer");
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HDC copy = CreateCompatibleDC(source);
    HBITMAP bitmap = CreateDIBSection(source, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap) fatal("no bitmap");
    HGDIOBJ old = SelectObject(copy, bitmap);
    BitBlt(copy, 0, 0, width, height, source, 0, 0, SRCCOPY);
    GdiFlush();
    BITMAPFILEHEADER header = {};
    header.bfType = 0x4D42;
    header.bfOffBits = sizeof(header) + sizeof(info.bmiHeader);
    header.bfSize = header.bfOffBits + width * height * 4;
    char path[MAX_PATH + 80];
    wsprintfA(path, "%s\\%s.bmp", g_out, name);
    FILE* out = fopen(path, "wb");
    if (!out) fatal("cannot write the picture");
    fwrite(&header, sizeof(header), 1, out);
    fwrite(&info.bmiHeader, sizeof(info.bmiHeader), 1, out);
    fwrite(bits, 4, static_cast<size_t>(width) * height, out);
    fclose(out);
    SelectObject(copy, old);
    DeleteObject(bitmap);
    DeleteDC(copy);
    surface->ReleaseDC(source);
    logf("frame %ld: picture %s %dx%d", g_frame, name, width, height);
}

// Every pointer in a piece of the game's memory, as module and offset: a table of functions reads as addresses
// that can be looked up in the disassembly.
void log_pointers(unsigned address, int bytes) {
    for (int i = 0; i + 4 <= bytes; i += 4) {
        const unsigned value = *reinterpret_cast<const unsigned*>(address + i);
        HMODULE module = nullptr;
        if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                reinterpret_cast<LPCSTR>(value), &module))
            continue;
        char path[MAX_PATH] = {};
        real_module_path(module, path, MAX_PATH);
        const char* name = strrchr(path, '\\');
        logf("pointer +0x%03x %s 0x%x", i, name ? name + 1 : path, value - reinterpret_cast<unsigned>(module));
    }
}

// `send <number>` does what a trigger of the level does: BroadcastMessage (0x41d040) of message 0x3f9 with that number
// (word 2; the rest of the message is empty, the weather objects read no more of it).
void send_number(int number) {
    static int message[32];
    memset(message, 0, sizeof(message));
    message[2] = number;
    reinterpret_cast<void(__cdecl*)(int, int*)>(0x41D040)(0x3F9, message);
}

void run_scenario(IDirectDrawSurface4* back) {
    HWND window = nullptr;
    EnumThreadWindows(GetCurrentThreadId(), first_window, reinterpret_cast<LPARAM>(&window));
    for (int key = 0; key < 256; ++key)
        if (g_release[key] && g_frame >= g_release[key]) {
            g_release[key] = 0;
            key_event(window, key, false);
        }
    for (; g_next < g_steps.size() && g_steps[g_next].frame <= g_frame; ++g_next) {
        const Step& step = g_steps[g_next];
        const std::string command = step.command;
        const int key = atoi(step.argument) & 255;
        if (command != "shot") logf("frame %ld: %s %s", g_frame, step.command, step.argument);
        if (command == "eye") {
            if (sscanf(step.argument, "%f,%f,%f", &g_eye[0], &g_eye[1], &g_eye[2]) != 3) fatal("eye x,y,z");
            g_eye_set = true;
        } else if (command == "send") {
            send_number(atoi(step.argument));
        } else if (command == "peek") {
            logf("peek %s %d", step.argument, *reinterpret_cast<const int*>(strtoul(step.argument, nullptr, 16)));
        } else if (command == "track") {
            g_track = step.argument;
        } else if (command == "shot") {
            take_picture(back, step.argument);
            log_camera(step.argument);
        } else if (command == "pointers") {
            log_pointers(strtoul(step.argument, nullptr, 16), step.y);
        } else if (command == "move") {
            g_mouse.x = step.x;
            g_mouse.y = step.y;
            PostMessageA(window, WM_MOUSEMOVE, 0, MAKELPARAM(step.x, step.y));
        } else if (command == "key" || command == "click") {
            const int button = command == "click" ? VK_LBUTTON : key;
            key_event(window, button, true);
            g_release[button] = g_frame + kTapFrames;
        } else if (command == "down" || command == "up") {
            key_event(window, key, command == "down");
        } else if (command == "quit") {
            logf("done after %ld frames", g_frame);
            ExitProcess(0);
        } else {
            fatal("unknown command in the scenario");
        }
    }
    // One line of camera per frame: the player is followed by it, so this measures speeds and jumps.
    if (!g_track.empty()) {
        char name[96];
        _snprintf(name, sizeof(name), "%s-%ld", g_track.c_str(), g_frame);
        log_camera(name);
    }
}

// The call that would show the frame. Nothing is drawn to any screen.
char __cdecl show_frame(void* context) {
    // Layout of d3d.dll of the CD version: context+0x0c -> private data, +0x12c -> back buffer.
    BYTE* data = *reinterpret_cast<BYTE**>(static_cast<BYTE*>(context) + 0x0C);
    auto* back = *reinterpret_cast<IDirectDrawSurface4**>(data + 0x12C);
    ++g_frame;
    sound_frame();
    InterlockedExchange(&g_spins, 0);
    if (g_frame == 1) logf("first frame");
    if (g_frame % 300 == 0) logf("frame %ld", g_frame);
    run_scenario(back);
    return 1;
}

// Scenario: one step per line, "<frame> <command> [arguments]". Other lines are ignored here.
void load_scenario(const char* path) {
    FILE* file = fopen(path, "r");
    if (!file) fatal("no scenario");
    char line[256];
    while (fgets(line, sizeof(line), file)) {
        Step step = {};
        char second[64] = {};
        if (sscanf(line, "%ld %15s %63s %63s", &step.frame, step.command, step.argument, second) < 2) continue;
        step.x = atoi(step.argument);
        step.y = atoi(second);
        g_steps.push_back(step);
    }
    fclose(file);
}

void setup() {
    GetModuleFileNameA(nullptr, g_dir, MAX_PATH);
    *(strrchr(g_dir, '\\') + 1) = 0;
    char scenario[MAX_PATH] = {};
    if (!GetEnvironmentVariableA("ORACLE_OUT", g_out, MAX_PATH) ||
        !GetEnvironmentVariableA("ORACLE_SCENARIO", scenario, MAX_PATH))
        TerminateProcess(GetCurrentProcess(), 96);  // only the runner starts this
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    load_scenario(scenario);
    AddVectoredExceptionHandler(1, on_crash);
    skip_speed_measurement();
    fixed_random_seeds();
    hold_camera();

    replace("d3d.dll", "hwAPI_ShowViewSurface", show_frame);
    replace("user32.dll", "MessageBoxA", no_MessageBoxA);
    replace("user32.dll", "MessageBeep", no_MessageBeep);
    replace("user32.dll", "ChangeDisplaySettingsA", no_ChangeDisplaySettings);
    replace("user32.dll", "ChangeDisplaySettingsW", no_ChangeDisplaySettings);
    replace("user32.dll", "ChangeDisplaySettingsExA", no_ChangeDisplaySettingsEx);
    replace("user32.dll", "ChangeDisplaySettingsExW", no_ChangeDisplaySettingsEx);
    replace("user32.dll", "ClipCursor", no_ClipCursor);
    replace("user32.dll", "SetCursorPos", no_SetCursorPos);
    replace("user32.dll", "SetForegroundWindow", no_SetForegroundWindow);
    replace("user32.dll", "GetCursorPos", my_GetCursorPos);
    replace("user32.dll", "GetAsyncKeyState", my_GetKeyState);
    replace("user32.dll", "GetKeyState", my_GetKeyState);
    replace("winmm.dll", "PlaySoundA", no_PlaySound);
    replace("winmm.dll", "waveOutOpen", no_waveOutOpen);
    replace("winmm.dll", "mciSendStringA", no_mciSendString);
    replace("dsound.dll", "DirectSoundCreate", fake_DirectSoundCreate);
    replace("dinput.dll", "DirectInputCreateA", no_DirectInputCreate);
    replace("kernel32.dll", "GetModuleFileNameA", my_GetModuleFileNameA);
    replace("kernel32.dll", "GetTickCount", my_GetTickCount);
    replace("winmm.dll", "timeGetTime", my_timeGetTime);
    replace("kernel32.dll", "QueryPerformanceCounter", my_QueryPerformanceCounter);
    replace("msvcrt.dll", "time", my_time);
    sound_setup(g_out, &g_frame);
    logf("locks set, %u steps", static_cast<unsigned>(g_steps.size()));
}

}  // namespace

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) setup();
    return TRUE;
}
