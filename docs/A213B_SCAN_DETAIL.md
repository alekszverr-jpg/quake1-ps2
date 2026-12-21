# A213B Scan + surfaces breakdown

Build: python tools/build_a213b_scan_detail.py
Artifact: quake-a213b-demo1-scan-detail-no-vsync.elf
SHA256: EF3ABF39095D1B8F9E1993F353AB63DC33109DA8E1C6AC2CF2338A9C7938606E

Uses existing scan/colour timing instrumentation and the exact A213B renderer,
including paired packet batching. No rendering implementation change. Compared
to GS-detail command, only --gs-profile and --frame-summary are removed, and
--scan-profile, --color-profile, --scan-summary added. Warmup, three timed demo1
runs, view100/FOV90 and uncapped presentation remain.

Final screen: Surface cache, Colour TOTAL, Software Z, Surface rest,
Scan/audio rest, SCAN TOTAL, and ordinary, water, sky, background colour times.
Colour subcategories sum to Colour TOTAL; they are not additional costs.
Surface rest is surface draw duration minus cache/colour/Z timers, including
GS capture/clipping and unassigned surface work. Scan/audio rest is total scan
minus surface draw time, including edge/span processing and audio callbacks;
it must not be interpreted as a direct edge-only timer. Profiling overhead
and residual rounding are included. Deferred work outside the measured scan
interval is not captured as Software colour here.

Build/link/pack and command renderer parity pass. Existing production benchmark
lifecycle and scan/colour aggregation checks pass. Runtime measurement pending.

Run in PCSX2 with unchanged A213B settings and send final result screen. Use
SCAN TOTAL and its breakdown to pick the next actual optimization; FPS from
this differently instrumented build is not itself a renderer speedup comparison.

## User PCSX2 result

Combined 18.01 FPS, runs 18.02/18.01/18.01, 2901 samples.

| Stage | Mean ms/frame |
|---|---:|
| Surface cache | 5.078 |
| Colour TOTAL | 7.764 |
| Software Z | 2.579 |
| Surface rest | 3.802 |
| Scan/audio rest | 3.321 |
| SCAN TOTAL | 22.544 |
| Colour ordinary/flat | 6.804 |
| Colour water/portal | 0.960 |
| Colour sky | 0.000 |
| Colour background | 0.000 |

First five buckets sum exactly to SCAN TOTAL. Ordinary and water colour
subcategories sum to Colour TOTAL. Colour is ~34.4% of scan time; cache is
~22.5%; combined ~57%. These timings measure existing d_drawspans/turbulence
paths, including lazy span processing, not just final framebuffer writes.
D_DrawSurfaces still builds surface cache, invokes lazy d_drawspans and writes
CPU Z, even when GS owns colour. Next investigation should determine how much
ordinary surface work can be skipped while retaining Software Z for entity
visibility masks and complete fallback. Do not blindly remove CPU Z/masks.
FPS differs under changed instrumentation and is not a new optimization result.
