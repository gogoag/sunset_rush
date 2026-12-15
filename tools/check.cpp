// From sunset_rush: g++ -std=c++17 -O2 -ftrapv tools/check.cpp src/*.cpp -o build/check.exe
#ifdef NDEBUG
#undef NDEBUG  // This executable must also check invariants in release builds.
#endif
#include "../src/race.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
using namespace rush;
constexpr int pixelCount = width * height;
constexpr int guard = 128;
alignas(16) uint16_t storage[pixelCount + 2 * guard];
uint16_t* const frame = storage + guard;
constexpr uint16_t sentinel = 0xabc3;
unsigned rendered = 0;

void checkGuards() {
    for (int i=0; i<guard; ++i) {
        assert(storage[i] == sentinel);
        assert(storage[i+guard+pixelCount] == sentinel);
    }
}
void render(uint16_t background = 0) {
    unsigned char before[sizeof race];
    std::memcpy(before, &race, sizeof race);
    std::fill_n(frame,pixelCount,background);
    gameDraw();
    assert(std::memcmp(before, &race, sizeof race) == 0);
    checkGuards();
    // No game color is black, so any zero would indicate a stale pixel.
    assert(std::find(frame,frame+pixelCount,0) == frame+pixelCount);
    ++rendered;
}

// Sweep every bend, crest and tunnel section (100..124) with a frozen clock.
// Render A, then B, then A over white to expose stale pixels and stale geometry.
void viewpoints() {
    const Race saved = race;
    uint16_t first[pixelCount];
    auto sceneChanged = [&] { // Exclude the HUD, banners and minimap.
        return !std::equal(first + width*40, first + width*95, frame + width*40);
    };
    race.elapsed = race.clock = 32000;
    for (int i = 0; i <= count; ++i) {
        race.dist = length + i * segment;
        if (i == count-1) race.dist += segment - 0.01f; // 255 -> 0 at the line
        race.lap = i == count ? 3 : 2;
        race.boost = i % 6 == 2;
        race.speed = race.boost ? 79 : 62;
        // A rival slides from just ahead to just behind in the adjacent lane.
        race.ai[0] = {race.dist + 7 - (i % 12), 0.44f, 49};
        for (int k = 1; k < rivals; ++k) race.ai[k].dist = race.dist + 13*k;
        race.rank = rivals + (race.ai[0].dist > race.dist);
        race.side = i % 2 ? -1.30f : 0.0f;
        race.steering = -1;
        const Race a = race;
        render();
        std::copy_n(frame, pixelCount, first);
        if (i == 0) {
            race.ai[0].dist += 300; // Removing the nearby car must change the view.
            render();
            assert(sceneChanged());
            race = a;
        }
        race.side = i % 2 ? 1.30f : -1.30f;
        race.steering = 1;
        render();
        assert(sceneChanged());
        race = a;
        render(0xffff);
        assert(std::equal(first, first + pixelCount, frame));
    }
    race = saved;
}

void countdown(uint16_t action) {
    gameTick(0, action);
    assert(race.mode == Mode::Staging && race.lap == 1 && race.rank == rivals + 1);
    assert(!race.hit && !race.boost && !race.record && race.charge > 0);
    render();
    for (auto time : race.lapTime) assert(time == 0);
    int ticks = 0;
    while (race.mode == Mode::Staging && ticks < 1000) {
        gameTick(10, KeyGas | KeyBoost);
        assert(race.dist == 0 && race.speed == 0 && race.elapsed == 0);
        ++ticks;
    }
    assert(ticks > 1 && race.mode == Mode::Racing);
}

void controls() {
    countdown(KeyStart);
    gameTick(200, KeyGas);
    assert(race.dist > 0 && race.speed > 0);
    const float initialSpeed = race.speed, initialCharge = race.charge;
    gameTick(200, KeyGas | KeyBoost | KeyRight);
    assert(race.boost && race.speed > initialSpeed && race.charge < initialCharge);
    assert(race.steering > 0 && race.side > 0);
    const Race boosted = race;
    gameTick(150, KeyBrake | KeyLeft);
    assert(race.brake && !race.boost && race.speed < boosted.speed);
    assert(race.charge > boosted.charge && race.steering < 0 && race.side < boosted.side);

    gameTick(20, KeyPause);
    const Race paused = race;
    render();
    gameTick(100, KeyPause | KeyGas);
    gameTick(100, KeyGas | KeyBoost);
    assert(race.mode == Mode::Paused && race.elapsed == paused.elapsed);
    assert(race.speed == paused.speed && race.dist == paused.dist);
    for (int i = 0; i < rivals; ++i) assert(race.ai[i].dist == paused.ai[i].dist);
    gameTick(20, KeyStart);
    assert(race.mode == Mode::Racing);

    // Deliberately drive off the road. A crash must cost speed.
    float before = 0;
    for (int i = 0; i < 1000 && !race.hit; ++i) {
        before = race.speed;
        gameTick(10, KeyLeft | KeyGas);
        render();
    }
    assert(race.hit > 0 && std::fabs(race.side) > 1 && race.speed < before);
    gameTick(20, KeyMute);
    gameTick(20, KeyMute);
    assert(race.muted);
}

void rearEnd() {
    countdown(KeyReset);
    float before=0;
    for (int i=0; i<600 && !race.hit; ++i) {
        const float error=race.ai[0].side-race.side-race.steering*0.085f;
        before=race.speed;
        gameTick(20,KeyGas | KeyBoost | (error>0.025f ? KeyRight : error<-0.025f ? KeyLeft : 0));
        render();
    }
    assert(race.hit>0 && std::fabs(race.side)<1 && race.speed<before);
    assert(std::fabs(race.ai[0].dist-race.dist)<4);
}

// A feedback driver using only the same keys as a player. Aim for the middle
// unless a nearby car blocks it, and anticipate the next road segment.
uint16_t drive(bool nitro) {
    float lane = 0, nearest = 14;
    for (const auto& car : race.ai) {
        const float gap = std::remainder(car.dist - race.dist, length);
        if (gap >= 1 && gap < nearest) {
            nearest = gap;
            lane = car.side > 0 ? -0.29f : 0.29f;
        }
    }
    const float bend = track[wrap(int(race.dist / segment) + 1)].bend;
    const float aim = lane + 0.0003f * bend * race.speed * race.speed;
    const float error = aim - race.side - 0.12f * race.steering;
    uint16_t keys = KeyGas;
    if (error > 0.025f) keys |= KeyRight;
    if (error < -0.025f) keys |= KeyLeft;
    if (nitro && (race.boost || race.charge > 0.7f)) keys |= KeyBoost;
    return keys;
}

uint32_t completeRace(bool nitro) {
    const auto previousBest = race.best;
    int completed = 0, crashes = 0;
    uint32_t total = 0;
    for (int i = 0; i < 5400 && race.mode == Mode::Racing; ++i) {
        const auto before = race.elapsed;
        const bool hit = race.hit > 0;
        gameTick(i % 3 == 2 ? 34 : 33, drive(nitro));  // 30 FPS
        render();
        if (!hit && race.hit > 0) ++crashes;
        assert(std::fabs(race.side) <= 1 && race.charge >= 0 && race.charge <= 1);
        int rank = 1;
        for (const auto& car : race.ai) if (car.dist > race.dist) ++rank;
        assert(rank == race.rank);
        if (race.dist >= (completed + 1) * length) {
            assert(completed < laps && race.lapTime[completed] > 0);
            total += race.lapTime[completed++];
            assert(race.lastLine == total && before < total && total <= race.elapsed);
            if (completed < laps) assert(race.lap == completed + 1);
        }
    }
    assert(race.mode == Mode::Results && completed == laps && total == race.elapsed);
    for (const auto& car : race.ai) assert(car.dist > length);
    if (nitro) assert(race.rank == 1);
    const bool improved = !previousBest || total < previousBest;
    assert(race.record == improved && race.best == (improved ? total : previousBest));
    gameTick(200, KeyGas | KeyBoost);
    assert(race.mode == Mode::Results && race.elapsed == total);
    std::printf("%s: %u ms, rank %d, crashes %d, best %u ms\n",
                nitro ? "Boost" : "Normal", unsigned(total), race.rank, crashes, unsigned(race.best));
    return total;
}
} // namespace

int main() {
    std::fill_n(storage, pixelCount+2*guard, sentinel);
    gameBegin(frame);
    checkGuards();
    assert(race.asmOK && race.transformOK);
    assert(race.mode == Mode::Title && !race.best && !race.muted);
    render();
    controls();
    rearEnd();
    countdown(KeyReset);
    assert(race.muted);
    gameTick(0, KeyMute);
    assert(!race.muted);
    viewpoints();
    const auto normal = completeRace(false);
    countdown(KeyStart);
    assert(race.best == normal);
    const auto fast = completeRace(true);
    assert(fast < normal && race.record);
    countdown(KeyReset);
    assert(race.best == fast);
    const auto replay = completeRace(false);
    assert(replay == normal && !race.record && race.best == fast);
    std::printf("All game checks passed, %u complete frames.\n",rendered);
}
