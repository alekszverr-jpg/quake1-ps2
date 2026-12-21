# Quake for PlayStation 2

## v0.5.0-alpha.1 (A320G) - Native GS renderer

Experimental NTSC 640x224 gameplay build. Native BSP and brush rendering,
lightmaps, alias models and underwater distortion, analog-stick controls,
crosshair and diagnostics options. Optimized clipping, material grouping,
dynamic brush lighting and paired GS geometry.

PCSX2 DEMO3: 45.85 FPS (A316L 40.58 FPS), all 1090 frames native.
34 DEMO3 checkpoints, six underwater/menu checkpoints and 300 E1M1
world-region captures match A319B. Physical PS2 validation is pending.

Build: `python tools/build_a320g_release.py`. Use the packed gameplay ELF
with your own id1 directory. [Measurements and validation](docs/A320G.md).

## A273P: protect future world base textures (2026-10-26)

Normal A272F child. Prefer fitting unprotected cache victims while later world
groups still need resident keys; release protection as groups are consumed.
Retain original LRU fallback, draw order, wide lanes, mutable refreshes and DMA
ordering. No extra VRAM or pixel cache.60-frame actual dispatch/pixel checks
reduce synthetic uploads1799->829; water/benchmark and PS2 build pass.
Device: both views15FPS/66.9ms; demanding H22 M8 A7, hall H12 M0 A0.
Policy works, no additional FPS gain established; moving visual checks pending.
Artifact:`quake-a273p-gameplay.elf`.
Details:[docs/A273P.md](docs/A273P.md).

## A272F: avoid duplicate first-refresh upload (2026-10-25)

Normal A270S child. A Refresh miss already converts/uploads in Touch: omit its
immediate identical repeat. Refresh hits still upload changed source pixels.
No retained pixel cache or new VRAM. RF SKIP reports completed omitted repeats.
Actual2040-call full state/pixel comparison and520 SDK DMA cases pass, as do
water/benchmark and PS2 build. Device: demanding15FPS/66.8ms, RF SKIP5,
versus nearby A270S12FPS; visible set differs336 vs358. Hall15FPS/66.9ms,
RF SKIP0, matches reference. User reports no new visual issue (2026-10-26);
A272F is the current device-checked normal reference.
Artifact:`quake-a272f-gameplay.elf`. Details:[docs/A272F.md](docs/A272F.md).

## A271R: exact NPOT column maps and row copies (2026-10-25)

Normal A270S child. Precompute source columns once per conversion; reuse identical
completed rows and copy full source rows when width is unchanged. No persistent
pixel cache or new VRAM;1024-byte call-local table (EE total frame1120 bytes).
Full48.6M-pixel equality,2000 complete cache upload traces, water/benchmark and
PS2 build pass. Device: demanding12FPS/83.4ms (unchanged); hall14.6FPS/68.5ms
versus A270S15FPS/66.9ms. Visible sets differ; no extra gain established.
A270S remains the reference; A271R is not promoted as a proven speedup. Artifact:`quake-a271r-gameplay.elf`. Details:[docs/A271R.md](docs/A271R.md).

## A270S: exact faster NPOT resampling (2026-10-25)

Normal A265R child without nested timing. Replace resampling coordinate divisions
by exact power-of-two shifts; preserve pixel mapping, POT bypass, fresh refresh
payloads, cache/VRAM/DMA and water behavior.174763 coordinate checks,1553 complete
image comparisons (48.6M texels),2000 full cache upload traces and PS2 build pass.
EE disassembly confirms divisions replaced by shifts. Device demanding view:
12FPS/83.5ms, GS46.0, PAGE3 DRAW358 FALL0 KEEP35, versus prior nearby A265R
10FPS/100.3ms. Visible set differs339->358; exact percentage unconfirmed.
Hall:15FPS/66.9ms, GS25.7, PAGE4 DRAW390 FALL0 KEEP0; matches the earlier
hall reference. User reports A270S looks normal; no new visual issues reported. Artifact:`quake-a270s-gameplay.elf`. Details:[docs/A270S.md](docs/A270S.md).

## A269D: low-frequency cache and resampling audit (2026-10-25)

Separate A266D child without per-face geometry/material clocks. Split group
cache preparation from NPOT resampling; count hits/misses/refreshes/evictions,
POT/NPOT work and actual base uploads. Preserve the exact transfer pixel bytes.
Actual2000-call full payload/counter/partition checks, DMA/residency, benchmark
and PS2 build pass. Device: RESMP45.38ms vs CACHE0.22;10 NPOT conversions,
29 misses/evictions,5 refreshes,34 base uploads, E0. Next optimize exact
resampling arithmetic; no optimized-build speedup claimed yet.
Artifact:`quake-a269d-gameplay.elf`. Details:[docs/A269D.md](docs/A269D.md).

## A268D: material/cache/group and timer overhead (2026-10-25)

Diagnostic A267D child. Add exclusive base/lightmap material, per-group texture
preparation and group-index timing. Nested geometry/uploads/submissions subtract
once. A64-empty-scope probe runs outside WORLD; results are not auto-corrected.
Actual2400-case full AD equivalence, nested timing/probe, DMA/residency,
benchmark and PS2 build pass. Device: CACHE46.06ms, MAT B1.18/LM4.76,
GEOM10.57, REST25.83; PROBE64 costs1.82ms, N738, E0. Cache preparation is the
largest classified scope; timer overhead is material. No FPS gain claimed. Artifact:`quake-a268d-gameplay.elf`.
Details:[docs/A268D.md](docs/A268D.md).

## A267D: isolate world state submission and geometry (2026-10-24)

Diagnostic A266D child. Separate direct packet cache/send/wait times and
exclusive geometry from the55.48ms world residual. Nested submissions are
subtracted once. State routing includes packets reached in native WORLD;
remaining REST includes material/grouping/sky work and overhead.
Actual2400-case complete AD equivalence, timing partition, DMA/residency,
benchmark presentation and PS2 build pass. Device demanding scene: GEOM10.08ms,
STATE cache/send/wait0.11ms, REST55.10, E0. Residual remains dominant; hall pending.
No FPS gain claimed. Artifact:`quake-a267d-gameplay.elf`. Details:[docs/A267D.md](docs/A267D.md).

## A266D: profile the current resident-page path (2026-10-24)

Diagnostic A265R with existing page/world/packet timing enabled on its fast,
safely retained pages. Separate profile/artifact and A266D overlay; normal A265R
remains available. Actual pixel/upload/counter and complete DMA trace comparisons
pass, including active timing; PS2 build passes. No FPS gain claimed.
Demanding-scene diagnostic: WORLD60.72ms, REST55.48, FILL1.46, page DMA0.11,
PG3 E0. Next isolate direct state sends/waits from CPU work; hall pending.
Artifact: `quake-a266d-gameplay.elf`. Details:[docs/A266D.md](docs/A266D.md).

## A265R: proven base-upload/page separation (2026-10-24)

Normal A264F parent. Retain atlas pixel residency only for PSMT8 uploads wholly
inside recorded base-cache slots disjoint from the atlas's full GS word range.
Unknown/overlap/format/stride/size cases retain invalidation. Existing executed
DMA transfers, flushes/waits, VRAM allocation and frame/batch ownership remain.
KEEP reports proven retentions. Range/pixel/DMA/counter tests and PS2 build pass.
Demanding-view device result:10FPS/100.3ms, GS64.6, PAGE3 DRAW339 FALL0 KEEP33.
Prior A264F nearby view:8.6FPS, PAGE26 DRAW336; camera differs slightly, so exact
percentage is unconfirmed. Hall15FPS comparison and broader visual checks pending.
Artifact: `quake-a265r-gameplay.elf`. Details:[docs/A265R.md](docs/A265R.md).

## A264F: faster page CPU preparation (2026-10-24)

Normal A262P build without A263D timers. Resolve page rectangle/scales once per
geometry call, and fill page interiors/gutters by rows. Planning, page pixels,
STQ arithmetic order, packets, uploads, VRAM and A259N water behavior remain.
Full page and ordered AD byte comparisons pass; synthetic lookups92556->3616.
PS2 build passes. Device hall:15FPS/66.9ms, GS25.6ms, PAGE4 DRAW390 FALL0.
Recovers A262P12FPS regression; matches A260L/A258C15FPS, with no established
gain beyond that earlier baseline. Broader visual checks remain unconfirmed.
Second scene:8.6FPS/116.4ms, EE33.8 versus GS81.2, PAGE26 DRAW336 FALL0.
Prioritize page/GS-stage investigation there; it is a different view, not a
measured regression against the hall.
Artifact: `quake-a264f-gameplay.elf`. Details:[docs/A264F.md](docs/A264F.md).

## A263D: page / packet timing diagnostic (2026-10-24)

A262P regressed to12FPS despite4 page uploads. A263D partitions world time into
plan/fill, page-chain build/cache/send-wait, standalone packet cache/send-wait,
other uploads and residual work; VSync is separate. Same82-row overlay and
completed-frame snapshot. No transfer/wait/FINISH or rendering policy changes.
Actual timing/command/pixel/DMA tests and PS2 build pass. Device E0:WORLD17.91ms,
PLAN1.00 FILL2.36, page phases0.19, packet phases1.54, REST12.81, VSYNC13.99.
Transfer bandwidth is not established as the primary cause; reduce/compare CPU
preparation and residual world work. Instrumented FPS is not an optimization result.
Artifact: `quake-a263d-gameplay.elf`. Details:[docs/A263D.md](docs/A263D.md).

## A262P: streamed lightmap pages (2026-10-24)

Packs ordinary lightmaps in draw order into128x128 pages with edge gutters.
One64KiB GS page replaces the old eight8KiB slots; existing joined DMA ordering,
completion waits, paired coverage and A259N water fix remain. Brush/span and
failed-plan cases keep per-face streaming. PREV LM PAGE/DRAW/FALL counts actual
page uploads and selected paths. More padded bytes trade for fewer transfers.
Planner/pixel/material/geometry/DMA tests and PS2 build pass. Device hall
regresses to12FPS/83.6ms despite PAGE4 DRAW390 FALL0 (GS41.8ms).
Experimental regression; A260L/A258C15FPS remains the performance reference.
Artifact: `quake-a262p-gameplay.elf`.
Details:[docs/A262P.md](docs/A262P.md).

## A261D: lightmap content diagnostic (2026-10-24)

Counts exact distinct/repeated lightmaps in actual draw order, byte totals,
hypothetical eight-slot LRU hits and128x128 shelf pages with1px gutters.
Completed-frame rows stay within82 pixels. A260L rendering/upload policy and
A259N near-water fix remain. Observer adds CPU work; this is not an FPS build.
Identity/LRU/packing oracles, actual draw/DMA equivalence and PS2 build pass.
Device:390 requests,374 unique,16 duplicates; ideal8 hits13; PAGE1286;
BATCH1 BAD0. Small content-cache benefit; investigate atlas/page batching.
Artifact: `quake-a261d-gameplay.elf`. Details:[docs/A261D.md](docs/A261D.md).

## A260L: consecutive exact lightmap reuse (2026-10-11)

Built on user-checked A259N water coverage. Adjacent lightmaps with identical
address, dimensions and every pixel reuse the resident fixed-slot texture.
Any upload or batch boundary invalidates reuse; material, geometry, barriers,
VRAM and pacing remain. PREV LM REUSE reports skipped/attempted uploads.
Actual draw/pixel/invalidation and DMA tests plus PS2 build pass. Device hall
remains15FPS/66.9ms: reuse6/390 (1.54%), CHAIN384. No observable FPS gain.
A258C remains the measured performance improvement.
Artifact: `quake-a260l-gameplay.elf`. Details:[docs/A260L.md](docs/A260L.md).

## A259N: near-water coverage fallback (2026-10-11)

Visible water closer than the native5-unit plane now keeps the complete Software
frame, including wholly near-clipped polygons previously skipped as absent.
Frustum-only absence and clipped-out near vertices remain distinct from failure;
distant water queue traces match exactly. Existing world/DMA paths retain A258C.
Actual water/caller, recovery and presentation tests plus PS2 build pass. User
confirmed the pre-submersion magenta strip is gone in A259N. Close-water Software
frames can be slower; no new FPS measurement was reported.
Artifact: `quake-a259n-gameplay.elf`. Details:[docs/A259N.md](docs/A259N.md).

## A258C: joined world/texture DMA chains (2026-10-11)

Device: exact hall15 FPS/66.9ms, up from12/83.6; CHAIN JOIN390. User reports
normal gameplay with a pre-existing near-water magenta coverage defect. A258C
is the checked hall performance reference; A259N fixes the reported near-water
coverage defect, as confirmed by the user.

A257P hall:67.47ms work +16.06ms VSync, no host-filter rejects. A258C prefixes
pending world GIF commands to the following texture chain, retaining command
order, TEXFLUSH and a completion wait for all referenced buffers. One separate
send/cache flush/wait is removed per join. Descriptor storage adds16 EE bytes;
VRAM and VSync retain existing policies.1200 full GIF traces and legacy
packet/upload/tail/presentation checks plus PS2 build pass; device result pending.
Artifact: `quake-a258c-gameplay.elf`. Details:[docs/A258C.md](docs/A258C.md).

## A257P: host/presentation pacing audit (2026-10-11)

A256B exact-camera hall remains12FPS/83.6ms. Source host filter caps at72FPS,
and ordinary present calls VSync once. A257P adds three clocks per frame and
previous completed FRAME/WORK/WAIT/GAP, host-filter counts and raw/effective
simulation deltas. Existing82-row overlay size and all pacing/render policies
remain. Actual host/present equivalence and snapshot tests plus PS2 build pass.
Artifact: `quake-a257p-gameplay.elf`. Details:[docs/A257P.md](docs/A257P.md).
Device diagnostic result pending; accepted broad baseline remains A241S.

## A256B: batch adjacent world packets (2026-10-11)

A255C hall stays12 FPS/83.6ms, while coarse WLD drops26.5->22.4ms.
A256B holds ordinary paired drawing packets across faces, drains before every
texture upload and world-pass exit, and isolates brush/span helpers. Pair buffer
512 writes adds4KiB EE RAM; scratch and VRAM retain existing sizes. Binary ordered
GS/transfer traces match over2400 cases, reducing synthetic sends3621->2888.
Upload/lighting/presentation checks and PS2 build pass; device result pending.
Artifact: `quake-a256b-gameplay.elf`. Details:[docs/A256B.md](docs/A256B.md).

## A255C: reuse native world clipping (2026-10-11)

A254D identifies repeated visibility/capture geometry work in the start hall.
A255C reuses the completed attributed native BSP clip, retaining absence versus
failure and all UV/projection/resource/recovery gates. Water, sky and brushes
keep their existing paths. Exact queued vertex comparisons over2400 cases,
recovery/packet/sky/presentation checks and PS2 build pass. Normal ELF has no
fine timers; device performance and visual check pending.
Artifact: `quake-a255c-gameplay.elf`. Details:[docs/A255C.md](docs/A255C.md).

## A254D: exclusive world/GS stage audit (2026-10-11)

A253L hall stays near12 FPS despite confirmed LM-CHECK0/LM-DRAW390. A254D adds
opt-in exclusive timing for PVS/capture/clipping/projection/queue/preflight,
lighting, coverage/geometry/materials, packets/transfers, DMA and VSync. Completed
snapshots retain recovery work; ERR flags scope imbalance. Four-way geometry
trace equivalence and nested timing/recovery/presentation checks plus PS2 build
pass. Rendering and VRAM policies retain A253L; frequent timers affect FPS.
Artifact: `quake-a254d-gameplay.elf`. Details:[docs/A254D.md](docs/A254D.md).
A254D diagnostic:4.6 FPS, PATH1 RES NONE ERR0; timings perturb the scene. Accepted baseline remains A241S.

## A253L: remove redundant lightmap residency uploads (2026-10-11)

A252T's OTHER classifier omitted the final lightmap stream: 390 of its 400 calls
were second lightmap uploads. A253L preserves preflight/stage replay and validates
the fixed draw destination, then skips unused residency transfers. Final paired
geometry and streaming uploads remain unchanged. Host checks reduce 390-face
lightmap transfers from 780 to 390 with identical streamed payloads; both PS2
builds pass. Normal and corrected nine-class audit ELFs are available. Device
performance/visual result pending; accepted baseline remains A241S.
Details: [docs/A253L.md](docs/A253L.md).

## A252T: texture transfer/preparation audit (2026-10-11)

A251W hall reaches native promotion at about 12 FPS versus A250R 8.4 in live
screenshots. A252T adds opt-in per-class upload count/bytes/time, NPOT/light/sky
preparation timings and completed-segment snapshots. The diagnostic native overlay
now includes all 106 rows; its former 82-row cutoff hid PATH/RES. Rendering and
VRAM layout retain A251W. Host transfer traces, cache/sky/geometry/recovery and
presentation checks plus PS2 build pass. Diagnostic timer and panel overhead can
affect FPS. Device result pending; accepted baseline remains A241S.
Details: [docs/A252T.md](docs/A252T.md). Artifact: `quake-a252t-gameplay.elf`.

## A251W: bounded wide base-texture lane (2026-10-09)

A250R hall rejected a 288x64 source against the 256-wide cache bound. Opt-in
`--gs-wide-texture-slot` replaces slot zero with 512x128, retaining its 64 KiB
PSMT8 allocation; ordinary textures use 23 unchanged 256x256 slots. Cache lookup,
eviction, dry preflight, upload pitch and all cache TEX0 bindings agree on lane
shape. Existing normalized ST and NPOT nearest resampling are preserved; brush
clamp bounds now cover the full uploaded power-of-two extent. Source sizes above
512x128 in the wide lane retain Software fallback. Actual allocation/cache/
resample/preflight/material tests, existing geometry/recovery/sky/presentation
checks and PS2 build pass. Device hall FPS and visuals pending. Artifact:
`quake-a251w-gameplay.elf`. See [A251W](docs/A251W.md).


## A250R: retain start-hall resource preflight evidence (2026-10-09)

A249S hall: ~8.5 FPS, PATH 3 / F0R5, FIRST NONE, DROP/REJECT/UNSAFE 0,
SKIP 12 / SKY 307. Sky capture succeeded; ordinary resource preflight now blocks
native presentation, so native sky visuals remain unvalidated. A250R adds a
read-only snapshot of the resource subreason, dimensions, completed lightmaps
and staged texels before recovery resets them. New row `RES ...` fits a 106-pixel
metrics background. Rendering decisions match A249S. Snapshot/reset/label,
native sky and presentation tests plus full PS2 build pass. Hall reproduction:
RES BASE/ATLAS 288x64, LM 68 / STAGE 3942; the 256-wide base texture slot
rejects this source. Next target bounded wider texture support across cache,
upload and TEX0 binding. Artifact `quake-a250r-gameplay.elf`. See [A250R](docs/A250R.md).


## A249S: native animated sky with shared BSP depth (2026-10-09)

Opt-in gameplay `--gs-native-sky` extends A248C. Sky faces inside the view are
clipped, projected and split into bounded 16x16 screen cells. GS draws their
animated texture with actual BSP inverse depth before ordinary world geometry;
walls, brushes and native entities use the same depth buffer. The existing
Quake sky tile generator supplies the animated masked layers. Close/invalid
faces, queue overflow or missing VRAM retain complete Software recovery.
Actual capture, ray/tile, coverage/depth, packet and recovery tests pass; full
PS2 build passes. New audit `SKY` reports staged triangles. Hall FPS and sky
visuals in PCSX2, and real PS2 checks, are pending. Artifact:
`quake-a249s-gameplay.elf`. See [A249S](docs/A249S.md).


## A248C: cull proven absent sky/background before Software forcing (2026-10-07)

Opt-in `--gs-unsupported-face-cull` extends A247H gameplay. Unsupported sky or
background polygons are clipped against Quake's four common view planes before
forcing Software. Only a proven empty result is skipped; visible, partial,
invalid or overflow cases keep the original fallback. The native near=5 plane
is deliberately excluded because Software can draw closer. New live `SKIP`
counts these absent faces. Actual capture/clipping tests, recovery/gate/audit
and benchmark-presentation checks pass; full PS2 build passes. PCSX2 hall: ~7.9 FPS, PATH 3 / FIRST SKY, SKIP 12, DROP 9. Off-view
culling works, but remaining sky still triggers late Software recovery; no
substantial hall speedup. Next target native sky with correct depth/occlusion. Artifact:
`quake-a248c-gameplay.elf`. See [A248C](docs/A248C.md).


## A247H: live start-hall native rejection audit (2026-10-07)

User screenshot on A246P: ~8.1 FPS / 123.9 ms frame; CPU scan/surface work is
large, GS ~12.1 ms, with F0R3. Reason 3 includes explicit Software forcing as
well as queue drops; it does not alone identify capacity. Native benchmark
success does not establish the same path in the start hall. New gameplay-only
`--start-hall-audit` captures gate/finalize/first-force/surface evidence before
recovery resets it and displays PATH/GATE/FIRST/SUB plus rejection counts.
Actual gate/snapshot/reset/decoding and existing recovery/presentation tests pass;
full PS2 build passes. Hall reproduction: PATH 3 / GATE 0 / FIRST SKY / MASK 2,
DROP 21, REJECT/UNSAFE 0. Explicit sky force triggers late Software recovery;
source rejects sky before near/frustum clipping, so off-screen sky can block
native drawing. Triggering face visibility remains to be checked; next target
conservative unsupported-face clipping, retaining visible-sky fallback. Artifact
`quake-a247h-gameplay.elf`. Rendering gates and accepted baseline unchanged.
See [A247H](docs/A247H.md).


## A246P: construct world AD writes in the final pair packet (2026-10-07)

Opt-in `--gs-world-packet-direct` extends A245R, reserving final packet space
before emitting world/material/lightmap/brush-span AD commands. Removes scratch-
to-pair memcpy while preserving command bytes, packet boundaries and texture
barriers. Coarse benchmark and gameplay builds pass; 2400 actual paired-path
trace scenarios, capacity/overflow/fallback cases, buffer canaries, geometry,
recovery and presentation checks pass. PCSX2: **28.20 FPS**, +2.03% versus
A245R and +2.66% versus A242P. Total 35.479 ms, GS 12.916 ms; all 2901 frames
direct, no retries. Savings are concentrated in GS preparation/submission.
Gameplay and real PS2 validation pending; accepted A241S remains available. Artifacts: `quake-a246p-benchmark.elf`,
`quake-a246p-gameplay.elf`. See [A246P](docs/A246P.md).


## A245R: reuse geometry within world base/lightmap pairs (2026-10-07)

Opt-in `--gs-world-pair-geometry-reuse` prepares the lighting AD geometry while
emitting base vertices, then replays it within the same pair. Avoids repeating
coverage dilation, affine-plane recovery, center-fan construction and depth
packing for lighting. Complete GS command/packet/upload-barrier traces match in
2400 production-path scenarios. Scratch lifetime ends with each pair; capture,
lighting materials, texture streaming and Software recovery remain unchanged.
Both PS2 builds and geometry/packet/presentation/recovery checks pass. Benchmark
uses A242P coarse timers; compare against **27.47 FPS** (A244G: 27.51, +0.15%).
No A244G grouping flag, no SYNC timers. PCSX2: **27.64 FPS** (+0.62% versus
A242P), total 36.197 ms, GS 13.642 ms; all 2901 frames direct, no retries.
A small improvement, not a substantial jump. Gameplay and real PS2 validation
pending. Accepted gameplay stays A241S. Artifacts:
`quake-a245r-benchmark.elf`, `quake-a245r-gameplay.elf`. See [A245R](docs/A245R.md).


## A244G: ordered world texture group index (2026-10-05)

Opt-in `--gs-world-group-index` replaces repeated draw-time key/surface searches
with a bounded frame-local hash and ordered surface chains. First-key order,
first-surface material selection, refresh/touch decisions, surface order and
paired base/lightmap calls stay identical. No GIF packet, upload barrier or
synchronization change. Static index costs 22,788 bytes on PS2, rebuilt after
capture/validation each draw; capture and Software recovery are unchanged.
Production dispatch equivalence (800 scenarios), packet/barrier, recovery and
benchmark checks pass; both PS2 builds pass. PCSX2: **27.51 FPS**, total
36.360 ms, GS 13.804 ms; all 2901 frames direct, no retries. Versus A242P
27.47 FPS this is only +0.15%, not an established substantial speedup. Next
investigate World packet preparation/material setup/submission. A244G gameplay
and real PS2 checks pending; accepted A241S gameplay stays available.
Artifacts: `quake-a244g-benchmark.elf`, `quake-a244g-gameplay.elf`.
See [A244G](docs/A244G.md).


## A243G: current native GS pass/sync detail (2026-10-05)

Two diagnostic benchmarks retain A241S rendering flags: PASSES splits draw/transfer
stages; SYNC splits cache flush, DMA submit/wait and FINISH, with packet/upload
counts. Both include native world outcomes. Wrapper/accounting/screen and scoped
build compatibility tests pass; both PS2 builds pass. PCSX2: PASSES 26.81 FPS,
World 10.435 / GS total 14.711 ms; SYNC 23.04 FPS, waits 0.683 ms, total 20.821 ms.
All 2901 frames direct in both runs. SYNC has substantial profiling overhead.
Next target: World CPU grouping/packet preparation, preserving synchronization.
Artifacts: `quake-a243g-passes-benchmark.elf`, `quake-a243g-sync-benchmark.elf`.
See [A243G](docs/A243G.md). Accepted A241S gameplay is preserved.


## A242P: refresh native frame-stage costs (2026-10-05)

Benchmark-only coarse stage diagnostic on accepted A241S, without nested first-
failure profiles. Shows mean world/brush/scan/entities/weapon/particles/VID/GS,
signed residual and total, plus native world/consumer outcome counts. Actual
sample/additivity/UI and benchmark presentation checks pass; full PS2 build passes.
PCSX2: 27.47 FPS, TOTAL 36.415 ms, all 2901 frames native with no retries.
GS submit/wait 13.860 ms, World/PVS capture 8.907 ms, residual 6.255 ms.
Next split the current GS costs before choosing another optimization.
Artifact: `quake-a242p-benchmark.elf`; accepted A241S gameplay is preserved.
See [A242P](docs/A242P.md).


## A241S: fuse native world capture and PVS inventory (2026-10-05)

Opt-in native path removes the duplicate inventory-only world walk while retaining
the complete post-world entity gate and Software retry before consumers. Actual
driver/gate tests cover accepted frames and newly discovered unsupported entities;
A240V geometry/clip tests and benchmark presentation checks pass. Full PS2 builds
pass. Artifacts: `quake-a241s-benchmark.elf`, `quake-a241s-gameplay.elf`.
PCSX2: 27.46 FPS (+8.41% vs A240V; +2.35% vs A234Z), DIRECT 2901,
EARLY/LATE 0 and all rejection counters zero. Fastest measured candidate in this
series. User checked gameplay and reported no problems: A241S is the accepted
PCSX2 native baseline. Next update coarse timings
on the successful single-pass path. See [A241S](docs/A241S.md).


## A240V: correct native world vertex limit (2026-10-05)

Opt-in native BSP capture now uses its actual 24-entry GS capacity rather than
Software MAXVERTS=16. Software/brush limits and all other rejection/recovery guards
are preserved. Actual 16/17/24/25 admission and bounded clip growth tests pass.
Benchmark retains A239S internal failure counters; gameplay excludes that profile.
Artifacts: `quake-a240v-benchmark.elf`, `quake-a240v-gameplay.elf`.
PCSX2: 25.33 FPS (+20.45% vs A239S), DIRECT 2901 / LATE 0; every rejection
counter is zero. Still below A234Z 26.83 FPS; gameplay visual validation pending.
Next target: duplicated inventory world traversal (previously about 3 ms/frame).
See [A240V](docs/A240V.md).


## A239S: internal surface rejection detail (2026-10-05)

Diagnostic benchmark splits A238F's 630 Surface reject frames into UV range,
clipping, projection and queue admission causes. Rendering guards are preserved.
Artifact: `quake-a239s-benchmark.elf`. Production guard/counter/UI host tests,
three-run result presentation and full PS2 build pass. PCSX2: 21.03 FPS;
all 630 late first reasons are Mesh. Native capture admits 24 vertices, but its
inner surface guard still uses Software MAXVERTS=16. Next correct this native
limit and test actual 16/17/24/25 boundaries; later blockers may still appear.
See [A239S](docs/A239S.md). A234Z remains the 26.83 FPS reference.


## A238F: world rejection detail (2026-10-05)

Diagnostic benchmark splits A237D DROP/FORCE into first cause and overlapping
capacity/explicit Software force. No rendering eligibility or capacity changes.
Artifact: `quake-a238f-benchmark.elf`; run three demo1 passes and capture results.
Host accounting, screen bounds and benchmark presentation checks pass; PS2 build
passes. PCSX2: 21.03 FPS, DIRECT 2271 / LATE 630; all 630 first causes are
Surface reject, FORCE ONLY 630, no tracked queue/staging rejection. Next split
internal ordinary-surface guards. A234Z remains the 26.83 FPS reference.
See [A238F](docs/A238F.md).


A237D PCSX2: DIRECT 2271 at 34.266 ms versus LATE 630 at 95.587 ms; all 630 primary failures are DROP/FORCE. Inventory costs about 3 ms, late world rebuild 25.612 ms. Combined 21.03 FPS. Next distinguish capacity drops from explicit software-forcing call sites; the current category does not prove overflow. [Results](docs/A237D.md).

A237D benchmark-only diagnostic separates Direct/Late frame costs, PVS inventory, native capture and late world reconstruction, and snapshots primary rejection reasons before queue reset. Rendering gates/recovery unchanged; production accounting/screen and result-presentation checks pass, PS2 benchmark built. Instrumented FPS is not an optimization result. [Test instructions](docs/A237D.md).

A236B completed PCSX2 benchmark: 21.03 versus A234Z 26.83 FPS; DIRECT 2271 / EARLY 0 / LATE 630. Scan bypass runs, but inventory/capture/recovery and extra GS work outweigh savings (47.574 ms/frame, Other 18.604 ms). Result-screen transition fixed. Keep experimental; A234Z remains the performance reference. Next: classify late rejection and measure accepted/recovered costs separately. [Results](docs/A236B.md).

A235B PCSX2 regression: 20.68 versus A234Z 26.83 FPS; WORLD DIRECT 0 / EARLY 2901 / LATE 0. Every sampled attempt retries the span path, adding duplicate world traversal and disabling depth deferral. Keep the experiment disabled; A234Z remains the performance reference. Native brush geometry/recovery and an earlier blocker inventory are needed before another scan-bypass trial. [Results](docs/A235B.md).

A234Z records world depth in an 8192-span journal (+160 KiB EE BSS), discards it on accepted GS frames and restores original depth before software consumers on rejection/overflow. PCSX2: 26.83 versus A232S 25.33 FPS (+5.9%), frame 37.277 ms; Z SKIP 2874 / REPLAY 27 / FULL 0. Gameplay and real PS2 verification pending. [Results](docs/A234Z.md).

A233Z corrected PCSX2 diagnostic: accepted CPU Z 2.649 ms, mean 1813.150 spans, maximum 4030, 112640 pixel writes/frame. HW 2874 / REPLAY 27 / MIXED 0. Next experiment: bounded 8192-span depth journal with complete recovery on overflow/rejection; no saving promised before measurement. A232S remains the accepted gameplay base. [Results](docs/A233Z.md).

A232S native sprite depth: PCSX2 25.33 versus A231P 25.00 FPS (+1.32%), frame -0.532 ms, Entities -0.542 ms. HW 2874 / REPLAY 27 / MIXED 0 of 2901 samples. Sprite/particle checks pass; A232S gameplay acceptance pending, A231P accepted. [Results](docs/A232S.md).

A231P native particle depth/recovery: PCSX2 25.00 versus A229H 24.04 FPS (+3.99%), mean frame -1.602 ms, Entities -1.605 ms. HW 2604 / REPLAY 27 / MIXED 270 of 2901 samples; user reports gameplay normal, real PS2 validation pending. Host checks and both ELF builds pass. [Results](docs/A231P.md).

A230B PCSX2 diagnostic: 24.06 FPS; MIXED 1429 = particles only 1159 + particles/sprites 270, other categories zero. Prioritize native particle depth/recovery; particle-only widening could make up to 90.69% of this run eligible, without implying an FPS forecast. Production checks pass; gameplay acceptance pending. [Results](docs/A230B.md).

A229H defers CPU alias colour/Z/mask raster on particle/sprite-free GS frames: PCSX2 24.04 versus A228N 23.56 FPS (+2.04%), mean frame -0.836 ms, Entities -0.853 ms. HW 1441 / REPLAY 27 / MIXED 1433 of 2901 samples; gameplay verification pending. Builds and host checks pass. [Results](docs/A229H.md).

A228N native GS alias audit: PCSX2 23.56 versus A225R 23.10 FPS (+2.0%), mean frame saves 0.840 ms. CPU raster recovery remains computed. User reports occasional magenta coverage points on moving platforms; keep experimental, with full enemy occlusion acceptance pending. [Results](docs/A228N.md).

A227Z experimentally skips UV/light interpolation for exact software-Z-rejected alias span prefixes on A225R. 32768 production span comparisons pass; software colour, depth, masks and fallback remain intact. Benchmark/gameplay ELFs built; performance and visual acceptance pending. [Instructions](docs/A227Z.md).

A226U alias loop unrolling shows no PCSX2 benefit: 23.03 versus A225R 23.10 FPS; mean frame 43.297 to 43.436 ms. Leave the experiment disabled and continue from A225R. 4096 production raster comparisons pass. [Results](docs/A226U.md).

A225R removes repeated full-queue alias triangle scans and reuses identical resident skins within each GS model pass. PCSX2: 23.10 versus A220D 22.87 FPS (+1.0%); mean frame 43.732 to 43.297 ms. Production comparisons pass; repeat A/B and gameplay visual acceptance pending. [Results](docs/A225R.md).

A224D GS diagnostic: explicit DMA/FINISH waits total 0.562 ms; 179.2 packets and 71.3 uploads/frame. Fine timers inflate GS total, so the 10.522 ms residual is not pure CPU work. Investigate preparation/repeated transfers before async changes. [Results](docs/A224D.md).

A223S mask scan regresses PCSX2: 22.70 versus A220D 22.87 FPS; Entities rises 0.320 ms. Keep it experimental and disabled; continue from A220D. Differential frame checks pass. [Results](docs/A223S.md).

A222M mask batching shows no measured benefit: 22.85 FPS versus A220D 22.87; Entities 6.311 versus 6.294 ms. Keep it experimental and continue from A220D. Differential span checks pass. [Results](docs/A222M.md).

A221E entity diagnostic: software raster/Z/mask is the largest named stage at 2.910 ms, followed by vertices at 1.299 ms. Instrumented entity total 8.298 ms includes substantial timer overhead. [Results](docs/A221E.md).

A220D replaces double-based alias edge setup with exact integer floor division. PCSX2 result 22.87 FPS versus A219S 22.81 (small difference; repeat A/B needed); Entities 6.399 to 6.294 ms. Gameplay validation pending; 2559876 differential cases pass. [Instructions](docs/A220D.md).

A219S adds a compact ordinary BSP span-entry path with unchanged brush depth ordering. Matched PCSX2 benchmark: 22.81 FPS versus 22.41 (+1.8%); scan/surfaces saves 0.780 ms. Gameplay validation pending; 10000 differential walker cases pass. [Instructions](docs/A219S.md).

A218E splits active edge work into insertion, visible-span generation, removal, step/sort and residual time, using the accepted A216J renderer. [Benchmark instructions](docs/A218E.md).

A217S splits the remaining A216J scan work into CPU cache/colour/Z, GS capture, journal admission, edges/spans, audio and residuals. [Benchmark instructions](docs/A217S.md).

A216J gameplay accepted; PCSX2 benchmark 22.35 FPS. Whole-frame follow-up: `quake-a216j-demo1-frame-detail-no-vsync.elf` measures the remaining frame stages. [Instructions](docs/A216J.md).

A216J expands the full-colour journal from 1024 to 8192 spans (+112 KiB EE BSS), targeting the 5.627 ms capacity-rejection cost measured in A215D. [Test instructions](docs/A216J.md).

A215D profiles the remaining ordinary Software cache/colour by GS rejection, brush, journal face/span capacity and unsupported conditions. A214F is user-accepted at 20.08 FPS in PCSX2. [Test instructions](docs/A215D.md).

A214F defers the complete CPU colour/cache of journaled GS-owned ordinary faces while preserving CPU depth and full Software replay. Benchmark and gameplay ELFs built; host checks pass, PCSX2 visual/performance acceptance pending. [Instructions](docs/A214F.md).

A213B scan-detail benchmark exposes surface cache, Software colour/Z, surface remainder and scan/audio remainder. Renderer unchanged. [Instructions](docs/A213B_SCAN_DETAIL.md).

A213B coalesces paired BSP material/geometry packets while preserving AD order and flushing before texture uploads. Benchmark: quake-a213b-demo1-gs-detail-no-vsync.elf. Host/build checks pass; speed and visuals await PCSX2 testing. [Details](docs/A213B.md).

A212O GS-detail benchmark separates texture transfers from enclosing GS stages and final FINISH wait. Use quake-a212o-demo1-gs-detail-no-vsync.elf for the next PCSX2 measurement. [Instructions](docs/A212O_GS_DETAIL.md).

A212O gameplay fix accepted by user. Automatic demo1 benchmark with warmup, three timed runs, uncapped presentation and frame stage summary: quake-a212o-demo1-benchmark-no-vsync.elf. [Instructions](docs/A212O.md).

A212O fixes inherited water XYOFFSET in entity overlays, alpha visibility masks and depth clears. This can hide enemies after water rendering. Packet regression checks pass; gameplay verification is pending. [Details](docs/A212O.md).

A211U centres direct GS MDL skin UV samples to address blue muzzle-edge pixels. The user confirmed A209C magenta world strips disappear in the tested scene at PCSX2 Native; A211U therefore retains A209C world geometry without A210V zero-span retention. Build/packet checks pass; weapon visuals and real PS2 remain pending. [Details](docs/A211U.md).

An effort to restore, modernize, and stabilize the historical Quake port for
the Sony PlayStation 2.

Previous stable release: **0.4.3 вЂ” Software Renderer Performance**

Current development milestone: **0.5.0-alpha.1 вЂ” Experimental GS Renderer**

Historical experiment: **A193P GLQ WORLD / No VSync** pairs each BSP base draw
with its lightmap, restoring base GS state and overwriting equal-depth base
colour before lighting. A192D substantially improved the image, but remaining
dark areas failed visual acceptance. A193P build and host checks pass; repeat
the affected scenes before timing. [Instructions](docs/A193P.md).

A193P now has a normal gameplay metrics ELF for screenshots. PCSX2 feedback
reports nearly complete recovery, with occasional wrong bright/dark regions
still under investigation. `python tools/build_a193p_gameplay.py` builds
`quake-a193p-gameplay-metrics.elf` without the automatic benchmark/frame timers.

Latest visual test build: **A210V gameplay** retains frustum-visible ordinary
and water BSP faces that received no Software pixel spans. A209C revealed
magenta holes at distant boundaries; this profile tests the remaining Software
visibility gate while keeping full GS depth and exact coverage. Production
clipping/dispatch checks and EE build pass; runtime acceptance is pending.
Bottom viewport line remains under investigation. [Details](docs/A210V.md).

Previous visual diagnostic: **A195S gameplay metrics**, uploading each staged
lightmap immediately before its surface draw, bypassing draw-time GS cache
reuse. A194E did not fix the brightness patches and exposed seams; A195S restores
A193P coverage. Build and host checks pass, but PCSX2 feedback retains brightness
patches and a floor seam. A subsequent audit reproduces inconsistent neighbouring
depth planes and identifies a separate GLQuake intensity mismatch.
[Audit](docs/GLQUAKE_LIGHTING_AUDIT.md).
[Details](docs/A195S.md).

A190A measured **15.82 FPS**, with atlas row/side-edge copies taking
**11.347 ms** of 12.119 ms atlas construction. This motivated the staged
GLQuake-style renderer migration. [Measurement](docs/A190A.md).

Current experiment: **A165F**, capturing wholly unclipped world models during
their Software triangle walk. Host stream/queue equivalence tests and both
builds pass; runtime performance and visual validation are pending.
[Details](docs/A165F.md).

Previous experiment: **A164R**, reusing final-triangle face rejection to avoid
redundant per-triangle Software calls. Gameplay and uninstrumented benchmark
builds pass host checks and compilation; runtime results are pending.
[Details and comparison](docs/A164R.md).

Previous diagnostic: A163L `demo1` with an exclusive seven-part ENT timing
breakdown. The coarse profile's largest bucket was alias preparation (4.036 ms);
the detailed build splits setup, vertex processing and triangle processing.
Host tests and build pass; detailed runtime measurement is pending.
[Instructions](docs/ENT_PROFILE.md).

Current diagnostic: A163L `demo1` with an exclusive five-part ENT timing
breakdown. Host tests and build pass; runtime measurement is pending.
[Instructions](docs/ENT_PROFILE.md).

Automatic A162S/A163L `demo1` comparison builds are available: one warmup and
three timed runs, followed by a dedicated result screen in v2. The first PCSX2
comparison showed only about 0.2% difference; v2 screen validation is pending.
[Instructions](docs/DEMO1_BENCHMARK.md).

Previous experiment: **A163L**. Immutable alias raster
steps are cached locally; EE disassembly confirms fewer global loads in the
pixel loop. Exact-output host comparisons pass. [Details](docs/A163L.md).

Previous experiment: **A162S**, pending runtime validation. Alias mask scan bounds
are updated once per span, preserving exact pixel visibility, Software color
and depth. Host equivalence tests and NTSC 640 build pass; performance remains
unmeasured. [Details](docs/A162S.md).

Previous experiment: **A161B**, pending runtime validation. Bounded DMA batching
now also covers GS enemy/item alias models. Their Software visibility mask is
retained; `AP` reports their previous-frame geometry packet count. A160B remains
the validated comparison. [Details](docs/A161B.md).

Current validated weapon build: **A160B** вЂ” the user found no weapon artifacts;
the screenshot confirms `VM30 WG1 WS0 WP2`. Weapon geometry is
sent in bounded DMA batches; `WP` reports previous-frame weapon geometry packet
count. A159P remains the user-validated comparison. [Details](docs/A160B.md).

Previous comparison build: **A159P** вЂ” the user confirmed normal operation
and an estimated gain of approximately 1 FPS. Accepted GS weapon
frames skip Software weapon rasterization (`WG1 WS0`); rejected frames retain
a whole-weapon Software fallback. Compare against A158G and measure `GUN`/FPS.
See [A159P notes](docs/A159P.md).

Previous comparison build: **A158G** вЂ” the user reported a successful
visual test. `WG1` means complete
GS weapon colour without its Software underlay or destination-alpha mask;
`WG0` retains the Software/no-weapon path. Software still computes the fallback
image. See [A158G notes](docs/A158G.md).

Latest validated weapon test: **A157M** вЂ” the user confirmed normal operation
after checking startup and the axe. A156F returned
to PS2 Browser: its larger capture buffers exceeded the EE memory budget.
A157M reserves their memory from Quake's arena and audits the ELF before packing.
A155C corrected the
previous weapon deformation, but subsequent screenshots showed axe cropping
at rest and during attacks. A156F removes the fixed central mask/overlay crop
by capturing the full frame and streaming tiles into the existing GS texture.
Direct GS weapon colour, the mask and Software overlay remain.
**A152M** remains the validated comparison
with a Software weapon. These are hybrid experiments, not a completed
hardware migration. See [the diagnostic notes](docs/A157M.md).

The repository preserves the original 2004 port and its expanded 2009 source
snapshot. The modernized code builds with a pinned current PS2DEV toolchain
and has successfully booted into gameplay in PCSX2 and on a real PlayStation 2.
Audio, complete controls, PAL/480p output, and long-session stability still
need validation before the port can be considered production-ready.

## Goals

- Reproducible builds with the current PS2DEV toolchain.
- Stable NTSC, PAL, and 480p video output.
- Correct frame pacing, VSync, and DMA transfers.
- Full DualShock 2 support, with optional USB keyboard and mouse.
- Reliable sound, storage, and save-game support.
- Validation in PCSX2 and on real PlayStation 2 hardware.

See [ROADMAP.md](ROADMAP.md) for the planned milestones and
[CHANGELOG.md](CHANGELOG.md) for version history.

## Source layout

- `source/` вЂ” the most complete source snapshot, dated 2009.
- `source/sys_ps2.c` вЂ” PS2 entry point, timing, and system services.
- `source/vid_ps2.c` and `source/ps2_gs.c` вЂ” software framebuffer and GS DMA.
- `source/ps2_gs_mesh.c` вЂ” experimental GLQuake-style BSP polygon extraction
  for the v0.5.0 hardware GS renderer.
- `source/in_ps2.c` and `source/pad.c` вЂ” keyboard, mouse, and gamepad input.
- `source/ps2.c` вЂ” IOP reset and module loading.
- Root-level PS2 files вЂ” the earlier 2004 implementation and patch.
- `readme.txt` вЂ” the original author's release notes.

## Versioning

The project follows [Semantic Versioning](https://semver.org/):

- `0.x` versions are development milestones and may contain breaking changes.
- `1.0.0` will mark the first hardware-validated stable release.
- The canonical version is stored in the `VERSION` file.

## Building

Python 3.9 or newer and the platform `tar` utility are required. The bootstrap
script downloads the pinned PS2DEV snapshot, verifies every archive by
SHA-256, and installs it under the ignored `.cache` directory:

```sh
python tools/bootstrap_ps2dev.py
python tools/build.py --video ntsc --clean
```

Supported video selections are `ntsc`, `pal`, and `vesa`. Each build produces
an unpacked development ELF and a packed release ELF under `build/<mode>/`.
The archived SDL sound backend is disabled by default and can be compiled with
`--sound`; sound is not considered stable yet.

The software renderer defaults to 640 pixels wide. A hardware-scaled
320-pixel performance profile and an optional on-screen timing overlay are
available for profiling:

```sh
python tools/build.py --video ntsc --internal-width 320 --metrics --clean
```

The metrics overlay reports full frame time and FPS together with detailed EE
renderer stages, palette conversion, and GS upload/VSync. Normal builds do not
collect these detailed timings. The renderer uses a validated 16-pixel
perspective-correction block by default; `--span-block 8` retains the original
more conservative sampling interval for comparison. Both 640x224 and 320x224
NTSC profiles have been validated in PCSX2 and on real hardware.

The opt-in v0.5.0 profile additionally builds GLQuake-style BSP polygons and
presents the software-rendered 8-bit framebuffer as a palette-indexed GS
texture:

```sh
python tools/build.py --video ntsc --renderer gs --clean
```

This hybrid profile validates GS texture upload, CLUT, sprite, and VRAM paths
and avoids EE-side RGBA framebuffer conversion. A37Z keeps the complete BSP
colour image software-owned. Eligible software-visible ordinary BSP polygons
are also queued to a colour-masked GS pass that writes depth only for direct
GS models, sprites, and particles. This depth bridge avoids the full-screen
overdraw caused when GS-coloured BSP polygons competed with software-only
occluders. Software Z spans remain active, and the software-composed HUD is
reapplied after all direct 3D passes.

Direct scene migration uses an explicit ownership mode. When a sprite or
particle is accepted by its GS queue, `--gs-exclusive-ownership` prevents the
software rasterizer from drawing a second copy; rejected or partially visible
work automatically remains on the software path. Alias entities and the
first-person weapon remain software-owned in this validated profile because
switching complete models between GS and software caused temporal flicker.
Their software-visible pixels are composited after the GS world through
masked indexed overlays:

```sh
python tools/build.py --renderer gs --gs-world-batch --gs-lightmap-cache \
  --gs-dynamic-lightmaps --gs-alias-direct --gs-sprite-direct \
  --gs-particle-direct --gs-exclusive-ownership --metrics --clean
```

See [RENDERER_OWNERSHIP.md](RENDERER_OWNERSHIP.md) for the current ownership
matrix and the conditions required before a scene class can become GS-owned.
The atomic migration and whole-layer fallback contract is documented in
[GS_ATOMIC_MIGRATION.md](GS_ATOMIC_MIGRATION.md).

On systems with GNU Make, `make toolchain` and `make VIDEO=ntsc` provide short
aliases for the same Python commands.

## Game data

Quake game data is not part of this repository. Provide your own legally
obtained `id1` directory when testing the port. Do not commit PAK files,
music, save games, or configuration files.

The port looks for `id1` beside the launched ELF. On PCSX2 it first probes the
emulator's `host:` filesystem. On a real console it starts the embedded USB/FAT
drivers and uses the ELF launch path on the FAT32 drive:

```text
quake-test/
в”њв”Ђв”Ђ quake.elf
в””в”Ђв”Ђ id1/
    в”њв”Ђв”Ђ pak0.pak
    в””в”Ђв”Ђ pak1.pak  # registered version only
```

The ELF embeds the required PS2SDK USB, FAT, keyboard, and mouse modules, so
the drive does not need a separate `irx` directory. PCSX2 requires
**Settings в†’ Emulation в†’ Enable Host Filesystem**. On hardware the port waits
up to five seconds for USB enumeration. If a launcher does not provide the ELF
path, `mass:/id1` remains available as a compatibility fallback. Expansion and
`-game` directories are resolved relative to the same detected base path.

## Credits

The original PlayStation 2 port was created in 2004 by **Nicolas Plourde**,
also known as **nic067**. This modernization project is built on his pioneering
work bringing Quake to the PS2. His original release notes are preserved in
[readme.txt](readme.txt).

Quake was originally created by id Software. Additional libraries and PS2
modules remain the work of their respective authors and contributors.

## License

The Quake source code is distributed under the GNU General Public License
version 2; see [gnu.txt](gnu.txt). Game assets are not covered by that license.
Third-party PS2 modules and libraries retain their respective licenses.

A166W experimental water fix: see docs/A166W.md. Corrects the 128x128 turbulent
output buffer/texture mismatch and duplicate capture; restores GS water without
the unconditional visible-water fallback. Awaiting visual validation; underwater
warp remains Software. Gameplay ELF: quake-0.5.0-gs-water-a166w-pcsx2-640.elf.

A167S supersedes A166W for water testing: quake-0.5.0-gs-water-spans-a167s-pcsx2-640.elf.
A166W failed portal/waterline validation. A167S uses exact BSP span coverage for
GS water and keeps scan conversion active. See docs/A167S.md; visual check pending.
