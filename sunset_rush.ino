#include <M5Cardputer.h>
#include <esp_heap_caps.h>
#include "src/game.h"
#include "src/race.h"
#include "src/reflections.h"
#include "src/surface.h"
#include "src/orbit.h"

namespace {
constexpr size_t frameWords = 240 * 135;
uint16_t* buffer[2] = {};
unsigned back = 0;
uint32_t lastTick, nextFrame, statTime, frames, renderUs, slowest;
bool inFlight = false;

uint16_t controls() {
    uint16_t k = 0;
    for (const auto& key : M5Cardputer.Keyboard.keyList()) {
        switch (uint8_t(M5Cardputer.Keyboard.getKeyValue(key).value_first)) {
            case 'a': case ',': k |= KeyLeft; break;
            case 'd': case '/': k |= KeyRight; break;
            case 'w': case ';': k |= KeyGas; break;
            case 's': case '.': k |= KeyBrake; break;
            case ' ': k |= KeyBoost; break;
            case KEY_ENTER: k |= KeyStart; break;
            case 'p': k |= KeyPause; break;
            case 'm': k |= KeyMute; break;
            case 'r': k |= KeyReset; break;
            case 'c': k |= KeyGarage; break;
        }
    }
    return k;
}

void waitForPanel() {
    if (!inFlight) return;
    M5Cardputer.Display.waitDMA();
    M5Cardputer.Display.endWrite();
    inFlight = false;
}

void present(uint16_t* fb) {
    // The panel consumes the previous buffer until waitDMA() completes.
    waitForPanel();
    auto& lcd = M5Cardputer.Display;
    lcd.startWrite();
    lcd.pushImageDMA(0, 0, 240, 135, fb);
    inFlight = true;
}
}

void setup() {
    Serial.begin(115200);
    auto cfg = M5.config();
    cfg.internal_mic = false;
    cfg.internal_spk = true;
    M5Cardputer.begin(cfg, true);
    auto& lcd = M5Cardputer.Display;
    lcd.setRotation(0);
    lcd.setBrightness(128);
    lcd.setColorDepth(16);
    lcd.setSwapBytes(false);
    lcd.initDMA();

    buffer[0] = static_cast<uint16_t*>(heap_caps_aligned_alloc(16, frameWords*2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    if (!buffer[0]) {
        lcd.fillScreen(0);
        lcd.setCursor(5, 48);
        lcd.print("Not enough display RAM");
        return;
    }
    gameBegin(buffer[0]);
    // Reserve the optional second frame only after all other subsystems start.
    if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) > frameWords*2+40000) {
        buffer[1] = static_cast<uint16_t*>(heap_caps_aligned_alloc(16, frameWords*2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    }
    Serial.printf("Sunset Rush | sky %s | shader %s | rays %s | transform %s | raster %s | buffers %d | heap %u\n",
                  rush::orbitAsmActive() ? "Xtensa S3 PASS" : "C++ fallback",
                  rush::shadeAsmActive() ? "Xtensa S3 PASS" : "C++ fallback",
                  rush::rayAsmActive() ? "Xtensa S3 PASS" : "C++ fallback",
                  rush::race.transformOK ? "Xtensa S3 PASS" : "C++ fallback",
                  rush::race.asmOK ? "Xtensa S3 PASS" : "C++ fallback",
                  buffer[1] ? 2 : 1, unsigned(ESP.getFreeHeap()));
    lastTick = statTime = millis();
    nextFrame = micros();
}

void loop() {
    if (!buffer[0]) { delay(500); return; }
    M5Cardputer.update();
    const uint32_t now = millis();
    gameTick(now - lastTick, controls());
    lastTick = now;
    const uint32_t start = micros();
    if (int32_t(start - nextFrame) < 0) { delay(2); return; }
    nextFrame += 33333;
    if (int32_t(start - nextFrame) >= 0) nextFrame = start + 33333;
    if (!buffer[1]) waitForPanel();
    const uint32_t drawStart=micros();
    gameDraw(buffer[back]);
    const uint32_t cost=micros()-drawStart;
    renderUs+=cost;
    if (cost>slowest) slowest=cost;
    present(buffer[back]);
    if (buffer[1]) back ^= 1;
    ++frames;
    if (now - statTime >= 1000) {
        rush::displayFps=int((frames*1000+(now-statTime)/2)/(now-statTime));
        rush::meanDrawUs=renderUs/frames;
        rush::peakDrawUs=slowest;
        // Hysteresis keeps the optional light halos stable near the budget.
        if (rush::settings.quality!=rush::Shader) rush::trimEffects=false;
        else if (rush::race.mode==rush::Mode::Racing) {
            if(rush::meanDrawUs>27000 || rush::displayFps<28) rush::trimEffects=true;
            else if (rush::meanDrawUs<21500 && rush::displayFps>=30) rush::trimEffects=false;
        }
        if (Serial.available() && Serial.read() == '?') {
            Serial.printf("fps x10=%u draw=%uus heap=%u transform=%s raster=%s rays=%s samples=%d peak=%uus shader=%s sky=%s trim=%u\n",
                unsigned(frames*10000/(now-statTime)), unsigned(renderUs/frames),
                unsigned(ESP.getFreeHeap()), rush::race.transformOK ? "S3" : "C++",
                rush::race.asmOK ? "S3" : "C++",rush::rayAsmActive() ? "S3" : "C++",rush::raySamples,
                unsigned(slowest),rush::shadeAsmActive()?"S3":"C++",rush::orbitAsmActive()?"S3":"C++",
                unsigned(rush::trimEffects));
        }
        frames = renderUs = slowest = 0;
        statTime = now;
    }
    delay(1);
}
