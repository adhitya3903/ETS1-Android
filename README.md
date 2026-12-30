# ETS1 Android Native Port

Experimental native Android reimplementation foundation targeting the **Euro Truck Simulator (ETS1) 1.3** asset format, subject to lawful access and compatibility research.

## Current milestone

- Android NativeActivity bootstrap
- C++17 + Android NDK
- OpenGL ES 2.0 baseline renderer (broad device compatibility)
- CMake build
- GitHub Actions debug APK build
- Graphics configuration foundation (Auto / presets / Custom)

> This repository does not contain proprietary ETS1 game binaries or assets. Supply only game data you are legally entitled to use. This project does not execute the original PC game binary; engine/runtime compatibility must be implemented and validated.

## Build

Push to `main` to run **Android CI**. Download the `ets1-debug-apk` artifact from the Actions run.

## Device targets

- Redmi 9T: primary performance target.
- Redmi 6A: low-end compatibility target.

60 FPS is a profiling goal, not a guarantee. Actual performance depends on device thermals, drivers, scene complexity and implementation.

## Graphics settings

First launch selects a conservative automatic profile using device capabilities. Users can later choose Very Low, Low, Medium, High, Ultra, or Custom in the in-game Settings menu. Custom settings are persisted locally.
