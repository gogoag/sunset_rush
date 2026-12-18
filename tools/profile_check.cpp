// Isolated Windows migration test. Does not read or write the real garage.
// g++ -std=c++17 -DRUSH_DESKTOP tools/profile_check.cpp src/settings.cpp -o build/profile_check.exe
#ifdef NDEBUG
#undef NDEBUG
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../src/settings.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace {
using namespace rush;
namespace fs=std::filesystem;
struct Old {
    uint32_t tag;
    uint8_t course,quality,paint,stats;
    uint32_t best[3];
};
static_assert(sizeof(Old)==20);
void mock(const fs::path& file, uint8_t course, uint32_t tag=0x53523301) {
    const Old p={tag,course,Gloss,4,1,{63220,67440,65000}};
    std::ofstream dest(file,std::ios::binary);
    dest.write(reinterpret_cast<const char*>(&p),sizeof p);
    dest.close();
    assert(dest.good());
}
}
int main() {
    const fs::path dir=fs::temp_directory_path()/(L"SunsetRushProfileTest-"+std::to_wstring(GetCurrentProcessId()));
    if(!fs::create_directory(dir) || !SetEnvironmentVariableW(L"LOCALAPPDATA",dir.c_str())) return 1;
    const auto current=dir/L"SunsetRushOptics.dat";
    const auto previous=dir/L"SunsetRush.dat";
    const auto legacy=dir/L"SunsetRush3.dat";
    loadSettings();
    assert(settings.course==0 && settings.quality==Shader && !settings.best[0]);
    mock(legacy,2);
    loadSettings();
    assert(settings.course==2 && settings.quality==Shader);
    mock(previous,1);
    loadSettings();
    assert(settings.course==1 && settings.quality==Shader && settings.paint==4 && settings.telemetry);
    mock(current,2);
    loadSettings();
    assert(settings.course==2 && settings.quality==Gloss && settings.paint==4 && settings.telemetry);
    assert(settings.best[0]==63220 && settings.best[1]==67440 && settings.best[2]==65000 && !settings.best[3]);
    settings.course=orbitCourse;
    settings.quality=RayFX;
    settings.best[orbitCourse]=54321;
    saveSettings();
    assert(fs::file_size(current)==24 && fs::file_size(previous)==20 && fs::file_size(legacy)==20);
    settings={};
    loadSettings();
    assert(settings.course==orbitCourse && settings.quality==RayFX && settings.best[0]==63220 &&
           settings.best[1]==67440 && settings.best[2]==65000 && settings.best[3]==54321);
    fs::remove(previous);fs::remove(legacy);
    mock(current,1,0x53523302);
    loadSettings(); // A truncated four-course record cannot pass for an old one.
    assert(settings.course==0 && !settings.best[0]);
    fs::remove(current);
    fs::remove(dir);
    std::puts("Clean start, both old imports, Optics 3-to-4 migration, save/reload and truncation passed.");
}
