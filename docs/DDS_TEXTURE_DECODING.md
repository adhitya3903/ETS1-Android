# DDS and SCS asset pipeline status

## Implemented

- The SCS archive reader indexes ZIP-compatible Stored and Deflate entries and reads individual files on demand.
- `loadDdsRgba8` reads a named DDS from the mounted archive and sends it through the DDS parser/decoder.
- CPU decoding supports the currently recognized legacy DXT1 (including transparent mode), DXT3, DXT5, and selected 24-bit BGR / 32-bit BGRA channel-mask layouts.
- The top mip is emitted as tightly packed RGBA8 pixels.
- Asset Browser can select a DDS and show a diagnostic texture preview.
- The showroom shader accepts UV coordinates and a texture sampler; a texture setter exists. The current lobby presentation applies a gentle automatic left/right turn to the selected mesh rather than exposing free 360-degree drag rotation.

## Partial / provisional parsers

- PMG: partial static mesh geometry path for the observed supported format. It is not a complete implementation of every Prism model variant.
- PMD: scans bounded data for safe, NUL-terminated `.mat` references. It does not yet decode all mesh groups, material slots or submesh mappings.
- TOBJ: parses the observed `0x70B10A01` signature and a bounded DDS path field. Other variants need samples and tests.
- MAT: current implementation scans quoted text strings ending in `.tobj`. This is provisional; binary/other MAT variants and actual archive coverage are not yet validated.

## Not implemented end-to-end

The current code does not yet resolve a real truck's complete PMD material slots through MAT → TOBJ → DDS and bind the resulting textures to the corresponding PMG submeshes. A diagnostic DDS preview or a UV-capable shader does not mean the truck is fully textured. The showroom is an early static-mesh path with automatic left/right presentation, not a completed interactive showroom. Reliable display of the intended truck mesh and per-part texture binding still require validation.

## Safety and memory limits

- DDS dimensions and decoded output size are bounded by the parser/decoder.
- Compressed payload lengths are checked before decoding.
- Unsupported DX10 headers, unrecognized FourCC codecs and unsupported channel masks fail rather than being silently interpreted.
- Texture caching, per-submesh materials, mip selection and GPU-memory budgeting remain future work.

## Next validation steps

1. Collect small, legally usable sample files from multiple real archive directories without committing proprietary data.
2. Confirm PMD/MAT/TOBJ structure and versions before broadening parsers.
3. Add tests for malformed offsets, truncated strings, invalid paths, duplicate references and unsupported variants.
4. Resolve each material reference against the archive with safe normalized paths.
5. Decode textures off the render thread, upload on the GL thread, and bind by submesh/material slot.
6. Measure CPU decode time, GPU upload cost, texture memory and frame time on low-RAM Android devices.
