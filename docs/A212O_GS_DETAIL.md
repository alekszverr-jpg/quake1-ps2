# A212O detailed GS benchmark

Build: python tools/build_a212o_gs_detail.py
Artifact: quake-a212o-demo1-gs-detail-no-vsync.elf
SHA256: 1BB2B0B355ECD3F1628C88427FD2B64F52747803D2BF8E48F5A5C9F7619410A1

Same A212O renderer and demo1 benchmark, with --gs-profile added. Gameplay
rendering and existing fixes remain unchanged. Warmup, three measured runs,
no-VSync presentation and GS FINISH completion policy are retained.

The final screen displays GS stages and path counts instead of the coarse
whole-frame stage summary. New Texture transfers bucket measures upload_image:
SDK packet construction, cache flush, GIF DMA send and DMA wait. Its duration
is subtracted from the parent bucket, keeping the breakdown exclusive. Uploads
outside gs_put_image8's measured frame are excluded. Water upload now primarily
contains wrapper/staging overhead, while the transfer itself is in Texture
transfers. World and Entities/masks/weapon likewise exclude their transfers.
GS finish wait remains separate. These CPU-clock timings do not isolate pure
GPU execution or overlap; FINISH reflects outstanding work after submission.

Profiler-only code: GP_UPLOAD bucket, frame-active gating and upload timer.
Results layout uses six rows per column; all eleven GS counters fit at NTSC224.
Both unprofiled gameplay and original A212O benchmark retain their renderer
behaviour. Existing baseline ELF artifacts are preserved.

Validation: EE build/link/pack pass; production transfer timer test verifies
parent subtraction, stage sum equals total, outside-frame exclusion and reset.
Existing benchmark lifecycle/GS-profile result and pacing checks pass. The
result-count assertion was updated for the additional transfer row. Runtime
measurement remains pending.

Run in PCSX2 with the same settings as baseline A212O: Native, anisotropic
filtering off, unchanged speed limiter. Send final DEMO1 BENCH COMPLETE screen.
Profiler overhead may slightly affect FPS; this build is for locating costs,
not a claim of performance improvement. Hardware tests deferred by user.

## PCSX2 result supplied by user

Combined 17.72 FPS; runs 17.71/17.72/17.72, 969 frames each.
2901 samples: GS 2874, GS water 537, Software 27, Warp 0, Held 0.

| GS stage | Mean ms/frame |
|---|---:|
| Base upload/draw | 0.017 |
| World excluding transfers | 6.338 |
| Water tile/RGBA | 0.470 |
| Water upload wrapper | 0.002 |
| Water draw | 0.200 |
| Entities/masks/weapon excluding transfers | 2.426 |
| HUD/metrics overlays excluding transfers | 0.267 |
| GS finish wait | 0.013 |
| Present rest | 0.004 |
| Texture transfers | 1.114 |
| GS total | 10.906 |

The stage sum is 10.851 ms (0.055 ms below displayed total), worth accounting
for when interpreting precision. This is not evidence of a hardware GS bottleneck:
final FINISH wait is very small in PCSX2; upload DMA waits are in transfers, and
packet submission waits remain in their draw stages. World alone is ~58% of GS
total. Source audit confirms per-surface base material packets and paired base/
lightmap geometry packets; reducing submission overhead is a candidate, keeping
paired depth/blend order intact. The prior Scan + surfaces ~22.47 ms remains a
larger overall target than presentation. PCSX2 conclusions do not establish
real-hardware cost distribution. No optimization speedup claimed yet.
