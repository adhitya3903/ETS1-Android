# Graphics settings and performance status

## Implemented foundations

- Detects OpenGL ES capability and maximum texture size after EGL initialization.
- Detects CPU cores visible to the Android process using its effective CPU affinity (falling back to online guest cores); Auto no longer assumes host CPU counts.
- Detects common software GL renderers and conservatively selects Low for them even when guest RAM/texture limits look generous.
- Reads RAM visible to the Android guest as a conservative capability proxy. This is not the Android per-app memory class; an ActivityManager bridge remains a possible improvement when a Java Activity layer is introduced.
- Provides Auto Detect, Very Low, Low, Medium, High, Ultra and Custom profile data.
- Loads/saves graphics configuration in app-private storage and clamps malformed/out-of-range values.
- Uses temporary-file replacement for configuration writes.
- OpenGL ES 2.0 baseline renderer and UV-aware static-model shader plumbing.
- A CPU-side frame telemetry module tracks FPS and average frame time for callers/tests.

## Current limitations

- Not every graphics setting is connected to a real rendering effect. Render scale, shadows, anti-aliasing and texture-quality controls must be validated against actual render passes.
- The FPS telemetry foundation is not a full performance dashboard or a completed device benchmark.
- Texture-to-submesh binding and the complete truck showroom are not finished.
- Emulator-side CPU/RAM/GPU/renderer/resolution controls vary by emulator. Auto uses only capabilities exposed inside the Android guest and does not try to override host-emulator settings or assume every emulator exposes the same manual controls.
- Physical-device frame pacing, thermal behavior and memory use have not been certified. A KitKat APK build does not guarantee support on all old GPUs.
- The app is not yet a playable driving game.

## Performance work ahead

1. Add a representative scene benchmark with warm-up, stable sampling windows and frame-time percentiles.
2. Expose useful FPS/frame-time diagnostics in a development overlay or log.
3. Query Android per-app memory class where available and use conservative texture/mesh budgets.
4. Add a representative emulator matrix (hardware GLES, ANGLE/translation, software renderer, constrained guest RAM and CPU affinity) without hard-coding emulator-specific settings.
4. Bound archive reads, decoded texture queues and GPU uploads; avoid loading the entire archive into RAM.
5. Add texture-size/quality tiers, cache eviction and context-loss recovery.
6. Profile Standard and KitKat targets on physical devices, including low-memory and background/resume tests.
