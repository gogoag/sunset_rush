// From sunset_rush_optics: g++ -std=c++17 -O2 -ftrapv tools/check.cpp src/*.cpp -o build/check.exe
#ifdef NDEBUG
#undef NDEBUG  // This executable must also check invariants in release builds.
#endif
#include "../src/race.h"
#include "../src/reflections.h"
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
unsigned digest=2166136261u;
int peak=0;

void checkGuards() {
    for (int i=0; i<guard; ++i) {
        assert(storage[i] == sentinel);
        assert(storage[i+guard+pixelCount] == sentinel);
    }
}
void render(uint16_t background = 0) {
    unsigned char before[sizeof race];
    std::memcpy(before, &race, sizeof race);
    const uint16_t empty=settings.course==orbitCourse?0xf81f:0;
    std::fill_n(frame,pixelCount,background?background:empty);
    gameDraw();
    assert(raySamples>=0 && raySamples<=960);
    if(settings.quality<RayFX) assert(!raySamples);
    peak=std::max(peak,raySamples);
    assert(std::memcmp(before, &race, sizeof race) == 0);
    checkGuards();
    // The space panorama uses true black. Use a reserved key instead.
    assert(std::find(frame,frame+pixelCount,empty) == frame+pixelCount);
    for(int i=0;i<pixelCount;++i) {
        uint16_t value=frame[i];
#ifdef ARDUINO_ARCH_ESP32
        value=__builtin_bswap16(value);
#endif
        digest=(digest^value)*16777619u;
    }
    ++rendered;
}

// Sweep every bend, crest and tunnel with a frozen clock.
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
        for (const auto& car:race.ai) {
            float dz=std::remainder(car.dist-race.dist,length);
            assert(std::fabs(dz)>=3.959f || std::fabs(car.side-race.side)*halfRoad>=2.199f);
        }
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
void press(uint16_t key) {
    gameTick(0,0);
    gameTick(0,key);
    gameTick(0,0);
    render();
}
void garageTest() {
    press(KeyGarage);
    assert(race.mode==Mode::Garage && selection==0 && settings.course==0);
    const float start=track[30].x;
    press(KeyLeft);
    assert(settings.course==courses-1 && start!=track[30].x && !canResume());
    press(KeyBrake);
    press(KeyLeft);
    assert(settings.quality==RayFX && raySamples);
    press(KeyLeft);
    assert(settings.quality==Gloss && !raySamples);
    press(KeyLeft);
    assert(settings.quality==Classic && !raySamples);
    press(KeyRight);
    press(KeyBrake);
    press(KeyLeft);
    assert(settings.paint==5);
    press(KeyBrake);
    press(KeyRight);
    assert(settings.telemetry);
    press(KeyGarage);
    assert(settings.quality==Shader && settings.course==0 && !settings.telemetry);
    assert(track[30].x==start && race.mode==Mode::Title && settings.paint==0 && raySamples>0);
}
void moreCourses(uint32_t firstBest) {
    assert(race.mode==Mode::Results);
    for(int c=1;c<courses;++c) {
        const float x=track[53].x;
        press(KeyGarage); press(KeyRight);
        assert(settings.course==c && !race.best && track[53].x!=x);
        assert(std::hypot(track[count-1].x,track[count-1].z)<segment+.01f);
        countdown(KeyStart);
        gameTick(180,KeyGas);
        press(KeyPause);
        const Race paused=race;
        press(KeyGarage);
        assert(canResume());
        press(KeyLeft);
        assert(!canResume() && race.best==settings.best[c-1]);
        press(KeyGarage);
        assert(race.mode==Mode::Paused && race.dist==paused.dist && race.elapsed==paused.elapsed);
        press(KeyGarage);
        press(KeyBrake);
        press(KeyLeft);
        press(KeyBrake);
        press(KeyRight);
        press(KeyBrake);
        press(KeyRight);
        press(KeyStart);
        assert(race.mode==Mode::Racing && race.dist==paused.dist && race.speed==paused.speed);
        assert(settings.quality==RayFX && settings.paint==c);
        press(KeyPause); press(KeyGarage); press(KeyBrake); press(KeyRight); press(KeyStart);
        assert(race.mode==Mode::Racing && settings.quality==Shader && raySamples>0);
        countdown(KeyReset);
        viewpoints();
        std::printf("%s ",courseName(c));
        const auto time=completeRace(true);
        assert(time==settings.best[c] && settings.best[0]==firstBest);
    }
    press(KeyGarage);
    press(KeyRight);
    assert(settings.course==0 && race.best==firstBest);
    countdown(KeyStart);
    press(KeyPause); press(KeyGarage); press(KeyRight);
    assert(!canResume());
    countdown(KeyStart);
    assert(settings.course==1 && race.best==settings.best[1]);
}
} // namespace

int main() {
    std::fill_n(storage, pixelCount+2*guard, sentinel);
    gameBegin(frame);
    checkGuards();
    assert(race.asmOK && race.transformOK && race.rayOK);
    assert(race.mode == Mode::Title && !race.best && !race.muted);
    render();
    garageTest();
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
    moreCourses(fast);
    std::printf("Peak rays %d\n",peak);
    std::printf("Pixel hash %08x\n",digest);
    std::printf("All game checks passed, %u complete frames.\n",rendered);
}
