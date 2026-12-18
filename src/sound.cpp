#include "sound.h"

#if defined(ARDUINO)
#include <M5Cardputer.h>
#elif defined(RUSH_DESKTOP)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#include <atomic>
#endif

#if defined(ARDUINO) || defined(RUSH_DESKTOP)
namespace {
#if defined(ARDUINO)
constexpr uint8_t motorChannel = 0;
constexpr uint8_t cueChannel = 1;
#endif
constexpr int sampleRate = 8000;

// One unsigned cycle with harmonics audible on the Cardputer's small speaker.
constexpr uint8_t motorWave[] = {
    128, 170, 195, 197, 182, 168, 164, 171, 179, 177, 162, 140, 120, 110, 109, 117,
    128, 139, 147, 146, 136, 116,  94,  79,  77,  85,  92,  88,  74,  59,  61,  86
};

// Render the jingles at compile time. playRaw keeps the pointer while mixing.
template<int N>
struct Clip {
    int8_t pcm[N];
#if defined(ARDUINO)
    void play() const {
        M5Cardputer.Speaker.playRaw(pcm, N, sampleRate, false, 1, cueChannel, true);
    }
#endif
};

template<int noteMs, int count>
constexpr auto phrase(const int (&notes)[count], int sweepHz = 0, int noisePct = 0) {
    constexpr int length = noteMs * (sampleRate / 1000);
    Clip<length * count> clip{};
    uint32_t seed = 751;
    int noise = 0;
    for (int k = 0; k < count; ++k) {
        int phase = 0;
        for (int i = 0; i < length; ++i) {
            phase = (phase + notes[k] + sweepHz * i / length) % sampleRate;
            const int ramp = phase < sampleRate / 2 ? phase : sampleRate - phase;
            const int triangle = ramp * 400 / sampleRate - 100;
            seed = seed * 1664525u + 1013904223u;
            noise = (noise + int(seed >> 24) - 128) / 2;
            int value = (triangle * (100 - noisePct) + noise * noisePct) / 100;
            // Short attack and a longer release avoid hard edges between notes.
            if (i < 24) value = value * i / 24;
            const int tail = length - 1 - i;
            if (tail < length / 2) value = value * tail / (length / 2);
            clip.pcm[k * length + i] = int8_t(value);
        }
    }
    return clip;
}

constexpr auto cueTick    = phrase<86>({660});
constexpr auto cueGo      = phrase<225>({1320});
constexpr auto cueCrash   = phrase<190>({290}, -210, 72);
constexpr auto cueBoost   = phrase<210>({380}, 1050, 14);
constexpr auto cueLap     = phrase<88>({784, 1047, 1319});
constexpr auto cueFinish  = phrase<123>({523, 659, 784, 1047, 1319, 1568});
constexpr auto cueSelect  = phrase<42>({880, 1175});
}  // namespace
#endif

#if defined(ARDUINO)
namespace {
bool ready = false;
bool silent = false;
uint32_t lastUpdate = 0;
int motorHz = 0;
int motorLevel = 0;

int approach(int current, int target, int step) {
    if (target > current + step) return current + step;
    if (target < current - step) return current - step;
    return target;
}
}  // namespace

void soundBegin() {
    auto& speaker = M5Cardputer.Speaker;
    ready = speaker.isEnabled() && speaker.begin();
    if (!ready) return;
    speaker.setVolume(64);
    speaker.setChannelVolume(motorChannel, 0);
    speaker.setChannelVolume(cueChannel, 240);
}

void soundCue(SoundCue cue) {
    if (!ready || silent) return;
    switch (cue) {
        case SoundCue::Tick:   cueTick.play();   break;
        case SoundCue::Go:     cueGo.play();     break;
        case SoundCue::Crash:  cueCrash.play();  break;
        case SoundCue::Boost:  cueBoost.play();  break;
        case SoundCue::Lap:    cueLap.play();    break;
        case SoundCue::Finish: cueFinish.play(); break;
        case SoundCue::Select: cueSelect.play(); break;
    }
}

void soundUpdate(uint32_t nowMs, float speed01, bool racing, bool muted) {
    if (!ready) return;
    auto& speaker = M5Cardputer.Speaker;
    if (muted && !silent) {
        speaker.stop(motorChannel);
        speaker.stop(cueChannel);
        motorHz = motorLevel = 0;
    }
    silent = muted;
    if (silent || (!racing && !motorHz)) return;

    const uint32_t dt = nowMs - lastUpdate;
    if (motorHz && dt < 16) return;
    lastUpdate = nowMs;
    const float speed = speed01 < 0 ? 0 : speed01 > 1 ? 1 : speed01;
    const int level = racing ? 94 + int(30 * speed) : 0;
    motorLevel = approach(motorLevel, level, 40);
    speaker.setChannelVolume(motorChannel, motorLevel);
    if (!motorLevel) {
        speaker.stop(motorChannel);
        motorHz = 0;
        return;
    }
    if (!racing) return;

    const int target = 104 + int(207 * speed);
    const int delta = target - motorHz;
    if (delta > -2 && delta < 2) return;
    const int pitch = motorHz ? approach(motorHz, target, 14) : target;
    // M5Unified preserves phase when tone() reuses the same waveform pointer.
    if (speaker.tone(pitch, UINT32_MAX, motorChannel, true, motorWave, sizeof(motorWave))) {
        motorHz = pitch;
    }
}

#elif defined(RUSH_DESKTOP)
namespace {
// One WinMM stream mixes the same waveform and cues as the device. Refill
// four 12.5 ms buffers from completion events independently of the LCD clock.
constexpr int rate = sampleRate * 2, frames = rate / 80;
struct Voice {
    const int8_t* data;
    int size;
    template<int N> constexpr Voice(const Clip<N>& clip) : data(clip.pcm), size(N) {}
};
constexpr Voice bank[] = {cueTick, cueGo, cueCrash, cueBoost, cueLap, cueFinish, cueSelect};
static_assert(sizeof(bank) / sizeof(bank[0]) == unsigned(SoundCue::Select) + 1);

struct Mixer {
    uint32_t phase = 0;
    float hz = 104, level = 0;
    const Voice* cue = nullptr;
    int pos = 0;
    void render(int16_t* samples, int target) {
        // Keep phase continuous across blocks, with a short pitch glide and
        // a softer start/stop envelope for pause and finish transitions.
        const float gain = target ? 29.0f + (target - 104) * 0.05f : 0;
        for (int i = 0; i < frames; ++i) {
            if (target) hz += (target - hz) * 0.003f;
            level += (gain - level) * 0.008f;
            phase += uint32_t(hz * (4294967296.0f / rate));
            const int n = phase >> 27;
            const float t = ((phase >> 19) & 255) / 256.0f;
            const int a = motorWave[n], b = motorWave[(n + 1) & 31];
            int sample = int((a - 128 + (b - a) * t) * level);
            if (cue) {
                const int j = pos >> 1;
                const int next = (pos & 1) && j + 1 < cue->size ? j + 1 : j;
                sample += 42 * (cue->data[j] + cue->data[next]);
                if (++pos == cue->size * 2) cue = nullptr;
            }
            samples[i] = int16_t(sample);
        }
        if (!target && level < 0.01f) level = 0;
    }
};

struct Output {
    HWAVEOUT device{};
    HANDLE wake{}, thread{};
    struct Block {
        WAVEHDR header{};
        int16_t pcm[frames]{};
    } blocks[4]{};
    // The game thread only publishes controls. The audio thread owns every
    // in-flight buffer, including during a mute or focus change.
    std::atomic<int> motor{0};  // negative = muted, zero = engine idle/off
    std::atomic<const Voice*> pending{nullptr};
    std::atomic<bool> stopping{false};

    static DWORD WINAPI run(void* context) {
        auto& out = *static_cast<Output*>(context);
        Mixer mix;
        bool muted = false;
        while (WaitForSingleObject(out.wake, INFINITE) == WAIT_OBJECT_0) {
            if (out.stopping.load()) break;
            const int target = out.motor.load();
            if (target < 0) {
                if (!muted) waveOutReset(out.device);
                mix = {};
                muted = true;
                continue;
            }
            muted = false;
            if (const Voice* cue = out.pending.exchange(nullptr)) {
                mix.cue = cue;
                mix.pos = 0;
            }
            for (auto& block : out.blocks) {
                if (!target && !mix.level && !mix.cue) break;
                if (block.header.dwFlags & WHDR_INQUEUE) continue;
                mix.render(block.pcm, target);
                if (waveOutWrite(out.device, &block.header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR)
                    return 0;
            }
        }
        return 0;
    }
    bool open() {
        wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!wake) return false;
        WAVEFORMATEX format{WAVE_FORMAT_PCM, 1, rate, rate * 2, 2, 16, 0};
        if (waveOutOpen(&device, WAVE_MAPPER, &format, reinterpret_cast<DWORD_PTR>(wake),
                        0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
            device = nullptr;
            return false;
        }
        for (auto& block : blocks) {
            block.header.lpData = reinterpret_cast<char*>(block.pcm);
            block.header.dwBufferLength = sizeof(block.pcm);
            if (waveOutPrepareHeader(device, &block.header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR)
                return false;
        }
        thread = CreateThread(nullptr, 0, run, this, 0, nullptr);
        return thread != nullptr;
    }
    void close() {
        if (thread) {
            stopping.store(true);
            SetEvent(wake);
            WaitForSingleObject(thread, INFINITE);
            CloseHandle(thread);
            thread = nullptr;
        }
        if (device) {
            waveOutReset(device);
            for (auto& block : blocks) if (block.header.dwFlags & WHDR_PREPARED)
                waveOutUnprepareHeader(device, &block.header, sizeof(WAVEHDR));
            waveOutClose(device);
            device = nullptr;
        }
        if (wake) CloseHandle(wake);
        wake = nullptr;
    }
    ~Output() { close(); }
} output;
}  // namespace

void soundBegin() {
    if (!output.thread && !output.open()) output.close();
}
void soundCue(SoundCue cue) {
    if (!output.thread || output.motor.load() < 0) return;
    output.pending.store(&bank[unsigned(cue)]);
    SetEvent(output.wake);
}
void soundUpdate(uint32_t, float speed01, bool racing, bool muted) {
    if (!output.thread) return;
    const float speed = speed01 < 0 ? 0 : speed01 > 1 ? 1 : speed01;
    const int target = muted ? -1 : racing ? 104 + int(207 * speed) : 0;
    if (muted) output.pending.store(nullptr);
    if (output.motor.exchange(target) != target) SetEvent(output.wake);
}

#else
void soundBegin() {}
void soundCue(SoundCue) {}
void soundUpdate(uint32_t, float, bool, bool) {}
#endif
