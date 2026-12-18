// Desktop harness for the same 240x135 RGB565 renderer used on Cardputer.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include "../src/game.h"
#include "../src/race.h"
#include "../src/sound.h"

namespace {
constexpr int width = 240, height = 135;
alignas(16) uint16_t frame[width * height];

struct Binding {
    WPARAM vk;
    uint16_t action;
    bool held = false, pressed = false;
};
Binding bindings[] = {
    {'A', KeyLeft}, {VK_LEFT, KeyLeft}, {'D', KeyRight}, {VK_RIGHT, KeyRight},
    {'W', KeyGas}, {VK_UP, KeyGas}, {'S', KeyBrake}, {VK_DOWN, KeyBrake},
    {VK_SPACE, KeyBoost}, {VK_RETURN, KeyStart}, {'P', KeyPause},
    {'M', KeyMute}, {'R', KeyReset}, {'C', KeyGarage}
};

uint16_t readKeys() {
    uint16_t state = 0;
    for (auto& b : bindings) {
        // Retain even taps that began and ended between simulation ticks.
        if (b.held || b.pressed) state |= b.action;
        b.pressed = false;
    }
    return state;
}

RECT windowRect(int scale) {
    RECT r{0, 0, width * scale, height * scale};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    return r;
}

void drawFrame(HWND window, HDC dc) {
    RECT r{};
    GetClientRect(window, &r);
    const int scale = std::min(r.right / width, r.bottom / height);
    if (scale < 1) return;
    const int w = width * scale, h = height * scale;
    const int x = (r.right - w) / 2, y = (r.bottom - h) / 2;
    const RECT bars[] = {{0, 0, r.right, y}, {0, y + h, r.right, r.bottom},
                         {0, y, x, y + h}, {x + w, y, r.right, y + h}};
    const auto black = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    for (const auto& bar : bars) FillRect(dc, &bar, black);

    // A negative height selects top-down rows. The masks tell GDI to use 565.
    const struct {
        BITMAPINFOHEADER header;
        DWORD masks[3];
    } bitmap = {{sizeof(BITMAPINFOHEADER), width, -height, 1, 16, BI_BITFIELDS,
                 sizeof(frame), 0, 0, 0, 0}, {0xf800, 0x07e0, 0x001f}};
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, x, y, w, h, 0, 0, width, height, frame,
                  reinterpret_cast<const BITMAPINFO*>(&bitmap), DIB_RGB_COLORS, SRCCOPY);
}

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM key, LPARAM data) {
    switch (message) {
    case WM_GETMINMAXINFO: {
        const RECT r = windowRect(1);
        reinterpret_cast<MINMAXINFO*>(data)->ptMinTrackSize = {r.right - r.left, r.bottom - r.top};
        return 0;
    }
    case WM_KEYDOWN:
    case WM_KEYUP:
        if (message == WM_KEYDOWN && key == VK_ESCAPE) {
            DestroyWindow(window);
            return 0;
        }
        for (auto& b : bindings) {
            if (key != b.vk) continue;
            b.held = message == WM_KEYDOWN;
            if (b.held && !(data & (1L << 30))) b.pressed = true;
        }
        return 0;
    case WM_KILLFOCUS:
        for (auto& b : bindings) b.held = b.pressed = false;
        soundUpdate(rush::race.clock,0,false,true);
        return 0;
    case WM_SETFOCUS:
        soundUpdate(rush::race.clock,rush::race.speed/79.f,
                    rush::race.mode==rush::Mode::Racing,rush::race.muted);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(window, &ps);
        drawFrame(window, dc);
        EndPaint(window, &ps);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, key, data);
}
} // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int show) {
    SetProcessDPIAware();
    WNDCLASSW wc{};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"SunsetRushFX";
    if (!RegisterClassW(&wc)) return 1;
    const RECT r = windowRect(4);
    HWND window = CreateWindowW(wc.lpszClassName, L"Sunset Rush", WS_OVERLAPPEDWINDOW,
                                CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left,
                                r.bottom - r.top, nullptr, nullptr, instance, nullptr);
    if (!window) return 1;
    gameBegin(frame);
    gameDraw();
    ShowWindow(window, show);

    using namespace std::chrono;
    constexpr auto period = nanoseconds(1000000000 / 30);
    auto last = steady_clock::now();
    auto next = last + period;
    int frames=0, measured=0;
    unsigned draw=0,peak=0;
    for (;;) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) return 0;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (GetFocus() != window || IsIconic(window)) {
            WaitMessage();
            last = steady_clock::now();
            next = last + period;
            continue;
        }
        const auto now = steady_clock::now();
        if (now < next) {
            const auto timeout = ceil<milliseconds>(next - now).count();
            MsgWaitForMultipleObjects(0, nullptr, FALSE, static_cast<DWORD>(timeout), QS_ALLINPUT);
            continue;
        }
        const auto elapsed = duration_cast<milliseconds>(now - last);
        last += elapsed;
        next += period;
        if (next <= now) next = now + period;
        gameTick(static_cast<uint32_t>(std::min(elapsed, milliseconds(100)).count()), readKeys());
        const auto renderStart=steady_clock::now();
        gameDraw();
        unsigned cost=unsigned(duration_cast<microseconds>(steady_clock::now()-renderStart).count());
        draw+=cost;
        peak=std::max(peak,cost);
        ++frames;
        measured+=int(elapsed.count());
        if (measured>=1000) {
            rush::displayFps=(frames*1000+measured/2)/measured;
            rush::meanDrawUs=draw/unsigned(frames);
            rush::peakDrawUs=peak;
            peak=draw=0;
            frames=measured=0;
        }
        InvalidateRect(window, nullptr, FALSE);
        UpdateWindow(window);
    }
}
