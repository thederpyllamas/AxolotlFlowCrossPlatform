# Axolotl Flow

[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)
[![Platforms: Android & iOS](https://img.shields.io/badge/Platform-Android%20%7C%20iOS-green.svg)](#multi-platform-architecture)
[![Zero Trackers](https://img.shields.io/badge/Trackers-0-brightgreen.svg)](#privacy--open-source)

A cross-platform 2.5D isometric voxel puzzle game with zero ads, zero tracking, and 100% offline gameplay. Guide colorful axolotls home along the reef swim-track as they snap their elastic tongues along unobstructed sightlines to gulp matching cubes.

## Gameplay & Features

- **Hybrid Track + Sightline Tongue Snapping**: Tap color-coded axolotl pods from the bottom supply columns to launch them onto the reef track. As axolotls glide past exposed voxel columns, they snap their elastic tongues along unobstructed sightlines to gulp matching cubes.
- **5-Slot Lily-Pad Dock & Auto-Wake**: Axolotls that finish a lap with remaining bites park on lily pads and automatically hop back onto the track as soon as outer voxels peel away to expose their color.
- **Stage Despawn Hole**: Every stage features a swirling tidepool vortex hole along the perimeter—once an axolotl finishes its final bite, it dives in with a water splash to despawn.
- **944 Sequential Stages**: Features all 944 packed stages (`1..944`, up to `40×55`), including mystery eggs, frozen ice pods, synchronized chained pairs, solid barrier walls, and key-unlocking voxels.
- **Strategic Rechargeable Boosters**: Bottom-row utility power-ups (`+TRAY`, `HAND`, `SHUF`, `BLAST`) automatically recharge upon completing stages with a guaranteed safety floor.

## Multi-Platform Architecture

Axolotl Flow shares its high-performance C++ core engine (`shared/cpp/`) across both mobile platforms with zero proprietary binary blobs:

- **Android**:
  - **Legacy APK (`legacyGles`)**: Targets Android 4.4 KitKat+ (API 19+) using OpenGL ES 2.0 with minimal battery footprint and broad compatibility.
  - **Modern APK (`modernVulkan`)**: Targets Android 10+ (API 29+) with high-performance Vulkan 1.1 rendering and full high-refresh-rate display support.
- **iOS (Theos Cross-Compilation)**:
  - **Legacy IPA (`legacy`)**: Targets iOS 8.0+ with universal 32-bit (`armv7`) + 64-bit (`arm64`) Mach-O binaries using OpenGL ES 2.0.
  - **Modern IPA (`modern`)**: Targets iOS 15.0+ (`arm64`) using Apple Metal rendering with SHA-256 ad-hoc code signatures.

## F-Droid & IzzyOnDroid Distribution

- **F-Droid Source Builds**: Built directly from source using the provided recipe (`com.axolotlflow.game.yml`) targeting `subdir: android`. No proprietary dependencies, binary blobs, or network access during compilation.
- **IzzyOnDroid Automated Release Ingestion**: Ingests tagged GitHub Releases containing release APKs (`AxolotlFlow-v*-legacyGles.apk` and `AxolotlFlow-v*-modernVulkan.apk`).
- **Fastlane Store Metadata**: Standardized descriptions, changelogs, and 512×512 store icons located in `fastlane/metadata/android/en-US/`.

## Privacy & Open Source

- **100% Offline**: Requires zero network permissions (`android.permission.INTERNET` is not declared or used).
- **Zero Tracking**: Free of analytics, telemetry, advertising SDKs, and third-party tracking frameworks.
- **Clean Assets**: All level packs, UI sprite sheets, font atlases, and audio wave files are self-contained in the repository.

## Building Locally

### Running C++ Core Unit Tests

```bash
g++ -std=c++14 -O2 -Wall -Wextra -Werror \
  shared/cpp/engine/LevelLoader.cpp \
  shared/cpp/engine/GameSimulation.cpp \
  shared/cpp/gfx/PngLoader.cpp \
  shared/cpp/gfx/AxolotlMeshBuilder.cpp \
  shared/cpp/audio/PcmAudioMixer.cpp \
  shared/cpp/tests/SimulationTests.cpp \
  -o axolotl_tests && ./axolotl_tests
```

### Building Android APKs

Open the `android/` directory in **Android Studio** (or invoke Gradle from command line):

```bash
# Build both Legacy and Modern release APKs
gradle -p android assembleLegacyGlesRelease assembleModernVulkanRelease
```

### Building iOS IPAs with Theos

```bash
# Legacy (iOS 8.0+ armv7/arm64 OpenGL ES)
make -C ios IOS_PROFILE=legacy stage

# Modern (iOS 15.0+ arm64 Metal)
make -C ios IOS_PROFILE=modern IOS_SDK_VERSION=16.5 IOS_MIN_VERSION=15.0 stage
```

## License

This program is free software: you can redistribute it and/or modify it under the terms of the **GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version**.

See [LICENSE](LICENSE) for the full license text.
