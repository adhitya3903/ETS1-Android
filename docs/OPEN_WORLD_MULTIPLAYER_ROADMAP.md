# Euro Haul Simulator — open-world and multiplayer roadmap

## Product direction

The selected architecture is **single-player offline first, with optional online multiplayer later**. Open-world exploration and on-foot driver control are expansion goals. They are not implemented by the current asset browser or renderer.

## Current project baseline

- Native Android/C++17/OpenGL ES 2.0 bootstrap and CI builds for Standard and KitKat variants.
- SCS archive indexing and partial asset catalog/decoder work.
- Partial static PMG mesh path, PMD material-reference scan, provisional MAT reference scan, and observed TOBJ DDS-path parser.
- Profile/career storage library exists but is not wired into the full game UI.
- No complete map/road scene, vehicle physics, traffic, driving controls, or restored career gameplay yet.
- No multiplayer transport/server implementation.

## Staged architecture

### Stage 1 — Asset and showroom completion
- Validate PMG/PMD/MAT/TOBJ/DDS structures across real ETS1 asset variants.
- Build a safe material resolver and per-submesh material binding.
- Finish a stable truck showroom with camera orbit/zoom and low-memory texture budgets.
- Keep asset inspection separate from the future simulation runtime.

### Stage 2 — Career and playable test route
- Connect profile creation, profile selection and New Game to the port-owned profile store.
- Define versioned career state and reliable save/restore; do not claim compatibility with original `.sii` saves until implemented and tested.
- Load a minimal test road/terrain scene.
- Implement vehicle state, acceleration, braking, steering, collision, camera and touch/controller input.
- Acceptance: start a new career, spawn a truck, drive on a test road, save, close/reopen and restore the same career state offline.

### Stage 3 — ETS1 world streaming
- Decode and organize road/map/terrain/prefab/collision assets.
- Stream nearby sectors rather than loading the entire world.
- Add traffic/navigation, signs, environment, weather and audio incrementally.
- Establish deterministic simulation ticks and separate simulation from rendering.

### Stage 4 — On-foot driver mode
- Add a player character controller with walking, turning, collision and third-person camera.
- Add enter/exit vehicle transitions and interaction zones.
- Load character models and animations only after the required asset formats are understood.
- Reuse world collision so the player cannot walk through trucks or terrain.

### Stage 5 — Optional private online convoy
- Begin with a small private session, not a massive shared world.
- Use an authoritative server for membership, vehicle/player transforms and important gameplay events.
- Replicate compact state snapshots; interpolate remote entities locally.
- Add authentication, reconnect handling, version compatibility, moderation/reporting and anti-cheat.
- Never trust client-reported money, cargo completion or collision outcomes.
- Offline single-player must remain usable when networking is unavailable.

### Stage 6 — Larger shared world
- Add region/sector servers, interest management, traffic replication rules, persistence and load testing.
- Validate bandwidth, latency, reconnects and low-end Android CPU/RAM constraints.

## Networking principles

- Keep simulation transport-agnostic; networking is an adapter around simulation state.
- Prefer a proven UDP-based real-time transport with reliable delivery for session/gameplay events rather than inventing an untested protocol.
- Server-authoritative validation is required for economy-affecting state.
- Online services must never be required to launch or continue offline play.

## Acceptance milestones

1. **Showroom:** real truck mesh with correctly resolved per-part textures and stable camera controls.
2. **Career:** profile creation/selection, New Game, save and restore verified across app restarts.
3. **Playable route:** truck can spawn, steer, accelerate, brake, collide and be followed by a stable camera on a test road.
4. **On-foot prototype:** player exits, walks around truck and re-enters while preserving vehicle state.
5. **Two-device convoy:** two Android devices join a private session and see smoothed remote player/vehicle movement.
6. **Open-world scale-up:** streamed map sectors, traffic and more players pass performance/load tests.

Proprietary game assets must remain on the owner's device; never commit `base.scs` or extracted copyrighted bundles.
