#include "settings.h"
#if defined(ARDUINO_ARCH_ESP32)
#include <Preferences.h>
#elif defined(RUSH_DESKTOP)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#endif

namespace rush {
Settings settings;
namespace {
#if defined(ARDUINO_ARCH_ESP32) || defined(RUSH_DESKTOP)
// The three-course record is an exact prefix. A new tag distinguishes an
// intact old file from a partially written four-course record.
constexpr uint32_t oldSignature=0x53523301, signature=0x53523302;
struct Profile {
    uint32_t tag;
    uint8_t course,quality,paint,stats;
    uint32_t times[courses];
};
static_assert(sizeof(Profile)==24);
constexpr size_t oldSize=20;
enum class Slot { Current, Previous, Legacy };
#ifdef RUSH_DESKTOP
FILE* localFile(const wchar_t* mode,Slot slot) {
    wchar_t path[MAX_PATH];
    constexpr wchar_t current[]=L"\\SunsetRushOptics.dat";
    const DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",path,MAX_PATH);
    if (!n || n>MAX_PATH-sizeof(current)/sizeof(wchar_t)) return nullptr;
    lstrcatW(path,slot==Slot::Current?current:
                  slot==Slot::Previous?L"\\SunsetRush.dat":L"\\SunsetRush3.dat");
    return _wfopen(path,mode);
}
#endif
bool transfer(Profile& p,bool write,Slot slot=Slot::Current) {
    if (write && slot!=Slot::Current) return false;
    if (!write) p={};
#ifdef ARDUINO_ARCH_ESP32
    Preferences prefs;
    const char* name=slot==Slot::Current?"rushoptics":slot==Slot::Previous?"sunsetrush":"sunsetrush3";
    if (!prefs.begin(name,!write)) return false;
    const size_t n=write?prefs.putBytes("garage",&p,sizeof p):prefs.getBytes("garage",&p,sizeof p);
    prefs.end();
#else
    FILE* f=localFile(write?L"wb":L"rb",slot);
    if (!f) return false;
    const size_t n=write?fwrite(&p,1,sizeof p,f):fread(&p,1,sizeof p,f);
    const bool ok=write || (fgetc(f)==EOF && !ferror(f));
    if (fclose(f)!=0 || !ok) return false;
#endif
    if (!write && n==oldSize && p.tag==oldSignature && p.course<3) {
        p.tag=signature;
        return true;
    }
    return n==sizeof p && p.tag==signature;
}
#endif
}
void loadSettings() {
    settings={0,Shader,0,false,{}};
#if defined(ARDUINO_ARCH_ESP32) || defined(RUSH_DESKTOP)
    Profile p{};
    // This copy only writes its own namespace. Start with the last track,
    // colour, stats and records and show the new lighting on the first run.
    if (!transfer(p,false)) {
        if(!transfer(p,false,Slot::Previous) && !transfer(p,false,Slot::Legacy)) return;
        p.quality=Shader;
    }
    if (p.tag!=signature || p.course>=courses ||
        p.quality>=qualityCount || p.paint>=6 || p.stats>1) return;
    settings={p.course,p.quality,p.paint,bool(p.stats),{}};
    for(int i=0;i<courses;++i) settings.best[i]=p.times[i];
#endif
}
void saveSettings() {
#if defined(ARDUINO_ARCH_ESP32) || defined(RUSH_DESKTOP)
    Profile p{signature,settings.course,settings.quality,settings.paint,uint8_t(settings.telemetry),{}};
    for(int i=0;i<courses;++i) p.times[i]=settings.best[i];
    transfer(p,true);
#endif
}
}
