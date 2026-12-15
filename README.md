# Axolotl Flow

A native Android **C++20 + Kotlin** 2.5D isometric voxel puzzle game powered by **libGDX 1.13.1 (OpenGL ES 2.0)**, targeting Android 4.4 KitKat+ through modern high-refresh-rate devices.

## Gameplay

- **Hybrid Track + Sightline Tongue Snapping**: Tap color-coded axolotl pods from the bottom supply columns (up to 5 columns) to launch them onto the perimeter reef swim-track. As axolotls glide past exposed voxel columns, they snap their elastic tongues along unobstructed sightlines to gulp matching cubes.
- **5-Slot Lily-Pad Dock & Auto-Wake**: Axolotls that finish a lap with remaining bites park on lily pads and automatically hop back onto the track as soon as outer voxels peel away to expose their color.
- **Low-Poly Axolotl Models**: The shared renderer uses a simplified, joint-smoothed model while preserving per-level palette colors across platforms.
- **Stage Despawn Hole**: Every stage features a swirling tidepool vortex hole along the perimeter—once an axolotl finishes its final bite, it sprints to the hole and dives in with a water splash to despawn.
- **944 Stages & Special Mechanics**: Features all 944 sequential Pixelora stages (`1..944`, up to `40×55`), including mystery `?` eggs, frozen `ICE:N` pods, synchronized chained pairs, solid barrier walls, and key-unlocking voxels.

## Project Structure

- `android/` — Native Android Studio project (Gradle 8.7, Kotlin `AndroidLauncher` + `AxolotlFlowGame` using libGDX 1.13.1 OpenGL ES 2.0, CMake C++20 `libaxolotl_core.so`).
- `tools/prepare_pixelora_levels.py` — Extracts and packs all 944 sequential Pixelora stages (`1..944`) into `android/app/src/main/assets/levels/` (`manifest.json` + `pack_0.json`..`pack_9.json`).
- `.github/workflows/android-build.yml` — Automated GitHub Actions pipeline running C++20 unit tests and building Android APKs.

## UI Asset Licenses

The shared UI atlas uses Kenney's [UI Pack](https://kenney.nl/assets/ui-pack) and [Fish Pack](https://kenney.nl/assets/fish-pack), both released under CC0. Their original license files and selected source sprites are kept in `tools/assets/kenney_ui_pack/` and `tools/assets/kenney_fish_pack/`. Regenerate the atlas with `python3 tools/pack_mobile_assets.py`.

## Web PWA

The GitHub Pages workflow builds and deploys an installable web version from pushes to `main`. Once Pages is enabled with **Settings → Pages → Build and deployment → GitHub Actions**, open `https://thederpyllamas.github.io/AxolotlFlowCrossPlatform/` in Safari and choose **Share → Add to Home Screen**. Open the hosted game once while online so its service worker can cache the game for offline play.

The PWA's automatic save is tied to the hosted site's browser storage. Use the in-game JSON backup export/import to move progress to another browser, device, or app version.

## Building Locally

1. Open the `android/` directory in **Android Studio** (Ladybug or newer) with **NDK 25.2.9519653** (r25c) and **CMake 3.22.1** installed.
2. Sync Gradle and run on an Android 4.4+ (API 19+) device or emulator.

### Running C++20 Core Unit Tests

```bash
g++ -std=c++20 -O2 -Wall -Wextra -Werror \
  android/app/src/main/cpp/engine/LevelLoader.cpp \
  android/app/src/main/cpp/engine/GameSimulation.cpp \
  android/app/src/main/cpp/tests/SimulationTests.cpp \
  -o axolotl_tests && ./axolotl_tests
```

### Regenerating Stage Assets

```bash
python3 tools/prepare_pixelora_levels.py
```
