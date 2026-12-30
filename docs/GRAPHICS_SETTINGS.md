# Graphics settings foundation

This module is the first native layer for the Android graphics options.

## Implemented

- Detects the OpenGL ES version and maximum supported texture size after EGL is initialized.
- Reads total physical RAM as a conservative capability proxy. This is not the Android per-app memory class; a Java ActivityManager bridge is still planned.
- Provides Auto Detect, Very Low, Low, Medium, High, Ultra, and Custom profile data.
- Loads and saves `graphics.cfg` in app-private storage.
- Clamps malformed or out-of-range numeric settings and writes through a temporary file before replacing the config.

## Current limitations

- The current renderer is only an EGL/OpenGL ES bootstrap and clear-screen loop.
- Preset values are configuration data; texture, shadow, anti-aliasing and render-scale effects are not all wired to real render passes yet.
- There is no in-game settings UI or ETS1 asset loader at this stage.
- No ETS1 proprietary game files are included in this repository.

## Next implementation stages

1. Add an in-game Graphics page and touch/controller navigation.
2. Apply render scale through an off-screen framebuffer and connect texture/shadow options to renderer features.
3. Add a frame-time benchmark and improve Auto Detect using sustained performance, not only hardware capability.
4. Build an asset/archive reader for user-owned, legally usable ETS1 data and implement the game scene/runtime incrementally.
5. Test on physical Android devices and tune profiles from measured results.


## PC-inspired native options screen

The native renderer now draws a first-pass Display options screen inspired by the supplied ETS1 PC screenshot: a pale framed options panel, muted grey content area, gold title accent, dark dropdown-style controls, sliders, and bottom navigation tabs. Touch input can switch tabs and change the prototype graphics values; changes are persisted to the app-private graphics.cfg file.

This is a visual and interaction prototype, not a pixel-perfect recreation. The current native renderer uses a tiny built-in bitmap font and placeholder controls. Resolution selection, fullscreen, true anisotropic filtering, keyboard/controller/audio/gameplay pages, and actual renderer effects still need implementation. The Apply and Defaults controls are currently prototype actions; Defaults selects the Auto profile, while Apply currently persists changes immediately through the activity input handler.


## ETS1 1.3 archive inspection

The user-provided RAR was inspected locally without uploading its contents to the repository. It contains a Windows ETS1 installation with a 414,788,039-byte `base.scs`. That file is a ZIP-compatible archive containing 9,445 entries (about 413 MB uncompressed). In this sample all entries use ZIP's stored/no-compression method. The archive includes SII definitions, PMG/PMD model data, DDS textures, TOBJ texture references, material/effect files, and OGG audio. The outer RAR also contains the original Windows EXE/DLL files; these are not Android-compatible and are not used by this native port.

A first-pass C++ `ScsArchive` reader has been added. It indexes the ZIP central directory and reads individual stored entries on demand, with bounds checks and explicit rejection of ZIP64, multi-disk, and compressed entries. This is a data-access foundation only; model/texture/material decoding and rendering remain separate tasks.


## Android game-data placement

The app creates this user-visible layout below its app-specific files directory:

`Android/data/com.ets1.mobile.port/files/Documents/`
- `save/`, `mod/`, `music/`, and `screenshot/`
- `config.cfg`

The game archive belongs in:

`Android/data/com.ets1.mobile.port/files/Metadata/base.scs`

Runtime diagnostics are written to:

`Android/data/com.ets1.mobile.port/files/Others/eurotrucks.log`

The APK does not bundle the proprietary archive. Copy the user's own `base.scs` into Metadata. On Android 11 and newer, Android/data is protected from many file managers; copying over USB or an authorized file manager may be needed.

## DDS decoding and archive loading

- Legacy DDS headers are parsed with bounds and dimension checks.
- The CPU decoder supports DXT1, DXT3, DXT5, and the currently recognized 24/32-bit legacy channel masks, outputting the top mip as RGBA8.
- `loadDdsRgba8` now reads a named DDS entry from the mounted SCS archive and passes it through the parser and decoder.
- The decoder and loader are compiled by native CI regression tests as well as the Android target.
- This is not yet a complete ETS1 material/TOBJ pipeline and does not yet upload textures to OpenGL or render game geometry. Unsupported DDS variants and compressed SCS entries still fail clearly rather than being silently misread.
