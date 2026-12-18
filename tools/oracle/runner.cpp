// runner.exe <game folder> <oracle.dll> <seconds>
// Starts the original on its own desktop, so no window, focus or input of it can reach the user, and loads oracle.dll
// before the game runs. Scenario and output folder come from the environment (ORACLE_SCENARIO, ORACLE_OUT).
// A watchdog on the visible desktop ends the game at the first window, focus, display mode change or sound session.
// Exit code: 0 the game ended by itself, 1 watchdog, 2 start failed, 4 time limit or the game failed.
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>

#include <audiopolicy.h>
#include <mmdeviceapi.h>

#include <cstdio>
#include <cstdlib>
#include <string>

namespace {

constexpr char kDesktop[] = "re-slavezero-oracle";

DWORD g_pid = 0;
HANDLE g_job = nullptr;
HDESK g_desktop = nullptr;
volatile LONG g_done = 0;
volatile LONG g_violation = 0;

int fail(const char* what) {
    printf("error: %s (%lu)\n", what, GetLastError());
    return 2;
}

void violation(const char* why) {
    InterlockedExchange(&g_violation, 1);
    TerminateJobObject(g_job, 99);
    printf("VIOLATION, game ended: %s\n", why);
}

BOOL CALLBACK find_game(HWND window, LPARAM out) {
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid == g_pid) *reinterpret_cast<HWND*>(out) = window;
    return TRUE;
}

bool has_sound_session(IMMDeviceEnumerator* devices_of) {
    IMMDeviceCollection* devices = nullptr;
    if (FAILED(devices_of->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &devices))) return false;
    bool found = false;
    UINT count = 0;
    devices->GetCount(&count);
    for (UINT i = 0; i < count && !found; ++i) {
        IMMDevice* device = nullptr;
        if (FAILED(devices->Item(i, &device))) continue;
        IAudioSessionManager2* manager = nullptr;
        IAudioSessionEnumerator* sessions = nullptr;
        if (SUCCEEDED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr,
                                       reinterpret_cast<void**>(&manager))) &&
            SUCCEEDED(manager->GetSessionEnumerator(&sessions))) {
            int n = 0;
            sessions->GetCount(&n);
            for (int k = 0; k < n; ++k) {
                IAudioSessionControl* control = nullptr;
                IAudioSessionControl2* control2 = nullptr;
                if (FAILED(sessions->GetSession(k, &control))) continue;
                DWORD pid = 0;
                if (SUCCEEDED(control->QueryInterface(__uuidof(IAudioSessionControl2),
                                                      reinterpret_cast<void**>(&control2)))) {
                    if (SUCCEEDED(control2->GetProcessId(&pid)) && pid == g_pid) found = true;
                    control2->Release();
                }
                control->Release();
            }
            sessions->Release();
        }
        if (manager) manager->Release();
        device->Release();
    }
    devices->Release();
    return found;
}

DEVMODEA display_mode() {
    DEVMODEA mode = {};
    mode.dmSize = sizeof(mode);
    EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &mode);
    return mode;
}

DWORD WINAPI watchdog(LPVOID) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* devices = nullptr;
    CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
                     reinterpret_cast<void**>(&devices));
    if (!devices) violation("cannot check for sound");
    const DEVMODEA before = display_mode();
    for (long round = 0; !g_done; ++round) {
        HWND found = nullptr;
        EnumWindows(find_game, reinterpret_cast<LPARAM>(&found));
        if (found) violation("window of the game on the visible desktop");
        DWORD foreground = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &foreground);
        if (foreground == g_pid) violation("game in the foreground");
        const DEVMODEA now = display_mode();
        if (now.dmPelsWidth != before.dmPelsWidth || now.dmPelsHeight != before.dmPelsHeight)
            violation("display mode changed");
        if (devices && round % 5 == 0 && has_sound_session(devices)) violation("sound session of the game");
        Sleep(50);
    }
    if (devices) devices->Release();
    CoUninitialize();
    return 0;
}

// The game waits for messages while it thinks it is inactive; on a hidden desktop nobody activates it.
BOOL CALLBACK activate(HWND window, LPARAM) {
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid == g_pid && IsWindowVisible(window)) {
        PostMessageA(window, WM_ACTIVATEAPP, TRUE, 0);
        PostMessageA(window, WM_ACTIVATE, WA_ACTIVE, 0);
        PostMessageA(window, WM_SETFOCUS, 0, 0);
    }
    return TRUE;
}

// What the hidden desktop shows when a run does not end by itself.
BOOL CALLBACK describe(HWND window, LPARAM) {
    char class_name[64] = {}, text[256] = {};
    GetClassNameA(window, class_name, sizeof(class_name));
    SendMessageTimeoutA(window, WM_GETTEXT, sizeof(text), reinterpret_cast<LPARAM>(text), SMTO_ABORTIFHUNG, 200,
                        nullptr);
    RECT area = {};
    GetClientRect(window, &area);
    printf("  window %s \"%s\" visible %d, %ldx%ld\n", class_name, text, IsWindowVisible(window) != 0, area.right,
           area.bottom);
    if (!strcmp(class_name, "#32770")) EnumChildWindows(window, describe, 0);
    return TRUE;
}

bool load_into(HANDLE process, const char* dll) {
    const SIZE_T size = strlen(dll) + 1;
    void* remote = VirtualAllocEx(process, nullptr, size, MEM_COMMIT, PAGE_READWRITE);
    if (!remote || !WriteProcessMemory(process, remote, dll, size, nullptr)) return false;
    auto load =
        reinterpret_cast<LPTHREAD_START_ROUTINE>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "LoadLibraryA"));
    HANDLE thread = CreateRemoteThread(process, nullptr, 0, load, remote, 0, nullptr);
    if (!thread) return false;
    DWORD module = 0;
    const bool ok = WaitForSingleObject(thread, 20000) == WAIT_OBJECT_0 && GetExitCodeThread(thread, &module);
    CloseHandle(thread);
    return ok && module != 0;
}

}  // namespace

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 4) return fail("usage: runner <game folder> <oracle.dll> <seconds>");
    const std::string folder = argv[1];
    const DWORD limit = static_cast<DWORD>(atoi(argv[3])) * 1000;

    HANDLE once = CreateMutexA(nullptr, TRUE, "Local\\re-slavezero-oracle");
    if (!once || GetLastError() == ERROR_ALREADY_EXISTS) return fail("another run is active");
    g_desktop = CreateDesktopA(kDesktop, nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!g_desktop) return fail("CreateDesktop");

    g_job = CreateJobObjectA(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION memory = {};
    memory.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_PROCESS_MEMORY | JOB_OBJECT_LIMIT_JOB_MEMORY |
                                              JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_ACTIVE_PROCESS |
                                              JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;
    memory.BasicLimitInformation.ActiveProcessLimit = 1;
    memory.ProcessMemoryLimit = memory.JobMemoryLimit = 1536u * 1024u * 1024u;
    if (!SetInformationJobObject(g_job, JobObjectExtendedLimitInformation, &memory, sizeof(memory)))
        return fail("job limit");

    std::string exe = folder + "\\SlaveZero.exe";
    std::string command = "\"" + exe + "\"";
    std::string desktop = std::string("WinSta0\\") + kDesktop;
    STARTUPINFOA startup = {sizeof(startup)};
    startup.lpDesktop = &desktop[0];
    startup.dwFlags = STARTF_USESHOWWINDOW | STARTF_FORCEOFFFEEDBACK;
    startup.wShowWindow = SW_SHOWNOACTIVATE;
    PROCESS_INFORMATION process = {};
    if (!CreateProcessA(exe.c_str(), &command[0], nullptr, nullptr, FALSE,
                        CREATE_SUSPENDED | BELOW_NORMAL_PRIORITY_CLASS, nullptr, folder.c_str(), &startup, &process))
        return fail("CreateProcess");
    if (!AssignProcessToJobObject(g_job, process.hProcess)) {
        TerminateProcess(process.hProcess, 98);
        return fail("AssignProcessToJobObject");
    }
    g_pid = process.dwProcessId;
    HANDLE dog = CreateThread(nullptr, 0, watchdog, nullptr, 0, nullptr);
    if (!load_into(process.hProcess, argv[2])) {
        TerminateJobObject(g_job, 98);
        return fail("cannot load oracle.dll into the game");
    }
    ResumeThread(process.hThread);

    const DWORD start = GetTickCount();
    bool ended = false;
    while (!ended && GetTickCount() - start < limit) {
        ended = WaitForSingleObject(process.hProcess, 500) == WAIT_OBJECT_0;
        if (!ended && GetTickCount() - start < 15000) EnumDesktopWindows(g_desktop, activate, 0);
    }
    DWORD code = 1;
    if (ended)
        GetExitCodeProcess(process.hProcess, &code);
    else {
        EnumDesktopWindows(g_desktop, describe, 0);
        TerminateJobObject(g_job, 0);
    }
    WaitForSingleObject(process.hProcess, 5000);
    InterlockedExchange(&g_done, 1);
    WaitForSingleObject(dog, 5000);
    printf("game %s after %lu s, exit code %lu (0x%lx)\n", ended ? "ended" : "stopped at the time limit",
           (GetTickCount() - start) / 1000, code, code);
    CloseHandle(g_job);
    CloseDesktop(g_desktop);
    if (g_violation) return 1;
    return ended && code == 0 ? 0 : 4;
}
