# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and the project follows [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added

- Added the first `v0.5.0` experimental GS-renderer build profile through
  `tools/build.py --renderer gs`; the software renderer remains the default.
- Added load-time conversion of convex Quake BSP faces into persistent
  GS-ready polygons containing positions, normalized base-texture coordinates,
  local lightmap coordinates, and triangle-fan counts.
- Added BSP mesh statistics for validating the new representation before
  hardware triangle submission is enabled.
- Added an experimental PSMT8 framebuffer presenter with two indexed GS
  textures and a shared 256-color CLUT.
- Added a bounded 24-slot PSMT8 LRU cache that streams visible Quake world
  textures to GS VRAM in preparation for direct polygon submission.
- Added per-frame texture upload/touch counters to the diagnostic overlay.
- Added optional cached-texture and projected-world-polygon GS probes for
  validating texture uploads and direct BSP triangle submission independently.
- Added an optional 48-surface GS world batch, grouped by base texture with
  texture residency revalidated immediately before each group is submitted.
- Added a shared 16-bit GS depth buffer, per-frame depth clear, and `GREATER`
  depth testing for direct world geometry.
- Added a `WB` counter to the metrics overlay for the number of selected
  direct-world surfaces in each frame.
- Added a transparent PSMCT32 view-model layer that captures only pixels
  changed by the software view-model pass and composites them after direct GS
  world surfaces.
- Added per-surface lightmap dimensions, sample/style references, and dynamic
  light state to the experimental GS world queue, plus `LM` diagnostics.
- Added an isolated `--gs-lightmap-probe` profile that uploads and blends the
  static lightmap of the largest selected GS world surface.
- Added a `--gs-lightmap-batch` validation profile that blends lightmaps over
  every eligible static surface in the bounded GS world batch.
- Added an optional eight-slot persistent GS lightmap cache with LRU
  replacement, lightstyle-aware invalidation, and `LC` hit/upload diagnostics.
- Added `--gs-dynamic-lightmaps`, which rebuilds dynamically lit BSP surfaces
  from Quake's current dlight contributions and uploads them through the
  bounded GS lightmap cache while preserving static cache hits.

### Changed

- The experimental GS profile uploads the native 8-bit software framebuffer
  directly and performs palette expansion in the GS instead of converting the
  complete frame to 32-bit RGBA on the EE.
- Preserve the validated 640-pixel HUD correction when the indexed frame is
  presented as one or two textured GS sprites.
- Use perspective-correct `STQ` coordinates and explicit triangles in the
  projected world probe, and reject surfaces whose polygon is mostly hidden
  according to the software renderer's visible spans.
- Preserve the single-surface projected probe as a control profile while the
  new `--gs-world-batch` profile exercises bounded multi-surface submission.

### Performance

- Reduced framebuffer DMA traffic in the experimental profile from four
  bytes per pixel to one byte per pixel and removed its full-frame EE palette
  conversion loop.

### Validation

- Confirmed cached PSMT8 textures update correctly without per-frame uploads.
- Confirmed a projected BSP surface can be submitted directly through GS with
  correct geometry and perspective texturing; hidden-polygon overlay artifacts
  were eliminated by matching probe selection to visible software spans.
- Confirmed the bounded batch selects from zero to nineteen surfaces across
  three repeatable scenes without unbounded geometry or texture artifacts.
- Confirmed the software view model remains correctly visible over direct GS
  world surfaces in repeatable scenes containing zero, four, and seventeen
  selected batch surfaces.
- Confirmed every selected GS surface in three repeatable scenes exposes valid
  static lightmap data (`19/19`, `0/0`, and `4/4` selected/lightmapped).
- Confirmed the first GS lightmap pass follows the selected polygon without
  shifted coordinates, inverted lighting, geometry spill, or view-model
  occlusion in the same three repeatable scenes.
- Confirmed batch lightmap blending on seventeen, nine, and four static
  surfaces without light leaking, polygon spill, or view-model occlusion.
- Confirmed the persistent cache eliminates repeat uploads after warm-up in
  stable scenes (`LC 2/0/8` and `LC 4/0/8`). Limiting the cache to eight slots
  also removes the VRAM corruption seen with the original 32-slot experiment.
- Confirmed dynamic GS lightmaps render without new geometry, texture,
  view-model, HUD, or stability regressions during an initial gameplay test.

### Known issues

- The view model is protected by a transparent software-capture overlay; its
  geometry and texture are not submitted directly through the GS path yet.
- Dynamic lightmaps are available only in the opt-in experimental GS profile;
  the renderer still relies on software passes for unsupported scene classes.

## [0.4.3] - 2026-08-09

### Added

- Expanded the optional metrics overlay with separate world, brush-model,
  edge, surface, cache, color-span, Z-buffer, entity, view-model, particle,
  palette-conversion, and GS timings.
- Added `--span-block 8|16` so the software renderer's perspective-correction
  interval can be compared without source changes.

### Changed

- Use a precomputed 32-bit GS palette table instead of reconstructing RGBA for
  every framebuffer pixel.
- Use single-precision depth interpolation in `D_DrawZSpans`; the source
  gradients are already floats and the destination Z buffer is 16-bit.
- Make the PCSX2-validated 16-pixel span block the default after comparison
  against the original 8-pixel interval showed no noticeable distortion.
- Keep detailed renderer instrumentation out of ordinary release builds.

### Performance

- Reduced measured palette-conversion time by roughly 31–35 percent.
- Reduced measured Z-span time by roughly 66–80 percent.
- Reduced stable color-span time by roughly 9–16 percent with the 16-pixel
  correction block; the best sampled 320x224 scene increased from about
  20 FPS to about 26 FPS.

### Known issues

- Sky textures can appear to shift when camera pitch changes. The behavior
  predates these renderer optimizations and is tracked separately.

### Validation

- Compared 640x224 and 320x224 diagnostic builds across the same three PCSX2
  scenes, including both 8- and 16-pixel span blocks.
- Confirmed no noticeable rendering regressions in the tested span-16 scenes.

## [0.4.2] - 2026-08-08

### Added

- Added selectable 640-pixel quality and 320-pixel performance profiles, with
  the latter expanded to the same NTSC display width through GS magnification.
- Added an optional `--metrics` build profile that displays FPS and smoothed
  frame, EE, palette-conversion, and GS/VSync timing on screen.
- Added separate build directories for alternate internal-width and diagnostic
  profiles so experiments do not overwrite standard release builds.

### Validation

- Confirmed both 640x224 and 320x224 profiles in PCSX2 and on a real
  PlayStation 2 through LaunchELF.
- Measured an approximately 49 percent average FPS improvement at 320x224 in
  both environments, while identifying EE software rendering as the primary
  remaining bottleneck.

## [0.4.1] - 2026-08-08

### Fixed

- Pin the PS2DEV bootstrap to the immutable `v2.0.0` release URLs and published
  archive checksums instead of the moving `latest` release tag.
- Reinstall the managed toolchain when its lock snapshot changes instead of
  incorrectly marking an older cached installation as current.

## [0.4.0] - 2026-08-08

### Added

- Added GS double buffering so complete frames are uploaded off-screen before
  being presented.
- Added VSync presentation through the current PS2SDK graph API.

### Changed

- Horizontally scale the original 320-pixel menu graphics, text, cursors, and
  translated player preview to the 640-pixel PS2 framebuffer.
- Link the PS2SDK graph library required by synchronized presentation.

### Fixed

- Fixed the main menu and submenus appearing compressed to half width.
- Prevented partially uploaded frames from being displayed, eliminating
  tearing on the validated NTSC path.

### Validation

- Confirmed gameplay and corrected interface rendering in PCSX2.
- Confirmed gameplay and corrected interface rendering on a real PlayStation 2.
- PAL and 480p output remain unvalidated.

## [0.3.0] - 2026-07-29

### Added

- Added game-data discovery beside the ELF through PCSX2 `host:` and USB
  `mass:`, with a clear error when `id1/pak0.pak` cannot be found.
- Embedded the current PS2SDK BDM, FAT, fileXio, keyboard, and mouse modules in
  the ELF so no external `irx` directory is required.
- Added on-screen fatal-error reporting during early startup.

### Changed

- Replaced the obsolete usbhdfsd/fio path with the BDM/fileXio stack used by
  the Quake II PS2 port.
- Resolve the base game, expansions, and `-game` directories relative to the
  detected ELF location instead of hardcoding the root of `mass:`.
- Route the Quake system file layer through PS2SDK's standard POSIX interface,
  allowing the same code to access PCSX2 `host:` and USB `mass:`.
- Corrected negative file-descriptor handling and file creation semantics in
  the PS2 system layer.
- Replaced handwritten cache, GS interrupt-mask, CRTC, and GIF DMA operations
  with supported PS2SDK APIs.
- Disabled unavailable USB keyboard and mouse polling on the PCSX2 `host:`
  path while preserving gamepad input.

### Fixed

- Fixed the GIF transfer size calculation and cache coherency that previously
  produced black or gray screens.
- Fixed a real-hardware hang during GS initialization by initializing only the
  GIF DMA channel instead of resetting the entire DMAC.
- Corrected NTSC display timing so the picture and HUD are no longer shifted
  down and clipped on a CRT.
- Expanded Quake's fixed 320-pixel status bar across the 640-pixel framebuffer
  without reducing the resolution of the 3D scene.
- Replaced the obsolete timer with a stable monotonic runtime clock.

### Validation

- Confirmed boot and gameplay in PCSX2.
- Confirmed USB game-data loading, boot, and gameplay on a real PlayStation 2
  through LaunchELF.

## [0.2.0] - 2026-07-29

### Added

- Credited Nicolas Plourde (nic067), creator of the original 2004 PlayStation 2
  port, in the project documentation.
- Added a cross-platform Python build driver for NTSC, PAL, and VESA targets.
- Added a checksum-pinned PS2DEV bootstrap for Windows and Linux.
- Added automatic embedding of redistributable IRX modules from PS2SDK.
- Added GitHub Actions builds and ELF artifacts for every video target.

### Changed

- Updated the archived source for GCC 15 and the current PS2SDK.
- Corrected the local GS 64-bit register types for the current EE ABI.
- Replaced the removed `padReset()` call with the supported initialization
  sequence.

## [0.1.0] - 2026-07-29

### Added

- Initial version-controlled import of the historical Quake PS2 source.
- Project overview and source layout documentation.
- Development roadmap through the stable 1.0.0 release.
- Semantic version tracking through the `VERSION` file.
- Repository rules excluding Quake game data, user state, prebuilt ELF files,
  binary IOP modules, and generated build products.

[Unreleased]: https://github.com/alekszverr-jpg/quake1-ps2/compare/v0.4.3...HEAD
[0.4.3]: https://github.com/alekszverr-jpg/quake1-ps2/compare/v0.4.2...v0.4.3
[0.4.2]: https://github.com/alekszverr-jpg/quake1-ps2/compare/v0.4.1...v0.4.2
[0.4.1]: https://github.com/alekszverr-jpg/quake1-ps2/compare/v0.4.0...v0.4.1
[0.4.0]: https://github.com/alekszverr-jpg/quake1-ps2/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/alekszverr-jpg/quake1-ps2/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/alekszverr-jpg/quake1-ps2/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/alekszverr-jpg/quake1-ps2/releases/tag/v0.1.0
