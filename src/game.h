#pragma once
#include <stdint.h>

enum GameKey : uint16_t {
    KeyLeft = 1, KeyRight = 2, KeyGas = 4, KeyBrake = 8, KeyBoost = 16,
    KeyStart = 32, KeyPause = 64, KeyMute = 128, KeyReset = 256, KeyGarage = 512
};

// The caller owns the 240x135 RGB565 buffers (wire order on ESP32, native on PC).
void gameBegin(uint16_t* fb);
void gameTick(uint32_t elapsedMs, uint16_t held);
void gameDraw(uint16_t* nextBuffer = nullptr);
