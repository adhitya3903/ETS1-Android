# ETS1 Android Native Port

Experimental native Android reimplementation foundation targeting the **Euro Truck Simulator (ETS1) 1.3** asset format, subject to lawful access and compatibility research.

## Current milestone

- Android NativeActivity bootstrap
- C++17 + Android NDK
- OpenGL ES 2.0 baseline renderer (broad device compatibility)
- CMake build
- GitHub Actions debug APK build
- Graphics preset selection and startup hardware capability detection
- Graphics settings persisted in the app-private `graphics.cfg` file

> This repository does not contain proprietary ETS1 game binaries or assets. Supply only game data you are legally entitled to use. This project does not execute the original PC game binary; engine/runtime compatibility must be implemented and validated.

## Build

Push to `main` to run **Android CI**. Download the `ets1-mobile-port-debug` artifact from the Actions run.

## Android package and game data

- Android application ID: `com.ets1.mobile.port`
- Game data folder: `Android/data/com.ets1.mobile.port/files/ets1/`
- Place the user-owned `base.scs` at `Android/data/com.ets1.mobile.port/files/ets1/base.scs`.

## Device targets

- Redmi 9T: primary performance target.
- Redmi 6A: low-end compatibility target.

60 FPS is a profiling goal, not a guarantee. Actual performance depends on device thermals, drivers, scene complexity and implementation.

## Graphics settings

At first startup, the native app reads OpenGL capabilities and estimates a conservative memory budget from physical RAM, then selects a Low, Medium, or High profile. The selected values are saved in the app-private `graphics.cfg` file and loaded on subsequent starts.

The settings model includes Auto Detect, Very Low, Low, Medium, High, Ultra, and Custom, with render scale, texture quality, shadow quality, anti-aliasing, and VSync fields. An in-game settings screen and live application of these values to the renderer are still future work; the current milestone initializes and persists the profile only.
