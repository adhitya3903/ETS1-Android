# ETS1 Android — Open-world and multiplayer roadmap

## Product direction

The first milestone remains a locally playable ETS1-derived driving experience. Open-world exploration, on-foot driver control, and online multiplayer are expansion features; they are not implemented by the current renderer or archive browser.

## Recommended staged architecture

### Stage A — Stable single-player driving core
- Load and validate the owner's ETS1 asset archive locally.
- Decode model geometry, materials, texture references, and animation data.
- Build a world/scene graph with nearby-sector streaming rather than loading the whole map into memory.
- Implement vehicle physics, camera modes, collision, traffic/navigation, input mapping, and save state.
- Establish a deterministic simulation tick and separate rendering from simulation.

### Stage B — On-foot driver mode
- Add a player character controller with walking, turning, collision, and third-person camera.
- Add enter/exit vehicle state transitions and interaction zones.
- Reuse vehicle state and world collision so the player cannot walk through trucks or terrain.
- Add character model/animation loading after the relevant asset formats are understood.

### Stage C — Online co-op
- Start with a small private-session convoy, not a massive shared world.
- Use an authoritative server for session membership, vehicle/player transforms, and important gameplay events.
- Replicate compact state snapshots; interpolate remote players and vehicles locally.
- Add authentication, reconnect handling, version compatibility, moderation/reporting, and basic anti-cheat.
- Never trust client-reported money, cargo completion, or collision outcomes.

### Stage D — Larger shared world
- Add region/sector servers, interest management, traffic replication rules, persistence, and load testing.
- Keep single-player usable offline; online services must not be required to launch the local game.

## Networking design principles

- Keep the core simulation transport-agnostic; networking should be an adapter around simulation state.
- Prefer UDP-based real-time state transport with reliable delivery for session and gameplay events, or use a proven networking library rather than inventing a protocol.
- Use server-authoritative ownership and validation for economy-affecting state.
- Design for mobile data usage, latency, reconnects, and low-end Android CPU/RAM constraints.

## Milestones and acceptance criteria

1. **Playable local driving:** a truck can spawn, steer, accelerate, brake, collide, and be followed by a stable camera on a test road.
2. **On-foot prototype:** player can exit, walk around the truck, and re-enter without losing vehicle state.
3. **Two-device online test:** two Android devices can join one private session and see each other's smoothed player/vehicle movement.
4. **Persistent co-op:** session reconnect and server-side save/persistence are reliable.
5. **Open-world scale-up:** streamed map sectors, traffic, and more players are validated under performance tests.

## Current constraints

- The current project is a native Android/OpenGL ES prototype with SCS archive indexing and partial DDS decoding.
- It does not yet have a completed PMG/PMD model pipeline, full world/map loader, vehicle physics, character controller, server, or multiplayer protocol.
- Open-world, walking, and online features are architectural targets, not currently working features.
- Keep proprietary game assets on the owner's device; do not commit base.scs or extracted copyrighted asset bundles to the repository.
