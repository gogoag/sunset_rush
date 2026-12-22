# Sunset Rush

A 240×135 racing game for Cardputer-Adv and Windows featuring 6 cars racing over 3 laps. Each lap is 1.28 km long, with distinct curves and elevation profiles per track.

> **v1.4.1:** Removed road-surface reflections on **SUNSET COAST** and **ALPINE PASS**.

## SUNSET COAST

From the title screen, press **C**, select **TRACK → SUNSET COAST** and **DETAIL → SHADER**, then press **Enter** to start. On the first corner, when the sun is on the right side of the screen, look at the road surface to the left of your car to see pale peach and golden hexagons and octagons. As the sun shifts to the left around the bend, the flare shifts across to the opposite side.

![Comparison of the same drive view with lens flare off (top) and on (bottom)](build/SunsetRush-v1.4.1-flare.gif)

The top half has lens flare disabled and the bottom half shows the actual SHADER output. Sunbeams and shadows are kept identical at the same moment, with the HUD hidden and playback slowed to half speed for comparison. The comparison toggle exists only in the PC preview tool.

- Both the coastal and space tracks share the same [polygonal lens optics](src/optics.cpp). On the coast track, the base intensity factor is half that of the space track and the polygon centers are softer. Brightness updates dynamically based on the sun's on-screen position and occluded area.
- Up to 5 flare ghosts appear on the coast track. It reuses the sunbeam occlusion measurements and draws only around each polygon, scaling down to 2 ghosts under heavy load. The effect turns off in tunnels or when the sun is fully occluded. It is not enabled in LITE, HIGH, or RAY FX modes.

## SOLAR ORBIT

![One lap on the space track](build/SunsetRush-v1.4.1-space.gif)

From the title screen, select **C → TRACK → SOLAR ORBIT → Enter** to start (press **A** once from the default SUNSET COAST track). Setting **DETAIL** to **SHADER** displays the small sun and corona, hexagonal and octagonal lens flares, sunbeams, and vehicle shadows.

- On this 1.28 km oval track, the first corner banks up to 35° and the second up to 45°. The car follows the road banking while the camera follows only a portion of the roll. With no painted lane markings, navigate using the orange and sky-blue guardrails.
- Passing over **8 cyan arrow boost pads** triggers 1.25 seconds of automatic acceleration up to **328 km/h**. The first pad sits in the center about 70 m ahead of the starting line. There is no manual boost gauge on this track. Braking, leaving the track, or colliding ends the boost early. Pads reactivate on the next lap.
- The space backdrop uses black pixels with sparse stars. Distant planets preserve their apparent size regardless of FOV, and parallax between the blue planet and the sun creates an eclipse and sunrise on every lap. The visible fraction of the sun is calculated per road and car position for shadows and highlights. The sun radius is 7 pixels.
- Lens flare position, size, rotation, and flattening respond to the angle between the sun and screen center. Portions occluded by the road or starting gate are excluded from the intensity calculation. Planets do not abruptly zoom in during braking or boost.
- The recording above shows the first lap hitting all 8 boost pads using only throttle and steering keys: 281 frames captured on PC every 60 ms of game time, with an actual lap time of 16.83 s.

## Coastal Shadows

![Comparison of palm tree and villa shadows cast onto the road during a coastal drive](build/SunsetRush-v1.4.1-shadows.gif)

In **SUNSET COAST** with **SHADER** detail, long shadows stretch from the shoulder across the lanes. Drive past the palm trees on the right of the first corner and the villas on the left that follow. The recording above shows the same drive at half speed: shadows disabled on top, actual SHADER output on the bottom. The comparison toggle is only available in the PC preview tool.

## Running the Game

- **Cardputer-Adv**: Copy [SunsetRush-v1.4.1-SD.bin](build/SunsetRush-v1.4.1-SD.bin) onto a microSD card and select it from a launcher that supports ESP32-S3 apps. It includes both graphics and sound. Depending on your launcher, this may replace the device's currently flashed app. This file is an app partition binary only—it does not include a bootloader or partition table, so do not flash it directly to address `0x0`.
- **Windows**: Run [SunsetRush-v1.4.1-PC.exe](build/SunsetRush-v1.4.1-PC.exe). Gameplay and audio pause when the window loses focus. It shares the same game logic as the device build and uses the C++ rendering path.
- [Four-track gameplay preview](build/SunsetRush-v1.4.1.gif) is an ~26-second GIF generated on PC by feeding key inputs into the game code, skipping the countdown and parts of the drive with each pixel scaled 2×. In the [optics preview](build/SunsetRush-v1.4.1-optics.gif), the first two panels capture the same drive timestamps on the coast and harbor tracks, and the last panel zooms 2× further into the harbor car's exhaust pipes. The HUD is hidden so the effects stand out clearly. GIF playback speed does not reflect real-hardware FPS.

## Viewing Lighting, Shadows, and Refraction Effects

Press **C** on the title screen and set **DETAIL** to **SHADER**. Use **W/S** to move between options and **A/D** to change values. Press **Enter** to apply and start, or **C** again to cancel.

- **SUNSET COAST** [shadows](src/shadows.cpp) project simplified silhouettes of palm trunks and fronds, villa walls and roofs, and the lighthouse along the same sun direction onto each road segment's triangles. The sun azimuth follows the track heading, shared across the sun sprite, road specular glint, and shadow projection. Shadows extend across the lanes and shoulders and are not projected inside tunnels.
- **SUNSET COAST** [low sunbeams](src/optics.cpp) cast long shafts of light across the dusk road. The drawn sun is sampled across left, center, and right regions to measure occlusion. When palm trees or bridges block the sun, rays in that direction dim, and sunbeams vanish inside tunnels.
- **NEON HARBOR** [lens raindrops](src/optics.cpp) read neighboring pixels from the live scene to subtly refract glass-tower neon and streetlights. Drops cluster near the edges and slide down with distance traveled and elapsed time. Lens drops pause inside tunnels.
- **All tracks** render [exhaust heat haze](src/optics.cpp) tracking the screen positions of both exhaust tips. The refraction is most visible over lane markings and taillight reflections, intensifying at high speed or under boost and subsiding while braking.

Shadows and optical effects are C++ software shaders that process only targeted screen regions. To keep overlapping shadows from darkening excessively, a 4,320-byte 1-bit-per-pixel mask buffer is used without copying the entire frame. The HUD is drawn after post-processing, and pausing the game freezes raindrops and heat haze in place.

During a race, press **P → C** to open the garage. Changing only **DETAIL** and pressing **Enter** resumes from the same spot; changing **TRACK** and confirming starts a new race.

![Side-by-side comparison of shadows off and on at the same coastal viewpoint and detail level](build/SunsetRush-v1.4.1-compare.gif)

| Track | Additional Scenery in SHADER Mode |
| --- | --- |
| SUNSET COAST | Sandy beach with breaking waves, parasols, lighthouse and villas, palm trees, and rock cliffs framing the tunnel |
| NEON HARBOR | Glass towers and arcades, wet sidewalks, lights reflected on water, gantry cranes and containers, overhead tunnel walkways |
| ALPINE PASS | Snow-laden firs and chalets, lakeside, rocky slopes, and snow-marker poles |
| SOLAR ORBIT | Pitch-black space, crescent-lit planet atmosphere and ringed planet, solar eclipse, sunbeams, and aperture-shaped lens flares |

## Controls & Saving

| Action | Cardputer-Adv | Windows |
| --- | --- | --- |
| Start, apply | Enter | Enter |
| Accelerate, brake | W, S or `;`, `.` | W, S or ↑, ↓ |
| Steer | A, D or `,`, `/` | A, D or ←, → |
| Boost | Space while accelerating | Space while accelerating |
| Pause, resume | P to pause; P or Enter to resume | Same |
| Garage | C on title, pause, or results screen | Same |
| Restart current track | R | R |
| Mute | M | M |
| Quit | Launcher-dependent | Esc |

Releasing the boost key while driving on paved road recharges the boost gauge. Yellow and red triangles along the screen edges indicate nearby cars in your blind spots. Pausing freezes race time, AI cars, boost, and collision effects together.

**PAINT** supports six car body colors. Garage settings and per-track 3-lap best times are saved to NVS (`rushoptics`) on device or `%LOCALAPPDATA%\SunsetRushOptics.dat` on Windows. Existing detail, track, paint, stats settings, and best times from the 3-track Optics save format are imported automatically; saving again upgrades the file to the 4-track format, which older builds may not read. If no Optics save exists, compatible records from previous projects are imported with detail initialized to SHADER.

## Rendering & Performance

| DETAIL | Behavior |
| --- | --- |
| LITE | Base polygons and backdrop |
| HIGH | Weather, glow, tire particles, and glass specular highlights |
| RAY FX | Adds road-surface reflections of streetlights, taillights, and tunnel lights to HIGH |
| SHADER | Adds per-track 3D scenery, view-dependent glass reflections, road surface shading, sunbeams, polygonal lens flares, raindrops, and heat haze to RAY FX (default on first run) |

- The [space backdrop](src/orbit_sky.cpp) embeds a 1024×256 8-bit color-indexed panorama split into 16×16 tiles in flash. The [asset data](src/orbit_assets.cpp) created by the [generator](tools/make_sky.cpp) also includes a 256-color palette and corona brightness table. Occlusion and glow are computed at runtime; no external image files or internet connection are required.
- [Harbor towers and arcades](src/harbor.cpp) use distinct glass reflection techniques: towers project a virtual city behind the facade onto the glass plane, while arcades compute distance between virtual light rows on both sides of the glass and the camera. Window frames and floor mullions stay locked to building coordinates. Because the full surrounding scene is not re-rendered, individual cars and pedestrians are not mirror-reflected.
- [Road reflections](src/reflections.cpp) approximate the road around each light source as a plane and compute a single ray-sphere intersection per sample, capped at 960 rays per frame. Steep slopes or occluded areas may exhibit minor reflection offsets.
- The [software surface shader](src/surface.cpp) computes road coordinates per scanline and applies lighting, road grain, and tire marks to distance-indexed color tables. Road detection uses an RGB565 color mask—avoid colors reserved for the road surface when adding new backdrop materials.
- On ESP32-S3, [Xtensa ASM](src/renderer_s3.S) accelerates coordinate transforms, triangle rasterization, ray intersection, road pixel shading, and space panorama rotation/sampling. Each path runs a self-test at startup and falls back to C++ if any check fails. Internal DMA buffers use 64,800 bytes per screen, double-buffering when free memory permits.
- **STATS → ON** displays FPS, rolling ~1-second average draw time (ms), and current-frame ray count (`R`). Draw time measures scene and HUD rendering inside `gameDraw`, excluding input polling, physics, LCD transfer, and wait time. At 30 FPS, one frame budget is ~33.3 ms; `15.0 MS` means roughly 45% of that budget is spent drawing.
- If SHADER average draw time exceeds 27 ms or FPS drops below 28 during a race, shadow draw distance scales down from ~55 m to 34 m, raindrop/sunbeam/lens-flare counts are reduced, and opponent heat haze plus some distant details are skipped (stats turn gold). Full detail restores when average draw time drops below 21.5 ms and FPS reaches 30 or higher. Sending `?` over USB serial at 115200 baud reports average and peak draw time, 10× FPS, free heap, ray count, ASM path status, and dynamic scaling state.
- This build has been verified with PC rendering checks and ESP32-S3 compilation. Launcher compatibility, on-device ASM self-test results, LCD output, audio, and real-hardware FPS have not yet been tested on hardware.

### Screen Coverage of Effects

[Shadow verification](tools/shadow_check.cpp) compares frames with shadows off vs. on across 256 positions on the coast track. Shadows were visible at 165 of 256 positions at default settings, changing an average of ~679 pixels per frame across all 256 positions (~488 pixels under dynamic load reduction).

In the [coastal flare-only verification](tools/optics_check.cpp), flare pixels appeared at 201 of 256 positions, with 0 changed pixels inside tunnels. Across all 256 positions, an average of ~395 pixels changed per frame (~177 pixels under load reduction).

The table below shows the average number of changed pixels out of 32,400 across 256 positions per track when all optical effects are enabled together. The coast track varies more widely due to shifting sun position and road reflection angles. These numbers reflect visual coverage, not operation count or CPU utilization.

| Track | Default Effects | Reduced Detail Under High Load |
| --- | ---: | ---: |
| SUNSET COAST | 8,757 px | 6,564 px |
| NEON HARBOR | 738 px | 462 px |
| ALPINE PASS | 297 px | 232 px |
| SOLAR ORBIT | 1,063 px | 837 px |

To benchmark on PC, omit `-ftrapv` from the compile flags below and run `optics_check`. The reported `off/on` values are median scene-only render times (µs). Because on-device `MS` is an average that includes the HUD, compare hardware performance directly on the same track and detail setting.

## Source Layout

Game code lives in `src`, while PC execution, preview generation, and verification tools live in `tools`. Only the single app `.bin` file is needed on the SD card.

| Area | Files |
| --- | --- |
| Draw order & camera | [scene.cpp](src/scene.cpp) assembles the scene; [view.cpp](src/view.cpp) handles coordinate transforms and triangle rasterization. |
| Sunbeams, flares, raindrops, exhaust haze | Handled in [optics.cpp](src/optics.cpp). Coastal and space flare colors, sizes, and intensities are tuned in `lensFlare`. |
| Road surface & reflections | [surface.cpp](src/surface.cpp) handles road materials and pixel shading; [reflections.cpp](src/reflections.cpp) handles light sources and ray intersections. |
| Backdrop & roadside scenery | [horizon.cpp](src/horizon.cpp) draws distant terrain for ground tracks. [coast.cpp](src/coast.cpp), [harbor.cpp](src/harbor.cpp), and [alpine.cpp](src/alpine.cpp) draw per-track roadside scenery. |
| Space track | [orbit.cpp](src/orbit.cpp) holds the course, boost pads, and track logic; [orbit_sky.cpp](src/orbit_sky.cpp) renders the sky backdrop. Palette, planet panorama, and corona data are defined once in [orbit_assets.cpp](src/orbit_assets.cpp). |
| ESP32-S3 acceleration | Five assembly routines live in [renderer_s3.S](src/renderer_s3.S), each in its own section with an independent startup self-test. |
| Automated checks | [race_check.cpp](tools/race_check.cpp) tests collisions and pause; [renderer_check.cpp](tools/renderer_check.cpp) tests rays and surface shading; [optics_check.cpp](tools/optics_check.cpp) tests glass reflections and optical effects. |

## Building & Verification

Run from PowerShell inside `sunset_rush`. The firmware build uses Arduino CLI, Arduino-ESP32 3.3.8, M5Cardputer 1.1.1, M5Unified 0.3.0, and M5GFX 0.3.0 with board configuration `esp32:esp32:m5stack_cardputer:FlashSize=8M,PartitionScheme=default_8MB,CDCOnBoot=cdc`. Pass `-Cli` and `-Libraries` if installed in custom locations. The build script verifies ASM linkage and copies the SD app binary without flashing the device.

```powershell
.\tools\build.ps1
.\tools\play.ps1 -BuildOnly
```

The PC build and checks below require MinGW-w64 `g++` with C++17 support. Automated tests do not touch user save files or audio devices.

```powershell
New-Item -ItemType Directory -Path build -Force | Out-Null
foreach ($test in 'check','race_check','renderer_check','optics_check','shadow_check','orbit_check') {
    g++ -std=c++17 -O2 -Wall -Wextra -Werror -ftrapv "tools/$test.cpp" src/*.cpp -o "build/$test.exe"
    if ($LASTEXITCODE) { throw "$test compile failed" }
    & ".\build\$test.exe"
    if ($LASTEXITCODE) { throw "$test failed" }
}
g++ -std=c++17 -O2 -DRUSH_DESKTOP tools/profile_check.cpp src/settings.cpp -o build/profile_check.exe
.\build\profile_check.exe
g++ -std=c++17 -O2 tools/preview.cpp src/*.cpp -o build/preview.exe
.\build\preview.exe build/SunsetRush-v1.4.1.gif build/SunsetRush-v1.4.1-compare.gif build/SunsetRush-v1.4.1-optics.gif build/SunsetRush-v1.4.1-shadows.gif build/SunsetRush-v1.4.1-space.gif build/SunsetRush-v1.4.1-flare.gif
```

When modifying the space backdrop, edit the [generator](tools/make_sky.cpp) and [layout constants](src/orbit.h), regenerate the embedded assets with the commands below, and rebuild both PC and device targets. The generated `orbit_assets.cpp` is compiled directly and not read at runtime.

```powershell
g++ -std=c++17 -O2 tools/make_sky.cpp -o build/make_sky.exe
.\build\make_sky.exe src/orbit_assets.cpp
```
