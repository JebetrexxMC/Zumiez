// Zumiez - audio: a small software mixer (48 kHz stereo) with buses, looping voices, smooth gain / pan / pitch,
// an underwater low-pass and Ogg Vorbis clips (stb_vorbis). On Android it plays through OpenSL ES; on the desktop
// test harness Mix() is pulled directly (and can be written to a WAV file).
#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

namespace audio {

enum Bus { B_AMB = 0, B_SFX, B_VOICE, B_UI, B_UNDER, B_N };   // B_UNDER: underwater ambience (never muffled)

constexpr int kRate = 48000;

// clips: decoded once (from memory holding an .ogg file); returns the clip id or -1
int LoadClip(const std::string& name, const uint8_t* ogg, size_t n);
int Find(const std::string& name);                           // -1 if missing
int ClipCount();
float ClipLength(int clip);                                   // seconds

// voices: handle 0 = none. Gains are linear; pan -1 (left) .. 1 (right); pitch 1 = original speed.
uint32_t Play(int clip, Bus bus, float gain, float pan = 0.f, float pitch = 1.f, bool loop = false, float startSec = 0.f);
void Set(uint32_t h, float gain, float pan, float pitch = 1.f);   // smoothed in the mixer (no clicks)
void Stop(uint32_t h, float fadeSec = 0.05f);
bool Playing(uint32_t h);
float Position(uint32_t h);                                   // seconds into the clip (-1 if not playing)

void SetBusGain(Bus b, float g);
void SetMaster(float g);
void SetMuffle(float amount);                                 // 0 clear .. 1 fully under water (low-pass ~450 Hz)
void SetPaused(bool p);

void Mix(int16_t* out, int frames);                           // interleaved stereo

bool StartDevice();                                           // Android: OpenSL ES output (no-op elsewhere)
void StopDevice();

} // namespace audio
