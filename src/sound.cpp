#include "sound.h"

#if defined(ARDUINO)
#include <M5Cardputer.h>

namespace {
constexpr uint8_t motorChannel = 0;
constexpr uint8_t cueChannel = 1;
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
    void play() const {
        M5Cardputer.Speaker.playRaw(pcm, N, sampleRate, false, 1, cueChannel, true);
    }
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

#else
void soundBegin() {}
void soundCue(SoundCue) {}
void soundUpdate(uint32_t, float, bool, bool) {}
#endif
