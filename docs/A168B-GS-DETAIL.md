# A168B GS detail benchmark

A168B user measurements: 12.11 FPS normal, 12.10 FPS profiled. GS submit/wait
21.161 ms and total frame 82.694 ms. No measurable improvement over A167S;
the packet-overhead hypothesis was not supported by this PCSX2 run.

New --gs-profile requires --frame-profile and --gs-turbulent-batch. Renderer
settings remain A168B. Adds exclusive CPU wall-time boundaries inside put_image8:
base framebuffer upload/draw, world, water generation/RGBA conversion, water
upload, water state/geometry, entities/masks/weapon, HUD/metrics, VSync, remaining
presentation work, and total put_image8. DMA waits are included in their stages;
these are not isolated GPU execution measurements. Timer overhead can change FPS.

Per measured frame counters:

- GS: direct_scene and atomic world colour ready.
- GS water: subset of GS frames with queued turbulent surfaces.
- SW: complement of GS, including underwater warp and rejected queues.
- Warp: frames flagged r_frame_warped; subset information, not an extra mode.
- Held: final presentability gate retained the previous front buffer.

All durations are mean milliseconds across all sampled frames, including zeros
for stages not executed. Counters use the same sample gate as the frame profiler;
the first eligible frame seeds timing, warmup is excluded, and three runs combine.
Water-specific Software fallback reasons are not distinguished by these counters.

Build: python tools/build_a168b_gs_profile.py. ELF:
quake-a168b-demo1-gs-detail.elf. Source command/log in build/a168b-gs-detail-*.
Host benchmark tests pass ten variants, including GS stage accounting, counter
reset/sample gating and result-screen layout. EE build and memory audit pass.
Performance run pending; send the final GS DETAIL screen.
