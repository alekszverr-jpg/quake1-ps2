# A163L demo1 ENT profile

## Detailed alias profile

The user supplied the detailed PCSX2 result: 969 frames per run,
76.10/75.98/75.88 seconds, Combined 12.75 FPS, 2904 ENT samples. Mean ms:
Other 1.227; model setup/rest 0.362; Software raster 2.351; GS preparation
2.178; mask scan 0.943; vertex transform/project 1.299; triangle loop/clip
2.423. The split alias portions total 4.084 ms, close to the coarse 4.036 ms.
The seven rows are readable. Triangle-loop time includes more than clipping;
do not attribute it entirely to the clipper. Follow-up experiment: [A164R](A164R.md).

Next diagnostic: `quake-a163l-demo1-ent-detail.elf`, labelled `ENT DETAIL`.
Launch beside id1 and photograph the seven timing rows after the usual warmup
and three measured runs. Runtime results remain pending.

Build with the previous flags plus `--ent-profile-detail`. It requires
`--ent-profile` and uses a separate output directory ending `-ent-profile-detail`.
The coarse ELF remains unchanged. New rows split the former ENT_ALIAS bucket:

- Alias model setup/rest: model data, skin/frame/lighting/matrix setup and
  remaining work outside the two preparation functions.
- Vertex transform/project: preparation of vertex arrays, transformation,
  projection and per-vertex clip flags, in both clipped and unclipped paths.
  The general path's initial capture-abort bookkeeping is included here.
- Triangle loop/clip: triangle iteration, rejection, clipping and model queue
  finalization. Nested rasterization and GS payload capture are excluded.

The remaining four categories retain their definitions below. These are
exclusive durations, not inclusive parent totals. Extra timing calls add
overhead, so do not interpret FPS changes between diagnostic versions as wins.

Host tests cover nested vertex/triangle/capture/raster categories with exact
exclusive totals, warmup exclusion, aggregation and all 15 text rows staying
within 640x224 without overlap. All four benchmark variants pass. NTSC 640
compile/pack and Python syntax pass. Log: `build/a163l-ent-detail.log`.
Memory headroom: 848680 bytes. Packed ELF: 322644 bytes.
SHA256: `8927513C68262C74F783623856F03DE77EDAAB5FD44EC3D8EBDF8A940BE2E9FB`.

## Coarse profile observation

User screenshot reports 969 frames per run, 76.17/75.93/75.90 seconds,
Combined 12.75 FPS and 2904 sampled ENT passes. Mean ms: Other 1.227,
Alias setup/transform/clip 4.036, Software raster 2.352, GS triangle preparation
2.179, mask clear/overlay scan 0.943. Their sum is 10.737 ms. The coarse alias
bucket is largest, motivating the detailed diagnostic. These are instrumented
PCSX2 measurements, not uninstrumented hardware timings.

## Original coarse diagnostic

Dedicated diagnostic build: `quake-a163l-demo1-ent-profile.elf`.
Place beside the same `id1` folder and launch as with the v2 benchmark. Leave
controls untouched through one warmup and three measured demo1 runs. Photograph
the complete final screen, including the five ENT mean-ms rows and sample count.
Runtime verification remains pending.

## Measurements

This profile retains A163L rendering. Timing is active only inside the ENT
region around entity capture begin, R_DrawEntitiesOnList and capture end.
Weapon rendering outside this region does not contribute. Per-run counters
reset on timedemo launch; only the three measured runs enter the aggregate.
Loading and the initial timedemo frame are excluded. The denominator is the
explicit count of sampled ENT render passes, which can differ from Quake's
reported timedemo frame count.

Buckets are exclusive, with parent timing suspended across nested categories:

- Other: entity-list work, bbox culling, world light lookup, dynamic lighting,
  sprites and remaining work outside R_AliasDrawModel.
- Alias setup/transform/clip: R_AliasDrawModel excluding raster and capture;
  includes skin/frame/lighting setup, transformations, clipping, triangle
  iteration and GS model begin/commit bookkeeping.
- Software raster + Z/mask: D_PolysetDraw and D_PolysetDrawFinalVerts,
  including triangle/span setup, color, Z tests and exact pixel mask writes.
- GS triangle preparation: R_AliasProbeFinalTriangle, including face rejection,
  payload assembly and the GS capture queue call. Does not measure GS hardware,
  texture upload or presentation DMA, which occurs outside ENT.
- Mask clear/overlay scan: the capture begin/end section, including sparse
  mask clearing and conversion to the indexed Software overlay.

The final screen reports accumulated seconds * 1000 / sampled render passes.
The five rows sum to the instrumented ENT region mean (apart from rounding).
Sys_FloatTime calls and wrappers perturb the workload; especially frequent
triangle calls can inflate small buckets. This build identifies major costs,
not small percentage wins. Its FPS must not be compared directly to the
uninstrumented v2 benchmark as an optimization result.

## Build and validation

Build the A163L demo1 benchmark with `--ent-profile`; this requires
`--demo1-benchmark --gs-alias-local-steps` and enables `PS2_ENT_PROFILE`.
Output: `build/ntsc-gs-a163l-640-demo1-bench-ent-profile`.
Log: `build/a163l-ent-profile.log`.
Memory audit: 848936 bytes after executable, arena and SDK stack.
Packed ELF size: 322580 bytes.

`tools/test_demo1_benchmark.py` now also compiles a profiling variant. It tests
actual timer functions with a deterministic clock: excluded first frame,
inactive calls, nested categories, exclusive totals, warmup exclusion and
three-run aggregation. Drawing checks verify all 13 result lines fit 640x224.
All three benchmark variants pass, as do Python syntax and NTSC compile/pack.
Tests use host stubs and do not validate PS2 timer overhead or rendered visuals.
