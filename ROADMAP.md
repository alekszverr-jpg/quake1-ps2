# Roadmap

This roadmap tracks the path from the recovered archive to a stable,
hardware-validated PlayStation 2 release. Milestone scope may be refined as
hardware testing exposes platform-specific constraints.

## 0.1.0 — Archive Baseline

- [x] Preserve the 2004 and 2009 source snapshots.
- [x] Document the platform architecture and known risks.
- [x] Establish Semantic Versioning and a changelog.
- [x] Exclude game data and prebuilt binaries from version control.

## 0.2.0 — Reproducible Build

- [x] Port the build to the current PS2DEV/PS2SDK toolchain.
- [x] Add a pinned container or equivalent reproducible environment.
- [x] Embed only redistributable IOP modules from the active SDK.
- [x] Produce an unpacked development ELF and a packed release ELF.
- [x] Add automated compile checks.

## 0.3.0 — Platform Foundation

- [x] Discover game data beside the ELF through PCSX2 `host:` or USB `mass:`.
- [x] Replace obsolete PS2SDK APIs and handwritten system calls required by
  the active platform path.
- [x] Correct file-handle error handling and path construction.
- [x] Implement monotonic timing and deterministic frame deltas.
- [x] Make IOP reset and module loading reliable across LaunchELF and PCSX2.
- [x] Add host diagnostic logging and useful on-screen fatal-error output.

## 0.4.0 — Video and Frame Pacing

- [x] Correct GS DMA transfer sizes and buffer alignment.
- [x] Introduce VSync and double buffering.
- [x] Provide an efficient 320-pixel internal resolution scaled through the GS
  while retaining the sharper 640-pixel profile.
- [ ] Support NTSC, PAL, and 480p with correct aspect ratios.
- [x] Eliminate tearing on the validated NTSC path.
- [ ] Validate 60/50 Hz frame pacing across NTSC, PAL, and 480p.
- [ ] Correct sky-texture movement when camera pitch changes.

NTSC boot and gameplay are now validated in PCSX2 and on real hardware. Both
640x224 and hardware-scaled 320x224 profiles have been measured on both
targets. The NTSC display origin, status bar, and menu scaling have also been
corrected; PAL and 480p remain to be validated.

## 0.5.0 — Experimental GS Renderer

- [x] Add a separate experimental build profile while preserving the software
  renderer as the default and fallback.
- [x] Convert Quake BSP faces into persistent GS-ready convex polygons with
  base-texture and local lightmap coordinates.
- [x] Present the indexed software framebuffer as a PSMT8 GS texture through
  a shared CLUT, eliminating the EE-side RGBA expansion.
- [x] Stream visible 8-bit Quake textures into a bounded PSMT8 LRU cache
  through the shared palette CLUT.
- [x] Traverse the software-visible BSP surface set and submit a bounded
  world batch grouped by resident base texture.
- [ ] Transform and submit textured triangle fans through VU1/GIF.
- [x] Add a shared 16-bit GS depth buffer with a per-frame clear and hardware
  depth testing for the experimental world batch.
- [x] Preserve the software-rendered view model in a transparent layer
  composited after direct GS world surfaces.
- [x] Carry lightmap dimensions, sample/style references, and dynamic-light
  state with every selected GS world surface.
- [x] Validate static lightmap upload, perspective coordinates, and blending
  on one isolated GS world surface.
- [x] Blend static lightmaps across every eligible surface in the bounded
  direct-world batch.
- [x] Cache static lightmaps persistently in a VRAM-safe eight-slot LRU cache.
- [x] Rebuild, upload, and blend dynamic lightmaps through the bounded GS
  lightmap cache without disturbing static cache hits.
- [ ] Port sky, turbulent water, alias models, sprites, particles, and the
  view model, retaining the software path until feature parity is reached.
- [ ] Compare image correctness and frame timings in PCSX2 and on real PS2
  hardware before making the GS renderer the default.

The current v0.5.0 hybrid keeps software rendering as its correctness base,
presents the 8-bit framebuffer through a palette-indexed GS texture, and can
then draw a bounded set of visible BSP surfaces directly through GIF using
resident PSMT8 textures, cached static lightmaps, and hardware depth testing.
Static and dynamic lightmaps now share the experimental GS world path. VU1
transformation and direct GS rendering of alias models remain before the
hardware renderer can replace the corresponding software passes. Until then,
changed
software view-model pixels are captured into a transparent PSMCT32 layer and
composited after the direct world batch.

## 0.6.0 — Input

- [ ] Implement stateful DualShock 2 button handling.
- [ ] Add analog movement, analog look, dead zones, and sensitivity controls.
- [ ] Support simultaneous button combinations.
- [ ] Preserve optional USB keyboard and mouse support.
- [ ] Add configurable bindings with sensible PS2 defaults.

## 0.7.0 — Audio

- [ ] Replace or validate the archived SDL audio backend.
- [ ] Stabilize DMA mixing, latency, and shutdown behavior.
- [ ] Add volume controls and underrun diagnostics.
- [ ] Decide and document the supported music playback path.

## 0.8.0 — Storage and Game Content

- [x] Validate USB mass-storage loading on real hardware.
- [ ] Add memory-card save support with clear failure messages.
- [ ] Validate shareware and registered data layouts.
- [ ] Support command-line mods without hard-coded device paths.

## 0.9.0 — Performance and Compatibility

- [ ] Profile representative maps on real hardware.
- [x] Optimize indexed palette conversion before framebuffer uploads.
- [x] Reduce software renderer Z-span and perspective-correction costs.
- [ ] Reduce renderer stalls and unnecessary full-frame work.
- [ ] Run long-session, save/load, demo, and map-transition tests.

## 0.10.0 — Release Candidate

- [ ] Test on multiple PS2 revisions and common launch methods.
- [ ] Complete NTSC, PAL, and 480p compatibility matrices.
- [ ] Resolve release-blocking crashes, corruption, audio, and input defects.
- [ ] Write user-facing installation and troubleshooting documentation.

## 1.0.0 — Stable

- [ ] Publish a reproducible, hardware-validated release.
- [ ] Maintain stable save compatibility within the 1.x series.
- [ ] Document known limitations and supported configurations.

## Definition of “stable”

Version 1.0.0 requires successful real-hardware testing, correct video timing,
working sound and controls, reliable save/load behavior, and completion of the
original Quake campaign without a release-blocking defect.
