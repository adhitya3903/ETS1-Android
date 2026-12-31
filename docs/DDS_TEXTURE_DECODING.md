# DDS and SCS asset pipeline status

## Implemented

- The SCS archive reader indexes ZIP-compatible Stored and Deflate entries and reads individual files on demand.
- `loadDdsRgba8` reads a named DDS from the mounted archive and sends it through the DDS parser/decoder.
- CPU decoding supports the currently recognized legacy DXT1 (including transparent mode), DXT3, DXT5, and selected 24-bit BGR / 32-bit BGRA channel-mask layouts.
- The top mip is emitted as tightly packed RGBA8 pixels.
- Asset Browser can select a DDS and show a diagnostic texture preview.
- The showroom shader accepts UV coordinates and binds textures per preserved PMG piece. The loader resolves up to 12 PMD material references through MAT → TOBJ → DDS with a 32 MiB decoded-texture budget. Missing/unsupported maps render with the neutral fallback. The lobby presentation applies a gentle automatic left/right turn rather than free 360-degree drag rotation.

## Partial / provisional parsers

- PMG: partial static mesh geometry path for the observed supported format. It is not a complete implementation of every Prism model variant.
- PMD: scans bounded data for safe, NUL-terminated `.mat` references while preserving source order. Full PMD material-slot/group semantics are not yet decoded; the current piece-index association uses reference order as a best-effort bridge.
- TOBJ: parses the observed `0x70B10A01` signature and a bounded DDS path field. Other variants need samples and tests.
- MAT: scans bounded printable path tokens for `.tobj` references, including quoted, unquoted and binary-wrapped path strings. This is more tolerant but still provisional until checked against all real MAT variants.

## Not implemented end-to-end

The current code resolves multiple PMD material references through MAT → TOBJ → DDS and binds successfully decoded base maps per PMG piece using PMD reference order. This association is best-effort, not a claim that all proprietary PMD material-slot formats are decoded. A diagnostic DDS preview or a successful CI build does not prove the selected truck is visually correct; the showroom still requires emulator/device validation against the user's actual archive.

## Safety and memory limits

- DDS dimensions and decoded output size are bounded by the parser/decoder.
- Compressed payload lengths are checked before decoding.
- Unsupported DX10 headers, unrecognized FourCC codecs and unsupported channel masks fail rather than being silently interpreted.
- Texture caching and mip selection remain future work; the current showroom loader applies explicit count and decoded-memory budgets.

## Next validation steps

1. Collect small, legally usable sample files from multiple real archive directories without committing proprietary data.
2. Confirm PMD/MAT/TOBJ structure and versions before broadening parsers.
3. Add tests for malformed offsets, truncated strings, invalid paths, duplicate references and unsupported variants.
4. Resolve each material reference against the archive with safe normalized paths.
5. Decode textures off the render thread, upload on the GL thread, and bind by submesh/material slot.
6. Measure CPU decode time, GPU upload cost, texture memory and frame time on low-RAM Android devices.
