# DDS texture decoding milestone

The native core now contains a CPU DDS-to-RGBA8 decoder for the legacy DDS layouts accepted by `parseDds`:

- DXT1 (including the transparent color mode)
- DXT3 explicit 4-bit alpha
- DXT5 interpolated alpha
- 24-bit BGR and 32-bit BGRA layouts matching the parser's accepted channel masks

The decoder currently produces the top mip level as tightly packed RGBA8 pixels. It does not yet upload textures to OpenGL, resolve `.tobj` references, parse material definitions, or create GPU texture caches. Those are separate integration steps.

Safety limits:
- dimensions are limited to 16384 x 16384;
- decoded output is limited to 256 MiB per texture;
- compressed payload length is checked before block decoding.

DX10 DDS headers, other FourCC codecs, and non-matching uncompressed channel masks remain unsupported. The parser and decoder do not yet prove that every DDS in every ETS1 installation uses one of the supported layouts; real archive sampling and tests are still required.

Do not put proprietary game assets in the public repository. Tests should use tiny synthetic DDS fixtures generated in the test code.
