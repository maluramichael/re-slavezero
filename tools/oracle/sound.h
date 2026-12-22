// The sound of the original, written down instead of played (docs/oracle.md, "Sound log").
#pragma once
#include <windows.h>

// `out` is the folder of the run; the log is sounds.log in it. `frame` points at the frame counter.
void sound_setup(const char* out, const long* frame);
// One frame of game time has passed: the silent buffers play on.
void sound_frame();
// Takes the place of DirectSoundCreate. Nothing it returns can be heard: it never opens a device.
HRESULT WINAPI fake_DirectSoundCreate(const GUID* device, void** out, void* outer);
