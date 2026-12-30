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
