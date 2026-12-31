# Euro Haul Simulator — Android Native Port

An experimental native Android port/reimplementation project targeting the data formats used by **Euro Truck Simulator 1.3**. The project is not a port of the original Windows executable: it is a new Android runtime being built incrementally.

## Current status (1 January 2027)

**Build status:** GitHub Actions run [#227](https://github.com/adhitya3903/ETS1-Android/actions/runs/53002641755) passed. It runs native regression tests and builds/signature-checks both Android variants:
- Standard: Android 6.0+ (API 23+), application ID `com.ets1.mobile.port`.
- Legacy KitKat: Android 4.4+ (API 19+), application ID `com.ets1.mobile.port.kitkat`, with legacy ARMv7/x86 ABI targets.

A successful CI build proves compilation, tests and APK packaging; it does **not** prove full in-game playability on a device.

### Implemented foundations
- NativeActivity bootstrap, C++17, Android NDK, CMake and OpenGL ES 2.0.
- Branded launcher label: **Euro Haul Simulator**. Package IDs and Android data paths remain stable.
- SCS ZIP-compatible archive index/reader for Stored and Deflate entries, with bounded reads.
- Asset catalog/browser for PMG, PMD, PMA, DDS, TOBJ and MAT archive entries.
- Partial static PMG geometry decoding for the observed supported mesh format.
- DDS CPU decode for supported legacy DXT1/DXT3/DXT5 and selected uncompressed layouts; DDS diagnostic preview in Asset Browser.
- PMD material-reference scanning and TOBJ texture-path parsing for the observed signature.
- Provisional MAT text-reference scanner. Actual MAT variants in a user's complete archive still need validation.
- UV-aware OpenGL ES showroom with independent PMG piece draw ranges and per-piece DDS texture binding. The loader resolves multiple PMD → MAT → TOBJ → DDS chains in PMD reference order, with a bounded 12-material / 32 MiB decode budget and neutral fallback for missing maps. The PMD-reference-to-PMG-piece order is still best-effort pending validation across every ETS1 truck variant. The model keeps the gentle automatic left/right showroom turn.
- Profile/career storage library with tests. It is not yet wired into the New Game / Load UI.
- Save-slot listing/deletion UI and frame-time telemetry foundation. Loading a save does not yet restore a career/game world.
- Graphics settings persistence, lobby audio foundation and offline-first session controller.

## What is not playable yet

This is **not yet a complete ETS1 game**. The static showroom material path is integrated but still needs visual validation against the user's full archive, and not every proprietary PMG/PMD/MAT/TOBJ/DDS variant is supported. Animated/skinned models, road/world loading, vehicle physics, traffic, driving controls, and working career save restoration are not complete. The current Asset Browser is a diagnostic catalog/preview tool, not a full model/material editor. Online multiplayer and on-foot exploration are future stages.

## Game data (BYO data)

The repository and APK do not include proprietary ETS1 game files. Place a copy of game data you are legally entitled to use at:

`Android/data/com.ets1.mobile.port/files/Metadata/base.scs`

For the KitKat build, use its own app-specific directory:

`Android/data/com.ets1.mobile.port.kitkat/files/Metadata/base.scs`

The app reads the archive locally. Do not commit or upload `base.scs`, extracted game assets, personal saves or copyrighted audio to this repository. See [storage layout](docs/ANDROID_STORAGE_LAYOUT.md).

## Build and CI

Push to `main` or run the Android CI workflow manually. The workflow runs native regression tests, builds Standard and KitKat debug APKs, verifies package IDs and signatures, then uploads the `euro-haul-simulator-apks` artifact. Artifacts are temporary (14-day retention); download them from the corresponding Actions run.

## Development roadmap

1. Validate PMD and MAT variants against real archive samples; parse PMD mesh/material slots and resolve MAT → TOBJ → DDS safely.
2. Verify the real truck mesh displays reliably, bind decoded textures to the correct truck submeshes, and polish the automatic left/right showroom presentation. Reserve free 360-degree camera control for gameplay.
3. Connect profile creation/selection and New Game to the profile store; implement a documented, versioned career save/restore path.
4. Implement a minimal test road scene, vehicle state, input, camera and driving physics — the first true in-game milestone.
5. Add streamed ETS1 map/road assets, collisions, traffic, audio and robust low-memory handling.
6. Test Standard and KitKat on physical devices/emulators; profile FPS, memory, thermal behavior and lifecycle recovery.
7. Add optional private online convoy after offline driving is stable; on-foot mode and larger open-world features come later.

See [graphics](docs/GRAPHICS_SETTINGS.md), [DDS decoding](docs/DDS_TEXTURE_DECODING.md), [storage](docs/ANDROID_STORAGE_LAYOUT.md), and [open-world/multiplayer roadmap](docs/OPEN_WORLD_MULTIPLAYER_ROADMAP.md).

## Device targets

Low-end compatibility is a design goal, not a guarantee. KitKat APK packaging does not guarantee that every legacy GPU/driver can run the renderer. FPS goals must be validated on actual hardware; no fixed frame rate is promised.
