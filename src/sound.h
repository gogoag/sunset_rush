#pragma once

#include <stdint.h>

enum class SoundCue { Tick, Go, Crash, Boost, Lap, Finish, Select };

void soundBegin();
void soundCue(SoundCue cue);
void soundUpdate(uint32_t nowMs, float speed01, bool racing, bool muted);
