// Zumiez - audio mixer + OpenSL ES output. See audio.h.
#include "audio.h"
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <algorithm>

#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wall"
#pragma clang diagnostic ignored "-Wextra"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif
#include "third_party/stb_vorbis.c"
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#ifdef __ANDROID__
#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>
#endif

namespace audio {
namespace {

struct Clip { std::string name; std::vector<int16_t> pcm; int ch = 1, rate = 44100, frames = 0; };

struct Voice {
    bool active = false, loop = false, stopping = false;
    int clip = -1; Bus bus = B_SFX; uint16_t gen = 0;
    double pos = 0;                         // frames into the clip
    float gain = 0, pan = 0, pitch = 1;     // targets
    float cg = 0, cp = 0, cpi = 1;          // current (smoothed)
    float fade = 1, fadeStep = 0;           // stop fade-out
    bool fresh = true;
};

constexpr int kVoices = 64;
constexpr int kMaxClips = 1024;
std::mutex mtx;
Clip* clips[kMaxClips];
std::atomic<int> nClips{ 0 };
Voice voices[kVoices];
float busGain[B_N] = { 1, 1, 1, 1, 1 };
float master = 1.f, muffle = 0.f, muffleCur = 0.f;
float lpA[2] = { 0, 0 }, lpB[2] = { 0, 0 };   // two one-pole stages per channel
bool paused = false;
std::vector<float> accM, accC;               // muffled / clear sums

inline uint32_t Handle(int i, uint16_t gen) { return ((uint32_t)gen << 8) | (uint32_t)(i + 1); }
inline Voice* Get(uint32_t h)
{
    if (!h) return nullptr;
    const int i = (int)(h & 0xff) - 1; const uint16_t gen = (uint16_t)(h >> 8);
    if (i < 0 || i >= kVoices || !voices[i].active || voices[i].gen != gen) return nullptr;
    return &voices[i];
}

} // namespace

int LoadClip(const std::string& name, const uint8_t* ogg, size_t n)
{
    int ch = 0, rate = 0; short* out = nullptr;
    const int frames = stb_vorbis_decode_memory(ogg, (int)n, &ch, &rate, &out);
    if (frames <= 0 || !out) return -1;
    Clip* c = new Clip;
    c->name = name; c->ch = ch; c->rate = rate; c->frames = frames;
    c->pcm.assign(out, out + (size_t)frames * ch);
    std::free(out);
    std::lock_guard<std::mutex> lk(mtx);
    const int id = nClips.load();
    if (id >= kMaxClips) { delete c; return -1; }
    clips[id] = c;
    nClips.store(id + 1);
    return id;
}

int Find(const std::string& name)
{
    const int n = nClips.load();
    for (int i = 0; i < n; ++i) if (clips[i]->name == name) return i;
    return -1;
}
int ClipCount() { return nClips.load(); }
float ClipLength(int c) { return c >= 0 && c < nClips.load() ? (float)clips[c]->frames / clips[c]->rate : 0.f; }

uint32_t Play(int clip, Bus bus, float gain, float pan, float pitch, bool loop, float startSec)
{
    if (clip < 0 || clip >= nClips.load() || gain <= 0.0001f) return 0;
    std::lock_guard<std::mutex> lk(mtx);
    int best = -1; float quiet = 1e9f;
    for (int i = 0; i < kVoices; ++i) {
        if (!voices[i].active) { best = i; break; }
        // all busy: steal the quietest one-shot
        if (!voices[i].loop && voices[i].cg * voices[i].fade < quiet) { quiet = voices[i].cg * voices[i].fade; best = i; }
    }
    if (best < 0) return 0;
    Voice& v = voices[best];
    const uint16_t gen = (uint16_t)(v.gen + 1);
    v = Voice();
    v.gen = gen ? gen : 1; v.active = true; v.clip = clip; v.bus = bus; v.loop = loop;
    v.gain = v.cg = gain; v.pan = v.cp = pan; v.pitch = v.cpi = pitch;
    v.pos = std::fmod((double)startSec * clips[clip]->rate, (double)clips[clip]->frames);
    return Handle(best, v.gen);
}

void Set(uint32_t h, float gain, float pan, float pitch)
{
    std::lock_guard<std::mutex> lk(mtx);
    if (Voice* v = Get(h)) { v->gain = gain; v->pan = pan; v->pitch = pitch; }
}

void Stop(uint32_t h, float fadeSec)
{
    std::lock_guard<std::mutex> lk(mtx);
    if (Voice* v = Get(h)) { v->stopping = true; v->fadeStep = 1.f / std::max(1.f, fadeSec * kRate); }
}

bool Playing(uint32_t h) { std::lock_guard<std::mutex> lk(mtx); return Get(h) != nullptr; }

float Position(uint32_t h)
{
    std::lock_guard<std::mutex> lk(mtx);
    const Voice* v = Get(h);
    return v ? (float)(v->pos / clips[v->clip]->rate) : -1.f;
}

void SetBusGain(Bus b, float g) { std::lock_guard<std::mutex> lk(mtx); busGain[b] = g; }
void SetMaster(float g) { std::lock_guard<std::mutex> lk(mtx); master = g; }
void SetMuffle(float a) { std::lock_guard<std::mutex> lk(mtx); muffle = std::min(1.f, std::max(0.f, a)); }
void SetPaused(bool p) { std::lock_guard<std::mutex> lk(mtx); paused = p; }

void Mix(int16_t* out, int frames)
{
    std::lock_guard<std::mutex> lk(mtx);
    if ((int)accM.size() < frames * 2) { accM.resize(frames * 2); accC.resize(frames * 2); }
    std::fill(accM.begin(), accM.begin() + frames * 2, 0.f);
    std::fill(accC.begin(), accC.begin() + frames * 2, 0.f);
    if (paused) { std::memset(out, 0, sizeof(int16_t) * frames * 2); return; }
    const float invN = 1.f / frames;
    for (Voice& v : voices) {
        if (!v.active) continue;
        const Clip& c = *clips[v.clip];
        float* acc = (v.bus == B_UI || v.bus == B_UNDER) ? accC.data() : accM.data();
        const float bg = busGain[v.bus];
        // ramp gain / pan / pitch over this block (fresh voices start at their target)
        const float g0 = v.cg, g1 = v.gain, p0 = v.cp, p1 = v.pan;
        const float pi0 = v.cpi, pi1 = v.pitch;
        const double baseStep = (double)c.rate / kRate;
        const int16_t* s = c.pcm.data();
        const int nf = c.frames;
        for (int i = 0; i < frames; ++i) {
            const float u = (i + 1) * invN;
            const float g = (g0 + (g1 - g0) * u) * bg * v.fade;
            const float pan = std::max(-1.f, std::min(1.f, p0 + (p1 - p0) * u));
            int i0 = (int)v.pos; const float fr = (float)(v.pos - i0);
            int i1 = i0 + 1; if (i1 >= nf) i1 = v.loop ? 0 : nf - 1;
            float l, r;
            if (c.ch == 1) {
                const float x = (s[i0] + (s[i1] - s[i0]) * fr) * (1.f / 32768.f);
                const float a = (pan + 1.f) * 0.78539816f;          // constant power, centre = unity
                l = x * std::cos(a) * 1.41421356f; r = x * std::sin(a) * 1.41421356f;
            } else {
                l = (s[i0 * 2] + (s[i1 * 2] - s[i0 * 2]) * fr) * (1.f / 32768.f);
                r = (s[i0 * 2 + 1] + (s[i1 * 2 + 1] - s[i0 * 2 + 1]) * fr) * (1.f / 32768.f);
                if (pan > 0) l *= 1.f - pan * 0.8f; else r *= 1.f + pan * 0.8f;   // balance
            }
            acc[i * 2] += l * g; acc[i * 2 + 1] += r * g;
            if (v.stopping) { v.fade -= v.fadeStep; if (v.fade <= 0) { v.active = false; break; } }
            v.pos += baseStep * (pi0 + (pi1 - pi0) * u);
            if (v.pos >= nf) { if (v.loop) v.pos -= nf; else { v.active = false; break; } }
        }
        v.cg = g1; v.cp = p1; v.cpi = pi1;
    }
    // underwater: two one-pole low-pass stages, cutoff glides from open (18 kHz) to ~450 Hz
    muffleCur += (muffle - muffleCur) * std::min(1.f, frames / 4800.f);
    const float fc = 18000.f * std::pow(450.f / 18000.f, muffleCur);
    const float k = 1.f - std::exp(-2.f * 3.14159265f * fc / kRate);
    for (int i = 0; i < frames; ++i) {
        for (int ch = 0; ch < 2; ++ch) {
            float x = accM[i * 2 + ch];
            lpA[ch] += (x - lpA[ch]) * k; lpB[ch] += (lpA[ch] - lpB[ch]) * k;
            x = (muffleCur > 0.002f ? lpB[ch] : x) + accC[i * 2 + ch];
            x *= master;
            x = x / (1.f + std::fabs(x) * 0.35f) * 1.35f;               // gentle soft clip
            x = std::max(-1.f, std::min(1.f, x));
            out[i * 2 + ch] = (int16_t)(x * 32000.f);
        }
    }
}

// ----------------------------------------------------------------------------------------------------- OpenSL ES
#ifdef __ANDROID__
namespace {
SLObjectItf slEngineObj = nullptr, slMixObj = nullptr, slPlayerObj = nullptr;
SLEngineItf slEngine = nullptr; SLPlayItf slPlay = nullptr; SLAndroidSimpleBufferQueueItf slQueue = nullptr;
constexpr int kBufFrames = 960;   // 20 ms
int16_t slBuf[2][kBufFrames * 2]; int slCur = 0;

void OnBuffer(SLAndroidSimpleBufferQueueItf q, void*)
{
    Mix(slBuf[slCur], kBufFrames);
    (*q)->Enqueue(q, slBuf[slCur], sizeof(slBuf[0]));
    slCur ^= 1;
}
} // namespace

bool StartDevice()
{
    if (slPlayerObj) { (*slPlay)->SetPlayState(slPlay, SL_PLAYSTATE_PLAYING); return true; }
    if (slCreateEngine(&slEngineObj, 0, nullptr, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) return false;
    (*slEngineObj)->Realize(slEngineObj, SL_BOOLEAN_FALSE);
    (*slEngineObj)->GetInterface(slEngineObj, SL_IID_ENGINE, &slEngine);
    (*slEngine)->CreateOutputMix(slEngine, &slMixObj, 0, nullptr, nullptr);
    (*slMixObj)->Realize(slMixObj, SL_BOOLEAN_FALSE);
    SLDataLocator_AndroidSimpleBufferQueue loc = { SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE, 2 };
    SLDataFormat_PCM fmt = { SL_DATAFORMAT_PCM, 2, SL_SAMPLINGRATE_48, SL_PCMSAMPLEFORMAT_FIXED_16, SL_PCMSAMPLEFORMAT_FIXED_16,
                             SL_SPEAKER_FRONT_LEFT | SL_SPEAKER_FRONT_RIGHT, SL_BYTEORDER_LITTLEENDIAN };
    SLDataSource src = { &loc, &fmt };
    SLDataLocator_OutputMix outLoc = { SL_DATALOCATOR_OUTPUTMIX, slMixObj };
    SLDataSink sink = { &outLoc, nullptr };
    const SLInterfaceID ids[] = { SL_IID_BUFFERQUEUE };
    const SLboolean req[] = { SL_BOOLEAN_TRUE };
    if ((*slEngine)->CreateAudioPlayer(slEngine, &slPlayerObj, &src, &sink, 1, ids, req) != SL_RESULT_SUCCESS) return false;
    (*slPlayerObj)->Realize(slPlayerObj, SL_BOOLEAN_FALSE);
    (*slPlayerObj)->GetInterface(slPlayerObj, SL_IID_PLAY, &slPlay);
    (*slPlayerObj)->GetInterface(slPlayerObj, SL_IID_BUFFERQUEUE, &slQueue);
    (*slQueue)->RegisterCallback(slQueue, OnBuffer, nullptr);
    std::memset(slBuf, 0, sizeof slBuf);
    (*slQueue)->Enqueue(slQueue, slBuf[0], sizeof(slBuf[0]));
    (*slQueue)->Enqueue(slQueue, slBuf[1], sizeof(slBuf[1]));
    (*slPlay)->SetPlayState(slPlay, SL_PLAYSTATE_PLAYING);
    return true;
}

void StopDevice()
{
    if (slPlay) (*slPlay)->SetPlayState(slPlay, SL_PLAYSTATE_PAUSED);
}
#else
bool StartDevice() { return true; }
void StopDevice() {}
#endif

} // namespace audio
