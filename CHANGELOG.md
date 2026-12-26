# Changelog

## v0.5.0-alpha.2 (A321R)

Final experimental release. Native resource admission and single-style
lightmap preparation are faster. DEMO3 reaches 47.24 FPS at NTSC 640x224,
with all 1090 frames native. All 34 deterministic DEMO3 checkpoints,
300 E1M1 world-region captures and six underwater/menu captures match
A320G. Physical console validation remains pending.

Active development is paused. See [A321R measurements](docs/A321R.md).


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


All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and the project follows [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added

- A237D PCSX2 diagnostic: DIRECT 2271 at 34.266 ms, LATE 630 at 95.587 ms, combined 21.03 FPS. All late primary reasons are DROP/FORCE; inventory ~3 ms and world rebuild 25.612 ms. Next split explicit forcing from capacity drops rather than infer overflow. [Details](docs/A237D.md).

- A237D benchmark-only Direct/Late cost diagnostic on repaired A236B: per-outcome total/inventory/capture/GS and recovery timing, plus nine exclusive primary rejection classes captured before queue reset. Preserves warmup/sample window and rendering behavior. Production profile/classifier/screen and presentation regression pass; benchmark built, PCSX2 results pending. [Details](docs/A237D.md).

- A236B completed PCSX2 result after presentation repair: 21.03 FPS, 47.574 ms/frame versus A234Z 26.83 FPS/37.277 ms. WORLD DIRECT 2271 / EARLY 0 / LATE 630; scan stage 0.002 ms excludes recovery, Other 18.604 ms. Keep experimental; classify rejection causes and direct/recovered frame costs before further changes. [Details](docs/A236B.md).

- A236B result-screen repair: clear stale native queues/ownership after demo completion, suppress gameplay overlays and explicitly present full-height 2D results. Fixes the reproducible final-scene hold caused by console presentation with native ownership still latched. Actual three-run completion/presenter regression passes; rebuilt artifacts retain filenames, PCSX2 confirmation pending. [Details](docs/A236B.md).

- A236B native brush polygons with early PVS-only inventory on A234Z: doors/platforms use the existing clipped polygon driver and lit cache with shared GS depth, retaining dynamic brush lighting. Removes brush-presence rejection from native attempts; complete same-frame recovery remains. 4096 production brush captures and profile/recovery checks pass; both ELFs built, PCSX2 performance/gameplay pending. [Details](docs/A236B.md).

- A235B opt-in static BSP scan bypass with same-frame recovery: PCSX2 regresses to 20.68 versus A234Z 26.83 FPS. WORLD DIRECT 0 / EARLY 2901 / LATE 0 exposes duplicate traversal on every sampled frame; early retry also disables depth deferral. Keep disabled and continue from A234Z; native brush support and earlier blocker inventory are prerequisites. Host checks/builds pass, visual acceptance unverified. [Details](docs/A235B.md).

- A234Z bounded 8192-span world depth journal on A232S (+160 KiB BSS): accepted GS frames skip CPU Z writes; rejected frames restore depth before entity recovery. Overflow restores the prefix and resumes immediate writes. PCSX2 26.83 versus 25.33 FPS (+5.9%), 37.277 ms/frame; Z SKIP 2874 / REPLAY 27 / FULL 0. Host checks pass; gameplay acceptance pending. [Details](docs/A234Z.md).

- A233Z corrected PCSX2 diagnostic: accepted CPU Z 2.649 ms, mean 1813.150 spans, max 4030, 112640 pixel writes/frame; HW 2874 / REPLAY 27 / MIXED 0. Supports an 8192-span bounded depth journal experiment with overflow/rejection restoration. Fixed summary routing and added production screen/buffer/accounting checks. [Details](docs/A233Z.md).

- A232S native sprite depth: PCSX2 25.33 versus A231P 25.00 FPS (+1.32%), frame -0.532 ms, Entities -0.542 ms. HW 2874 / REPLAY 27 / MIXED 0 samples. Complete ordered entity recovery and transparency/depth policy retained; host checks pass, A232S gameplay acceptance pending. A231P gameplay accepted. [Details](docs/A232S.md).

- A231P native particle depth/recovery: PCSX2 25.00 versus A229H 24.04 FPS (+3.99%), frame -1.602 ms, Entities -1.605 ms. HW 2604 / REPLAY 27 / MIXED 270 samples; sprite gate remains. Single simulation pass and default 32 KiB journal; host checks pass, gameplay acceptance pending. [Details](docs/A231P.md).

- A230B mixed-frame blocker diagnostic on A229H: PCSX2 24.06 FPS, HW 1445 / REPLAY 27 / MIXED 1429 of 2901 samples. Mixed = particles only 1159 + particles/sprites 270; other categories zero. Prioritize native particle depth/recovery. 4096 production classification and accounting checks pass; gameplay acceptance pending. [Details](docs/A230B.md).

- A229H conditional CPU alias raster deferral on A228N: PCSX2 24.04 versus 23.56 FPS (+2.04%), frame -0.836 ms, Entities -0.853 ms. HW 1441 / REPLAY 27 / MIXED 1433 sampled frames. Full replay remains for rejected GS frames; mixed consumers retain software raster. Host checks pass; gameplay validation pending. [Details](docs/A229H.md).

- A228N native GS alias depth/coverage audit: PCSX2 23.56 versus A225R 23.10 FPS (+2.0%; frame -0.840 ms). CPU raster remains available. State/routing/depth checks pass; occasional magenta points on moving platforms remain a recorded coverage defect, and full enemy occlusion acceptance is pending. [Details](docs/A228N.md).

- A227Z opt-in exact alias Z-rejected prefix skipping on A225R, avoiding texture/light walking for hidden pixels without changing software fallback, colour/Z/masks or GS ownership. 32768 production span comparisons pass; runtime performance and visual acceptance pending. A226U remains disabled. [Details](docs/A227Z.md).

- A226U opt-in four-way scalar alias pixel-loop unrolling preserves colour, Z and masks in 4096 production span comparisons, but shows no PCSX2 benefit (23.03 versus A225R 23.10 FPS; frame +0.139 ms). Keep disabled and continue from A225R; visual acceptance pending. [Details](docs/A226U.md).

- A225R opt-in GS alias model range walking and pass-local identical skin reuse on A220D. PCSX2: 23.10 versus 22.87 FPS (+1.0%), mean frame 43.732 to 43.297 ms. Production packet/texture and capture/rollback checks pass; repeat A/B and visual acceptance pending. [Details](docs/A225R.md).

- A224D GS synchronization diagnostic: PCSX2 explicit DMA/FINISH waits 0.562 ms, 179.2 packets and 71.3 uploads/frame. Instrumented total 14.278 ms includes substantial timer overhead; no evidence for a large gain from removing waits alone. Build/accounting checks pass. [Details](docs/A224D.md).

- A223S experimental empty-word entity mask scan passes 3840 differential frame pairs but regresses PCSX2 (22.70 versus A220D 22.87 FPS; Entities +0.320 ms). Keep opt-in disabled; continue from A220D. [Details](docs/A223S.md).

- A222M experimental foreground mask batching: differential checks pass, but PCSX2 shows no gain (22.85 versus A220D 22.87 FPS). Leave opt-in disabled in subsequent baseline builds; continue from A220D. [Details](docs/A222M.md).

- A221E entity-work diagnostic on A220D, reusing nested exclusive timers and showing seven buckets plus their sum. PCSX2 result: raster/Z/mask 2.910 ms, vertices 1.299 ms, GS capture 1.043 ms; instrumented total 8.298 ms. Warmup/reset, nested accounting and 224-line layout checks pass. [Details](docs/A221E.md).

- A220D opt-in exact integer floor division for alias triangle edges on A219S, preserving lookup-table behavior, depth tests and visibility masks. Old/new setup and row coverage match across 2559876 cases. PCSX2 result 22.87 versus 22.81 FPS; Entities saves 0.105 ms. Small performance difference needs repeat A/B; gameplay validation pending. [Details](docs/A220D.md).

- A219S opt-in ordinary BSP span fast path and inlined surface exits; original brush depth ordering retained. Production walkers match across 10000 test scenes. Matched PCSX2 benchmark improves 22.41 to 22.81 FPS (+1.8%), saving 0.780 ms in scan/surfaces. Gameplay validation pending. [Details](docs/A219S.md).

- A218E edge-work diagnostic partitions the 3.325 ms edge stage found in A217S. Production row-loop/flush/timing and layout checks pass; EE benchmark built. [Details](docs/A218E.md).

- A217S scan-work diagnostic on the accepted A216J renderer: exclusive scan timing for GS capture, journal admission, edge work and in-scan audio. Timing/partition/layout checks and EE build pass. [Details](docs/A217S.md).

- A216J gameplay accepted with 22.35 FPS PCSX2 defer-detail result. Add whole-frame benchmark variant to identify the next dominant stage after journal expansion. [Details](docs/A216J.md).

- A216J opt-in 8192-span journal removes the 1024-entry admission constraint while retaining CPU depth and Software replay; exact full-capacity replay/overflow checks pass. EE BSS grows 112 KiB. [Details](docs/A216J.md).

- A215D diagnostic benchmark attributes remaining ordinary CPU cache/colour, face counts and visible pixels to GS/journal rejection causes. A214F gameplay accepted; PCSX2 benchmark 20.08 FPS (+11.5% versus A213B). [Details](docs/A215D.md).

- A214F defers the complete CPU colour/cache of journaled GS-owned ordinary faces while preserving CPU depth and full Software replay. Benchmark and gameplay ELFs built; host checks pass, PCSX2 visual/performance acceptance pending. [Instructions](docs/A214F.md).

- A213B scan-detail benchmark exposes surface cache, Software colour/Z, surface remainder and scan/audio remainder. Renderer unchanged. [Instructions](docs/A213B_SCAN_DETAIL.md).

- A213B coalesces paired BSP material/geometry packets while preserving AD order and flushing before texture uploads. Benchmark: quake-a213b-demo1-gs-detail-no-vsync.elf. Host/build checks pass; speed and visuals await PCSX2 testing. [Details](docs/A213B.md).

- A212O GS-detail benchmark separates texture transfers from enclosing GS stages and final FINISH wait. Use quake-a212o-demo1-gs-detail-no-vsync.elf for the next PCSX2 measurement. [Instructions](docs/A212O_GS_DETAIL.md).

- A212O gameplay fix accepted by user. Automatic demo1 benchmark with warmup, three timed runs, uncapped presentation and frame stage summary: quake-a212o-demo1-benchmark-no-vsync.elf. [Instructions](docs/A212O.md).

- A212O fixes inherited water XYOFFSET in entity overlays, alpha visibility masks and depth clears. This can hide enemies after water rendering. Packet regression checks pass; gameplay verification is pending. [Details](docs/A212O.md).

- A211U centres direct GS MDL skin UV samples to address blue muzzle-edge pixels. The user confirmed A209C magenta world strips disappear in the tested scene at PCSX2 Native; A211U therefore retains A209C world geometry without A210V zero-span retention. Build/packet checks pass; weapon visuals and real PS2 remain pending. [Details](docs/A211U.md).

- Add A210V capture of frustum-visible zero-Software-span ordinary/water faces,
  retaining existing GS queues and depth. Production clipping/dispatch tests and
  EE build pass; visual/performance review pending. A209C reveals true magenta
  coverage holes; bottom viewport line remains unresolved.


- Add A209C diagnostic magenta background in LIGHTMAP/NO-GUN before GS colour,
  retaining depth, HUD bounds and all later passes. Production packet tests and
  EE build pass; screenshots pending. A208W resolves nearby water seams, with
  distant water and dry boundaries still unresolved.


- Add A208W full turbulent BSP polygons with common 12.4 world coordinates,
  canonical Q/STQ, interior boundary-preserving fan and shared GEQUAL depth.
  Preserve tile animation and frame fallback on unsupported inputs. Production
  water queue/packet tests and EE build pass; runtime review pending. Derive from
  A206N because A207G did not fix the distant dry seam.


- Add A207G opt-in one-GS-subpixel coverage guard and EXACT reference. Preserve
  affine attributes at expanded vertices and fan center; use translated winding
  calculation. Production packet tests and EE build pass, visual review pending.
  A206N removes most seams in user feedback; distant/ramp lines remain.


- Add A206N full ordinary near-clipped polygons to remove mixed integer-span
  and subpixel-polygon boundaries. Keep brush spans, exact geometry and A204T
  lighting fix. Production clipping/dispatch and packet tests and EE build pass;
  runtime seam/near-camera acceptance pending. A205J alone did not fix the seam.


- Add A205J BSP T-junction splitting and an interior fan for ordinary full
  polygons, preserving shared boundary segments after GS rounding. Production
  mesh tests insert 1004 vertices in start and 600 in e1m1 without overflow;
  packet tests verify both passes and center planes. EE build passes; runtime
  seam acceptance and performance are pending. A204T light patches are now
  visually accepted as resolved.


- Add A204T completion of image transfer tails: installed SDK truncates partial
  qwords, leaving final lightmap texels stale. Append aligned padded IMAGE/REF
  before TEXFLUSH. Actual SDK tag tests cover all 1024 eligible map dimensions;
  EE build passes. Preserve A203Q geometry; light patches visually resolved,
  floor seam remains.

- Add A203Q exact coverage as the default and canonical full BSP planes at
  emitted GS XY. Production helper tests reproduce old rounding depth errors
  and verify 16000 vertices against analytic planes. Keep paired lighting and
  cached brushes. Build passes; floor/light-patch acceptance pending.

- Add A202P runtime EXACT coverage mode alongside the four existing comparison
  modes. Source audit finds common projection parameters and local GS polygon
  expansion; no global scale mismatch established. Actual packet tests verify
  original XY/STQ in EXACT for both passes. EE build passes; visual review pending.

- Add A201V fourth L2/F6 comparison state: grey/red lightmap scene without
  viewmodel capture or drawing. A200S retains floor-line and distant-light
  defects. Normal rendering unchanged; mode tests and EE build pass.
- Add A200S ordinary near-span coordinate correction: derive lightmap ST/Q from
  the same exact Software raw STQ basis as the base texture. Retain A199L light
  scale and coverage. Production plane tests and EE build pass; seam review pending.
- Add A199L accumulated 8.8 GLQuake light scale and fullbright handling; keep
  Software/cached-brush shading and geometry. LIGHTMAP marks cached brushes red
  to distinguish them from textured underlay. Builder tests pass 24576 texels;
  EE build passes, runtime lighting/ownership review pending.
- Add A198D runtime F6 comparison: normal renderer, existing Software fallback,
  and grey ordinary BSP lightmap view. A197R retains original lighting/seam
  defects. Gate/material host checks and EE build pass; runtime review pending.
- Add A197R correction after A196P texture regression: use the widest projected
  reference triangle and apply dilation gradients to original vertex values.
  Clipped subpixel-noise regression fails on A196P and passes on A197R; host
  checks and EE build pass, PCSX2 visual verification pending.
- Add A196P gameplay coverage-plane correction: evaluate base ST, lightmap ST
  and Q/Z at expanded XY from their original affine planes. Keep A195S lighting
  and upload behavior. Tests verify 3000 adjacent planar faces plus degenerate,
  duplicate-vertex and brush cases; EE build passes, visual validation pending.
- Add numerical/source lighting audit after A195S visual rejection: reproduce
  adjacent coplanar depth disagreement from coverage dilation, verify local
  lightmap normalization and document the GLQuake intensity mismatch. No
  renderer behavior changed by the audit.
- Add A195S gameplay diagnostic using per-face staged lightmap uploads instead
  of draw-time GS lightmap cache reuse. Restore A193P coverage after A194E
  retained lighting defects and exposed seams. Packet/pair checks and EE build
  pass; PCSX2 visual validation pending.
- Add A194E `--gs-glquake-exact-coverage` gameplay diagnostic: retain original
  projected BSP XY instead of inherited coverage dilation; pair rendering,
  lightmap intensity and Software underlay remain. Actual packet checks and
  EE build pass; marked wall/floor regions and potential seams need PCSX2 review.
- Add normal-startup A193P gameplay metrics build for remaining lighting
  screenshots; renderer unchanged, automatic benchmark and frame timers
  omitted, normal VSync retained. EE build and compile-flag audit pass.
  User reports near-complete recovery with occasional wrong bright/dark areas.
- Add A193P `--gs-glquake-paired-passes`: light each ordinary BSP surface
  immediately after its base draw, restore texture/filter/wrap/blend/Z state,
  and use GEQUAL for base overwrites to avoid cumulative equal-depth shading.
  Cached brushes remain single-pass. Host depth/blend model, geometry and
  benchmark checks and EE build pass; PCSX2 visual result pending.
  A192D was substantially better visually, but dark patches remained.
- Add A192D `--gs-glquake-shared-geometry`: replay identical dilated XY/Z/Q
  for ordinary BSP base and lightmap passes, using separate lightmap ST.
  Use REGION_CLAMP for actual NPOT lightmap dimensions. Preserve single-count
  base geometry accounting, masked lightmap Z writes and brush behavior.
  A191G failed PCSX2 visual testing with large black patches; A192D host
  packet checks and build pass, repeat visual validation pending.
- Add A191G `--gs-glquake-world`: original repeating BSP textures plus
  separate bilinear GS lightmaps, replacing the inherited lit world atlas.
  Snapshot each raw texture once per frame; keep cached brushes, refresh
  their mutable payloads, preserve atomic entity/depth/fallback guards.
  Correct raw span STQ while retaining cache coordinates for brushes.
  EE build and host checks pass; PCSX2 visual/performance results pending.
- Add A190A `--atlas-summary` on A189L: nested atlas sort, row-copy/side-edge,
  top/bottom-edge and total timings, with signed atlas/finalization residuals.
  PCSX2: 15.82 FPS; row/side-edge copies 11.347 ms, atlas total 12.119 ms,
  World finalize 12.148 ms, full frame 63.213 ms.
- Add A189L `--gs-atlas-skip-lightmaps`: skip unused lightmap generation,
  copying, planning and replay in the lit base-only atlas while preserving
  atlas/source/capacity and atomic world gates. Twenty host acceptance/
  rejection scenarios match the original path; benchmark checks and EE
  build/memory audit pass. PCSX2 measures 15.98 FPS versus 15.74; World
  finalize falls from 12.462 to 11.505 ms. Visual validation is pending.
- Add A188R `--render-rest-summary` on A187O: time frame setup, visibility,
  world finalization, lazy resolve, viewmodel colour resolve and warp;
  retain signed unassigned render time and frame totals. Host benchmark
  checks and EE build/memory audit pass. PCSX2 measures 15.74 FPS;
  World finalize takes 12.462 ms of 13.274 ms Render rest and 63.521 ms total.
- Add A187O `--other-summary` on A186F: split the unmeasured frame interval
  into Before screen, Screen setup, Render rest, HUD/palette and a signed
  remaining residual. Keep original Other and frame totals as cross-checks.
  Host arithmetic/lifecycle/layout checks and EE build/memory audit pass.
  PCSX2 measures 15.75 FPS; Render rest is 13.250 ms of 15.789 ms Other,
  with a 63.512 ms frame and zero negative frame residuals.
- Add A186F full-frame summary on A185U's measured renderer and No VSync
  timing. Remove detailed cache/scan/colour instrumentation; preserve cache
  optimizations. Separate ready-to-test ELF, stage/label tests and EE build
  pass. PCSX2 measures 15.75 FPS, with Scan + surfaces at 23.748 ms and
  Other residual at 15.770 ms of a 63.503 ms frame; no negative residuals.
- Add A185U `--surface-cache-unroll4`, requiring local cache drawers: unroll
  the pixel loop four ways without changing interpolation or cache policy.
  Both local variants pass 4096 byte/state cases each; benchmark tests, EE
  build and memory audit pass. PCSX2 measures 15.72 FPS and 4.921 ms/frame
  building cache pixels, versus A184L's 15.40 FPS and 6.215 ms.
- Add A184L `--surface-cache-local-draw`: keep the cache palette pointer,
  interpolation and strides local in all four 8-bit mip drawers. Preserve
  exact output and legacy final state; reject different high-colour/dither
  stores. 4096 pixel/state-equivalence cases and benchmark tests pass, along
  with EE build and memory audit. PCSX2 measures 15.40 FPS and 6.215 ms/frame
  inside cache pixel generation, versus A183U's 15.20 FPS and 7.096 ms.
- Add A183U `--benchmark-no-vsync`: bypass display-refresh pacing during
  timedemo and wait for an explicit GS FINISH marker in both presentation
  paths. Restore VSync after playback; retain all demo frames and GIF waits.
  Deliver one cache-detail benchmark ELF. Host pacing/lifecycle/layout tests,
  EE build and memory audit pass. PCSX2 measures 15.20 FPS over three matching
  969-frame passes, versus VSync-paced A182C's 13.50 FPS. This timing-mode
  change establishes a new baseline, not a renderer optimization.
- Add `--frame-profile` over A165F demo1: raw per-stage presentation-interval
  averages, signed residual/negative count, explicit sample count and total
  frame time. Exclude warmup and invalid boundaries; no detailed ENT profiler.
  Host aggregation/layout tests and build pass; runtime results pending.
  A165F user result is 13.54 FPS versus A164R 13.53 FPS in PCSX2.
- Add A165F `--gs-alias-fused-walk`: capture ready, wholly unclipped world
  models during their Software triangle walk after the face test and before
  seam correction. Preserve complete Software drawing on capture failure and
  abort any queued prefix. 4096 host stream/queue cases and both builds pass;
  runtime validation pending. A164R demo1 measured 13.53 FPS, essentially
  unchanged from A163L's 13.52 FPS in PCSX2.
- Add A164R `--gs-alias-reuse-cull`: skip per-triangle Software calls when
  GS capture already rejected the same final face. Covers general in-bounds
  triangles and clipped fans, retaining failure fallback and exact visibility.
  252 payload-equivalence cases and both gameplay/benchmark builds pass;
  runtime validation is pending. Detail profile showed triangle loop/clip
  2.423 ms, vertex work 1.299 ms and model setup/rest 0.362 ms.
- Add `--ent-profile-detail`: split alias preparation into model setup/rest,
  vertex transform/project and triangle loop/clip, excluding nested raster
  and GS capture. Seven timing rows fit the result screen. Host exclusive-time,
  aggregation and layout tests plus build pass. Coarse user results identify
  alias preparation as the largest bucket (4.036 of 10.737 ms instrumented ENT).
- Add `--ent-profile` diagnostic over A163L demo1: exclusive timing for alias
  setup/transform/clip, Software raster, GS triangle preparation, mask clear/
  overlay scan and remaining ENT work. Exclude warmup; display mean ms per
  sampled render pass. Host timing/aggregation/layout checks and build pass.
  User v2 screenshots validate the result screen and matching 969-frame runs:
  A162S Combined 13.50 FPS versus A163L 13.52 FPS in PCSX2.
- Add `--ent-profile` diagnostic over A163L demo1: exclusive timing for alias
  setup/transform/clip, Software raster, GS triangle preparation, mask clear/
  overlay scan and remaining ENT work. Exclude warmup; display mean ms per
  sampled render pass. Host timing/aggregation/layout checks and build pass.
  User v2 screenshots validate the result screen and matching 969-frame runs:
  A162S Combined 13.50 FPS versus A163L 13.52 FPS in PCSX2.
- Fix benchmark results in v2: dedicated full-width screen, no diagnostic
  overlay or 320px HUD stretch after completion. All three runs and Combined
  use bounded text coordinates; measurement sequence unchanged. Host checks
  and both builds pass; PCSX2/PS2 visual confirmation remains pending.
- Add dedicated A162S/A163L `--demo1-benchmark` builds: automatic warmup and
  three demo1 timed runs, build-labelled results and combined FPS in console.
  Fixed viewsize/FOV, isolated build directories, no config write on shutdown.
  Host lifecycle checks and both builds pass; hardware results remain pending.
- Add experimental A163L (`--gs-alias-local-steps`) over A162S: snapshot immutable
  alias raster parameters outside the pixel loop. EE disassembly confirms
  fewer global loads; 4096 equivalence cases and NTSC 640 build pass. Runtime
  validation/performance remain pending. Record two A162S combat screenshots
  (8.3/8.6 FPS) as observations with differing scene loads, not measured gains.
- Add experimental A162S (`--gs-alias-span-mask-bounds`) over A161B: update
  alias mask bounds once per span while preserving pixel mask, color and Z.
  4096 host equivalence cases and NTSC 640 compile/pack pass. Runtime validation
  and performance measurement remain pending; see `docs/A162S.md`.
- Add A161B (`--gs-alias-packet-batch`) over visually accepted A160B. Extend
  bounded A+D batching to world alias models, flushing each model before its
  successor uploads a skin. Keep exact Software visibility masking, depth,
  palette rules and triangle order unchanged. `AP` counts previous-frame world
  alias geometry packets separately from weapon `WP`. Three-mode payload
  comparisons and build/memory checks pass; visual and timing tests are pending.
  A subsequent multi-enemy screenshot confirms `AL9/1163 VM60 WG1 WS0 WP3
  AP42 D0` at 7.8 FPS (ENT 31.1 ms, GS 17.7 ms). No matching A160B timing
  or explicit complete visual acceptance was supplied.
  A later A160B screenshot from the same combat area reports 7.1 FPS and
  GS 26.0 ms: the observed +0.7 FPS/-8.3 ms GS difference supports batching,
  but differing camera/model states prevent treating it as a controlled gain.
- Add A160B (`--gs-viewmodel-packet-batch`) over validated A159P to combine
  weapon triangles into bounded A+D packets: 28 triangles per packet in the
  256-entry profile. Flush before model/skin changes and preserve vertex/register
  order. World aliases retain per-triangle packets. `WP` reports previous-frame
  weapon geometry submissions. Host payload comparisons, build and memory
  checks pass. The user reported no weapon artifacts; the A160B screenshot
  confirms `VM30 WG1 WS0 WP2`, FPS 13.2, frame 76.0 ms, GUN 0.9 ms and
  GS 13.2 ms. Visual acceptance and active batching are recorded; no matched
  A159P timing or tested platform was supplied, so speedup remains unconfirmed.
- Add A159P (`--gs-viewmodel-preflight`) over visually accepted A158G.
  Capture weapon geometry with Software raster writes suppressed, then select
  ownership after particles and final current-world acceptance. Accepted GS
  weapons skip Software capture buffers/overlay; rejected candidates replay
  the whole weapon through Software with GS recapture disabled. `WS` counts
  actual Software weapon raster entry work (`WG1 WS0` is the target).
  Remove the unused before-weapon snapshot on this profile. Host phase tests,
  compile/pack and ELF memory audit pass. The user subsequently confirmed
  normal operation and estimated an approximately 1 FPS gain. This is a user
  observation, not a controlled benchmark; platform and WG/WS readings were
  not separately specified.
- Add A158G (`--gs-viewmodel-single-color`) as the next weapon ownership
  experiment over validated A157M. After complete weapon capture and current
  world-frame acceptance, remove Software weapon pixels from the indexed
  base, skip the weapon overlay and disable its GS destination-alpha test.
  Rejected/unsupported frames keep the complete Software weapon. `WG1` marks
  GS colour ownership, `WG0` the Software/no-weapon path. Software rasterization
  still prepares fallback; removing that CPU work remains pending. The user
  subsequently reported a successful A158G visual test; the WG reading and
  platform coverage were not separately specified.
  Host ownership tests and ELF memory audit passed (709864 B headroom).
- Reject A156F after the user reported a return to PS2 Browser at launch.
  The larger capture buffers added 794688 B of BSS without reducing the
  24-MiB Quake arena. The actual ELF load end plus arena and SDK stack exceeds
  32 MiB by 194456 B. Add A157M (`--gs-viewmodel-memory-budget`) to reserve
  the added buffers from the arena (1 MiB for NTSC 640), check malloc failure,
  and reject insufficient ELF memory headroom before packing. Full axe capture
  remains enabled. Build and budget checks passed; the user subsequently
  confirmed normal operation after the requested boot and idle/attacking axe
  checks. Platform coverage and long-session stability were not specified.
- Add A156F (`--gs-viewmodel-full-capture`) after the user reported that A155C
  still crops the axe at rest and during attacks. The weapon mask/overlay was
  limited to a centered 256x128 rectangle at 640 width (x=192..447), matching
  the vertical cuts in the screenshots. Capture the full CPU frame and stream
  nonempty RGBA tiles through the existing GS weapon texture allocation.
  Direct GS weapon colour and A155C clipped geometry remain enabled. Host
  tests reproduce the crop and check full-frame mask/tile coverage at 320/640;
  A156F failed at boot; the full-capture correction was subsequently confirmed
  by the user in A157M after fixing the EE memory budget.
- Add A155C (`--gs-viewmodel-clipped-capture`) to capture clipped weapon
  triangles on Software-depth frames. A154V captured in-bounds triangles but
  gated clipped fans on `r_drawpolys || currententity != &cl.viewent`, omitting
  weapon occluders from GS colour and depth when `r_drawpolys == 0`. Capture
  the same clipped fan and attributes used by Software; abort a partial weapon
  queue on capture failure. Host tests reproduce the A154V omission and check
  A155C across viewport/near clipping, seam UV and fan attribute parity.
  The user subsequently confirmed that weapon models are fixed in A155C.
  The confirmation did not specify the platform or animation coverage;
  validation on both targets remains to be recorded. Software overlays remain.
- Reject A154V on both PCSX2 and real PS2: its exact destination-alpha weapon
  stencil did not fix the internal weapon deformation. A153V also produced
  split or malformed weapons. The earlier claim that escaping the silhouette
  explained the defect was unproven. The separate emulator-only light/dark
  regions were reported absent on hardware; weapon deformation was not.
- A152M validated direct GS enemy colour constrained by the exact Software
  visibility mask: enemies remain visible normally without leaking through
  doors or walls. Add A153V to capture the first-person weapon for its
  depth-isolated final GS alias pass. Its proven Software overlay remains
  underneath as a conservative fallback for clipped weapon triangles.
- A151U validated a stable seam-free GS world with exact Software alias
  occlusion. Add A152M to return world alias colour to direct GS while using
  the Software rasterizer's exact visible-pixel result as a destination-alpha
  stencil. A Software alias overlay remains underneath only as a conservative
  coverage fallback; the first-person weapon remains Software-owned.
- A150N converted the nine near-plane rejects into a complete `N0/F1R0` GS
  frame, but its scanline-fragment boundary restored a visible floor seam.
  Add A151U to retain the exact Software world colour as a complete underlay
  only on Software-Z alias frames. GS remains the presented world layer, while
  the underlay closes any subpixel hole between near-span fragments.
- A149W fixed weapon duplication and retained exact enemy occlusion, but its
  Software-Z frames frequently rejected the complete GS world with `F0R2`:
  the captured test case reported `WB 157/166` and nine near-plane rejects.
  Add A150N to submit only near-clipped ordinary BSP faces through Quake's
  exact visible spans while keeping the validated full-polygon GS path for
  every other face.
- A148O confirmed that exact Software-Z alias ownership removes the distant,
  angle-dependent enemy leaks. Its isolated direct weapon was still captured
  alongside the Software viewmodel overlay and could split or duplicate. Add
  A149W to keep the weapon in one Software-overlay owner as well; GS continues
  to own the BSP world, while all alias-model pixels now come from one exact,
  non-overlapping path.
- Reject A147S: fractional alias XY retained the distant leak and introduced
  occasional long triangles from mixed clipped/unclipped model paths. Add
  A148O as a correctness checkpoint: retain direct GS BSP and the isolated
  direct weapon, but rasterize world alias models against Quake's exact
  Software Z and restore only their sparse visible pixels over the GS world.
  This intentionally restores CPU scan cost while isolating whether the
  remaining defect is fundamental to GS alias coverage versus world Z.
- Reject A146P: extrapolating inverse-Z onto the seam-coverage expansion
  exposed hidden map surfaces and retained the alias leak. Add A147S to fix
  the corresponding mismatch at its actual source: Quake truncates alias X/Y
  to integer pixels after computing inverse-Z at fractional projected
  positions. Preserve those fractional coordinates for unclipped GS alias
  triangles so GS interpolates depth on the geometry that produced it.
- A145Z retained the distant, camera-angle-dependent alias leaks with Z32,
  excluding depth-buffer precision. Add A146P to correct the depth plane after
  the established one-pixel BSP coverage dilation: derive affine inverse-Z
  from each face's original projected vertices and re-evaluate it at every
  expanded vertex. This keeps seam-free colour coverage and `SCN 0.0` while
  removing the systematic Z tilt caused by moving XY without moving Q.
- A144S successfully removed the Software span/Z pass (`SCN 0.0`) but exposed
  small enemy fragments through both ordinary walls and moving doors. A143Z's
  retained Software Z had still pre-culled wholly hidden alias triangles, so
  its short visual check did not validate standalone GS occlusion. Add A145Z:
  keep the fast full-polygon path, but promote the shared native BSP/brush/
  alias depth buffer and matching inverse-Z conversion from Z16 to Z32. This
  isolates depth precision without restoring CPU rasterisation or Z upload.
- PCSX2 validation of A143Z found no regressions with direct BSP Z16 replacing
  the Software-depth upload. Add A144S to remove the corresponding CPU work on
  validated GS frames: visible alias models no longer force the world through
  `R_ScanEdges` merely to produce an unused Z image. Unsupported, turbulent,
  menu, warp, and atomically rejected frames retain the established Software
  fallback and old-front-buffer recovery.
- PCSX2 validation of A142G confirmed stable GS ownership, intact weapons and
  enemies, correct occlusion, and removal of the moving floor seams. Add A143Z
  as the first Software-depth retirement probe: full BSP polygons keep their
  own GS-rendered Z16 layer, world depth is normalized to Quake's matching
  `inverse_z * 32768` alias scale, and the per-frame Software-Z DMA replacement
  is skipped. The CPU depth pass and all fallback paths remain enabled until
  native GS occlusion is validated independently.
- A141P never presented a GS world frame: diagnostics showed all 155 BSP
  surfaces queued but only 87 counted in the atomic depth layer (`F0R2`,
  `Q0`). Add A142G to restore the ordinary-world depth classification that
  the retired span wrapper previously supplied implicitly. Complete static
  BSP polygons now all participate in shared GS Z, while brush models and
  every atomic completeness/resource gate retain their existing checks.
- Movement testing in A140D showed floor lines relocating as visible Software
  span topology changed, while full-polygon wall seams were already gone. Add
  A141P to submit complete ordinary BSP polygons into the already atomic GS
  world/depth layer instead of decomposing occluded faces into independent
  one-row triangles. Moving brush models retain exact span clipping.
- A139D's half-pixel GS coverage guard removed wall seams without a Software
  colour underlay, but shallow floor edges retained visible gaps. Add A140D
  with a one-pixel screen-space guard and a bounded two-pixel miter limit,
  preserving the same underlay-free renderer and depth behaviour.
- After A138U confirmed that exact Software colour beneath GS polygons removes
  the remaining BSP seams, add A139D as the underlay-free GS geometry fix.
  Ordinary opaque BSP polygons receive a bounded half-pixel outward miter in
  screen space, closing T-junction raster gaps while leaving texture STQ,
  native Software Z16, brush spans, and alias-model depth rules unchanged.
- A137R's nearest-subpixel rounding did not remove the remaining BSP seams.
  Add A138U as a coverage-safe underlay: on frames which already execute
  Quake's exact Software span pass to produce enemy depth, retain those span
  colours beneath the direct GS world. GS still owns the visible world and
  models, while any T-junction pixel missed by its independent polygon
  rasterisation resolves to the authoritative Software map pixel instead of
  stale framebuffer contents. PCSX2 validation confirmed that the visible
  seams disappear while enemy occlusion and the weapon remain intact.
- After A136H validation confirmed correct enemy occlusion, add the isolated
  A137R world-coverage probe. Round projected BSP coordinates to the nearest
  GS 12.4 subpixel in both edge-span and direct-polygon capture paths instead
  of truncating them, targeting the thin cracks visible at shared map edges
  without changing the validated native Z16 upload or alias depth test.
- After A135G validation confirmed that GS enemies are visible but do not leak
  through walls, add A136H as a bounded transfer optimisation. Upload native
  Software Z16 only through Quake's 3D viewport bottom; HUD rows are never
  sampled by world alias models and the isolated weapon pass clears its own
  depth. At the standard status-bar size this also keeps the transfer below
  libdraw's 16,384-qword split threshold.
- A134N exposed two independent integration defects. Add A135G: round the
  640x224 PSMZ16 allocation to its real 640x256 page footprint so depth DMA
  cannot overwrite later VRAM textures, and keep a validated GS world eligible
  for presentation while Software edges generate the authoritative depth.
  Frames containing enemies can now exercise the GS alias/depth path directly
  instead of being deliberately rejected by the older A131S safety gate.
- A1330 proves the alias queue, host-to-local transfer, and GS depth test are
  functional: a uniform zero depth restores enemy models (and deliberately
  restores their leakage). Add A134N to remove the suspect Z32 conversion
  entirely. It uploads Quake's authoritative 16-bit inverse-Z buffer verbatim
  and maps direct alias vertices to the identical `inverse_z >> 16` scale.
- Add the A1330 diagnostic build after A132M correctly stopped alias leakage
  but rejected every enemy model. It preserves the identical PSMZ32 transfer
  and direct-alias queue while uploading a uniform zero depth image. Because a
  uniform image is independent of swizzle, this single test distinguishes a
  bad Software-Z conversion from a broken transfer or draw path.
- A131S confirms the Software depth path removes alias leakage while restoring
  weapons and enemies. Add A132M to preserve that authority across renderers:
  convert Quake's signed 16-bit inverse-depth buffer to the matching GS Z32
  scale, upload it after direct world colour, and render captured enemy models
  against it with the GS depth test. This is an intentionally staged
  optimisation; Software still produces world Z while alias rasterisation
  returns to GS. The initial A132Z staging array lived in static BSS and pushed
  the executable plus Quake's 24 MB heap against EE RAM, returning to PS2
  Browser. A132M instead allocates the transfer stage inside that existing hunk.
- A130X showed that forcing alias geometry into the world's `XYOFFSET` removes
  correctly visible weapons and enemies without fixing the surviving leak.
  Add A131S as a correctness gate: before direct-world ownership is selected,
  a non-player alias model in the PVS forces the complete frame through
  Quake's authoritative Software colour and depth path. Alias-free frames keep
  the fast GS world, while doors and walls can no longer lose occlusion.
- A129D depth-prefilled complete brush polygons but left the same enemy pixels
  visible through both brush and ordinary BSP surfaces, excluding exact-span
  coverage as the cause. Add A130X to submit direct alias XYZ in the identical
  `+2048` GS 12.4 coordinate space and `XYOFFSET` used by world polygons. This
  removes independent world/alias screen-plane quantization while preserving
  their established depth values and ownership.
- Software control testing after A128O confirms that enemies showing through
  doors and brush walls are a GS-only depth-coverage defect, not alias geometry
  extending beyond its collision box. Add A129D: exact one-row brush spans keep
  owning colour, while the complete clipped brush polygon first performs a
  colour-masked Z32 prefill. Direct alias models therefore see a continuous
  brush occluder without exposing hidden brush colour.
- Add A128O after A127V validation exposed a direct alias model at the depth
  boundary of a moving BSP door. The complete direct scene now uses `GEQUAL`
  consistently, and only moving brush surfaces receive the existing tiny Z32
  priority. This targets brush/alias edge ties without changing ordinary world,
  model, view-model, sprite, particle, or turbulent ownership.
- Validate A126E in PCSX2 with a close enemy remaining complete while entity
  time fell from roughly `9.8 ms` to `1.7 ms`; total render time in the supplied
  comparison fell from `26.1 ms` to `11.2 ms`. Add A127V to apply the same
  exact-write optimization to the isolated first-person weapon overlay. A
  fully GS-owned weapon no longer copies and compares a 256x128 Software
  rectangle; CPU materialization is limited to actual clipped Software writes.
- Validate A125S in PCSX2 with `SP1/2/0`: the captured explosion sprite drew
  correctly and no sprite capture was rejected. Add A126E as a conservative
  entity-overlay CPU optimization. Confirmed direct profiles no longer copy
  and compare the complete 640x224 framebuffer around every entity pass;
  Software alias rasterizer writes now build a sparse overlay range directly.
  Frames with no Software-owned alias pixels skip overlay materialization,
  while clipped-model fallback and A125S sprite/overlay atomic rejection stay
  intact.
- Validate A124P in PCSX2 with `P1088/0`: a dense particle burst remained
  complete with no rejected captures or visible depth problems. Add A125S as
  the sprite ownership follow-up. A direct frame containing both a captured GS
  sprite and depthless Software fragments from a clipped alias model is now
  rejected atomically, avoiding draw-order-dependent overlap. Sprite capture
  also refuses ownership if its shared texture allocation is unavailable.
- Add A124P as the next sprite/particle validation build. Direct-world frames
  no longer test particles against the stale Software Z buffer; captured
  particles instead use the shared GS depth buffer, as sprites already do.
  A rejected or overflowing particle capture now invalidates the entire direct
  frame so an incomplete mixture of GS world and Software particles is never
  presented. Recovery frames retain their conservative Software Z test.
- Validate A123S in PCSX2: water and portal rendering is restored and the
  portal-proximity hang is gone. Add A123S as a safety rollback after
  A119T-A122H direct turbulent tests
  continued to corrupt water/portal output and A122H could hang near a portal.
  Visible water, lava and teleports now retain the established Software owner
  and explicitly prevent the next frame from retrying direct world ownership.
  Ordinary scenes can resume GS ownership once no turbulent surface is visible;
  validated GS world, alias lighting and close-model clipping remain enabled.
- Add A122H after A121G removed GIF desynchronisation but turbulent textures
  still sampled as solid colours or unstable bands. Water, lava and portals
  no longer reuse the large PSMT8 alias-model texture and transparent CLUT.
  Their generated 64x64 palette tile is expanded on EE and uploaded to a
  dedicated page-aligned RGBA32 texture, isolating turbulent sampling from
  PSMT8 swizzle/TBW and alias-pass residency.
- Add A121G after A120R proved texture-coordinate range was not the primary
  turbulent failure. The turbulent state packet declared eleven A+D writes
  but emitted twelve; its trailing RGBAQ was therefore parsed as a new GIF tag
  and desynchronised every following triangle packet. Declare all twelve state
  writes so water, lava and teleporter geometry reach GS intact.
- Add A120R after A119T exposed corrupted turbulent sampling on water faces
  with large absolute map texture coordinates. Turbulent STQ now subtracts a
  shared whole-repeat origin before GS submission, preserving the animated
  64x64 phase while keeping interpolation in the stable range already used by
  ordinary BSP colour. Faces spanning sixteen or more repeats are rejected
  atomically until turbulent subdivision is implemented.
- Add A119T as the first safe direct turbulent-world test. The prior dormant
  path accepted only almost wholly visible water polygons using a 95-percent
  area heuristic and could still cover opaque occluders. Direct polygon frames
  now capture Quake's already frustum/near-clipped water or lava polygon,
  generate the matching animated 64x64 turbulent tile, and draw it after the
  opaque world against the same complete GS depth buffer. Turbulent acceptance
  participates in atomic world/depth accounting; capture failure holds the
  frame and returns the following frame to Software ownership.
- Validate A118C in PCSX2: first-person weapons remain complete and enemies no
  longer disappear when touching the player, crossing the near plane, or
  entering the general alias clipping path. CPU-clipped enemy triangles may
  keep GS ownership when accepted; fully in-bounds models retain A115A's
  all-or-nothing preflight and rejected clipped fragments remain covered by the
  exact A116M Software-write overlay.
- Add A117V after A116M proved that the disappearing first-person weapon was
  not an overlay-mask error: its ordinary placement crosses the bottom of the
  alias viewport and therefore enters the general clipping path. A115A had
  incorrectly applied whole-model Software fallback there to the view model as
  well as world entities. World alias models remain atomically owned, while the
  isolated final weapon pass again lets GS own accepted triangles and restores
  only clipped Software triangles through the exact A116M write mask.
- Add A116M after A115A Software-fallback enemies and weapons appeared with
  holes or as isolated body parts. Direct polygon frames do not maintain a
  meaningful Software world framebuffer, so colour-difference capture could
  mistake a newly written alias pixel for unchanged background. The Software
  alias rasterizer now marks every depth-passing framebuffer write; entity and
  view-model overlays combine that exact mask with the legacy difference mask
  for sprites and other fallback content, without allocating another full
  screen buffer.
- Add A115A atomic alias ownership after validating A114L lighting. A direct
  frame suppresses Software colour only when the complete in-bounds alias
  model has been accepted by the bounded GS queue. Models entering the general
  viewport or near-plane clipping path abort their queued prefix and remain
  wholly Software-owned, eliminating per-triangle mixed ownership. The `AO`
  diagnostic reports committed non-view-model GS owners.
- Validate A114L in PCSX2: enemies and the first-person weapon now follow the
  scene lighting and retain directional Gouraud shading in the previously dark
  corridor. Direct GS alias models use `MODULATE` instead of `DECAL`, allowing
  Quake's captured per-vertex light to affect their skins. Quake's 64 colormap
  grades are converted to the GS modulation range where 128 is neutral and 2
  is the darkest grade; the previous 192..255 values both overbrightened and
  were ignored by `DECAL`.
- Validate A112C in PCSX2: per-surface GS region clamping removed the black
  bands completely with a complete `GC1` world pass. A113F retains the exact
  clamp bounds but folds the state write into each ordinary face's existing
  draw packet, avoiding a separate DMA submission for every visible surface;
  span-clipped brush faces keep one shared clamp setup before their fragments.
- Add A112C after identical black rows survived both RGB16 and RGBA32 atlas
  controls. It returns to the validated PSMT8 surface atlas and programs GS
  `REGION_CLAMP` before every face so STQ can sample only that face's packed
  cache rectangle, never an empty atlas shelf or neighbouring surface. This
  directly tests atlas bleed as the common cause of the earlier camera-shaped
  light/dark regions and the later black bands.
- Add A111R after A110C removed colour corruption but retained black rows from
  the PSM16 atlas. This transport control converts the validated paletted cache
  into a nearest-filtered 512x512 RGBA32 atlas, keeping the allocation at one
  MiB while bypassing the suspect 16-bit GS storage layout. It also stops
  rebuilding the unused parallel high-colour cache, restoring normal cache
  reuse and removing A109/A110's diagnostic CPU cost.
- Add A110C as a strict RGB16 transport control after A109S reported complete
  cache coverage (`H0/N`) while remaining corrupt. It retains the same PSM16
  atlas, current GS state, nearest sampling, and high-colour producer metrics,
  but fills the atlas by converting the validated final 8-bit surface cache at
  pack time. This isolates the producer's RGB words from the GS transfer and
  sampling path without reintroducing A99C's blur.
- Replace A108H's invalid interpolation between discrete Quake colormap
  indices with A109S continuous RGB intensity. The original 8-bit cache is
  still produced for Software fallback, fullbright texels remain unshaded,
  and a per-pixel coverage map repairs any unwritten RGB16 texels before GS
  staging. The metrics marker reports the last cache as `Hmissing/total` so a
  PCSX2 capture distinguishes a producer hole from a lighting calculation.
- Added the A29Q complete visible-BSP queue trial: ordinary world polygons are
  clipped against the near plane and all four viewport planes before GS
  submission, the old area/70%-visibility selection heuristics are removed,
  and the EE-side queue now matches Quake's 800-surface default pool.
- Added BSP queue diagnostics for candidates, clipped polygons, rejected
  surfaces, and capacity drops. Software colour remains the safety base until
  PCSX2 confirms complete coverage with zero drops.
- Clamp clipped BSP screen coordinates before converting them to unsigned GS
  12.4 fixed point; subpixel-negative boundary intersections in A29Q wrapped
  to 65535 and produced full-screen stretched texture bands.
- Restore the validated sixteen-repeat base-texture coordinate limit in A29T
  and report those explicit software fallbacks separately as `U`; A29Q had
  mixed the geometric queue expansion with an unvalidated ST-range expansion.
- Quarantine the unsafe A29 polygon clipper in A29S: boundary-crossing BSP
  surfaces now remain software-owned and are counted as `X`, while fully
  projected surfaces still exercise the expanded 800-entry GS queue.
- Composite the diagnostic panel as the final indexed GS overlay in A30D so
  direct world, sprite, particle, and view-model passes cannot cover it.
- Replace A29's artificial view-space `z=8` BSP clipping with Quake's exact
  four world-space `view_clipplanes` and `NEAR_CLIP` projection clamp in A31F;
  report accepted clipped surfaces as `C` and clip fallbacks as `X`.
- Replace generated BSP boundary vertices with GS-native scissor clipping in
  A32S. The world pass uses a signed `XYOFFSET=2048`, preserves original STQ
  vertices, and falls back as `X` only near the camera plane or outside the
  representable signed window.
- Promote successfully queued ordinary BSP surfaces to exclusive GS colour
  ownership in A33H. Software still writes their Z spans for fallback-entity
  occlusion, while rejected (`X`/`U`) and dropped surfaces keep full software
  colour rendering. Reapply the completed HUD after all direct 3D passes so
  it cannot be covered by GS geometry.
- Guard A34O scissored BSP ownership against mixed-depth overdraw: compute a
  viewport-clipped 2D area for diagnostics only and compare it with Quake's
  final visible spans. A materially occluded `C` polygon becomes an `X`
  software fallback instead of covering its software-only occluder. Rendered
  GS vertices and STQ coordinates remain identical to stable A32S.
- Quarantine all boundary-crossing BSP surfaces as `X` in A35X after A34O
  showed that visible-area agreement cannot prove safety against software-only
  depth. Fully in-window ordinary surfaces can remain GS-owned; scissored
  ownership is deferred until fallback BSP depth is shared with GS.
- Extend mixed-depth protection to every ordinary BSP surface in A36V. A
  fully in-window polygon is GS-owned only when at least 98% of its projected
  viewport area (with a 32-pixel raster tolerance) appears in Quake's final
  visible spans; partially occluded polygons remain `X` software fallbacks.
- Suspend direct BSP colour ownership in A37Z after a single accepted polygon
  could still cover software-only geometry. The complete software BSP image
  is retained, while eligible queued polygons write GS depth only for direct
  model/sprite/particle occlusion. Lightmap drawing is skipped in this bridge.
- Add the A38B atomic ordinary-BSP frame builder. Full-layer acceptance is now
  tracked separately from the conservative A37Z depth subset, with explicit
  ready/failure diagnostics. This is a non-rendering promotion gate: BSP final
  colour remains completely software-owned.
- Split A39D ordinary-BSP builder failures into invalid input, near-plane,
  signed coordinate-range, UV-range, and capacity counters so the next
  migration step targets a measured blocker without changing visible output.
- Add A40N view-space near-plane clipping to the atomic ordinary-BSP builder.
  Generated boundary vertices interpolate texture and lightmap coordinates but
  remain diagnostic-only and cannot enter the stable A37Z depth bridge.
- Add A41F four-plane Quake frustum clipping after near clipping in the atomic
  ordinary-BSP builder. Generated frustum vertices remain diagnostic-only, so
  the stable A37Z visible result and conservative depth bridge are unchanged.
- Add the A42P atomic BSP resource manifest. Frame readiness now also requires
  streamable base textures, eligible lightmaps, and initialized GS cache
  allocations; diagnostics report validated texture/lightmap counts as `P`.
- Split A42P resource-manifest failures in A43Q into cache, base-texture,
  missing-lightmap, lightmap-dimension, and dynamic-source reasons. Diagnostics
  retain partial manifest progress and report the first failing dimensions.
- Support legal ambient-only (`lightofs = -1`) ordinary BSP surfaces in the
  A44A resource manifest and lightmap builder, using stable surface identities
  as cache keys while avoiding NULL sample reads.
- Add the A45M dry-run resource scheduler. Atomic BSP preflight now simulates
  the bounded base-texture and lightmap LRU caches and reports predicted upload
  counts plus lightmap transfer size, while preserving A37Z software colour.
- Add A46S bounded EE lightmap staging. Every validated ordinary-BSP lightmap
  payload is now built before rendering; staging overflow rejects the complete
  future GS colour layer as `Q6` without changing the visible A37Z output.
- Add the A47R staged-lightmap dry replay. Preflight now reads and validates the
  complete contiguous payload sequence, publishes replay size and checksum,
  and wires future cache uploads to staged data while GS BSP colour stays off.
- Add the A48U upload-only resource residency pass. It verifies that all unique
  ordinary-BSP base textures touched by the Software surface pass remain in the
  24-slot GS cache, then uploads the complete staged lightmap stream through the
  bounded eight-slot GS cache without submitting framebuffer colour geometry.
  Any residency or upload-plan mismatch rejects the atomic layer as `Q8/F0R6`.
- Split the A48V resource and object diagnostics across two rows and extend the
  final metrics overlay to 74 pixels so all counters remain visible at 640-wide.
- Add the A49C opt-in ordinary-BSP colour comparison profile. It removes the
  world framebuffer mask only after `F1R0/Q0`, draws every accepted base
  surface plus its staged lightmap through GS, and otherwise retains the
  complete Software colour frame without submitting a partial GS colour pass.
- Add A50V one-frame-delayed GS colour execution accounting. `GC` reports
  whether the previous complete BSP colour pass ran and its submitted/expected
  base surfaces; `GL` reports submitted/expected lightmap passes. This audits
  actual GIF output without changing A49C ownership or rendering state.
- Fix A51V lightmap execution accounting so `GL` reports only the previous
  completed frame instead of accumulating published counts across frames. The
  GS rendering and ownership paths are unchanged.
- Promote the unchanged A51V ordinary-BSP colour path to the explicit A52P
  `--gs-world-color` profile after all three fixed PCSX2 scenes reported
  complete base/lightmap submissions (`185/185`, `57/57`, and `29/29`) with
  `GC1`, `F1R0`, and `Q0`. Keep `--gs-world-color-compare` as the audit and
  rollback profile, and isolate the promoted profile in its own build directory
  so incremental builds cannot reuse non-world-colour object files.
- Reconfirm A52P in PCSX2 with complete `182/182`, `89/89`, and `29/29`
  base/lightmap pairs and no stripes or full-screen colour contamination.
- Add the diagnostics-only A53D brush-model inventory profile. The overlay now
  reports candidate/visible brush entities and submodel surfaces reaching the
  software span renderer while ownership remains explicitly `SW`; no brush
  geometry is submitted to GS in this profile.
- Correct the brush inventory lifetime in A54D. Brush entity and submodel
  surface counters now reset once before the entity walk and survive later
  texture-cache segment resets, fixing misleading `E0/0 S>0` captures without
  changing any rendering or ownership path.
- Validate the A54D Software-owned inventory baseline with `E4/8 S6 SW` at the
  closed door and `E2/8 S3 SW` at the nearby platform. Add the A55C
  `--gs-brush-capture` preflight: after Quake transforms the brush camera and
  frustum into model-local space, it clips and projects candidate surfaces and
  reports ready/rejected counts, vertex totals, and a checksum. The profile
  returns before GS queueing or drawing, so brush colour ownership remains
  Software until the capture is validated.
- Validate A55C in PCSX2 for the ordinary world, closed door, and nearby
  platform with every brush candidate ready and zero rejections. Add the A56C
  `--gs-brush-color-compare` profile: ordinary BSP and visible brush-model
  surfaces now share one batch, one resource preflight/residency gate, and one
  GS colour decision. A brush reject, incomplete capture, batch-accounting
  mismatch, or resource failure suppresses the complete GS compare colour
  layer while retaining Software as the safe underlay.
- Add the A57N `--gs-npot-resample` correction after A56C submitted complete
  combined batches (`27/27` and `22/22`) but displaced the animated `48x48`
  button artwork inside the `64x64` extent encoded by GS TEX0. The bounded
  texture cache now nearest-resamples NPOT source images to that encoded extent
  before upload, preserving their normalized surface phase and repeat count
  instead of sampling an uninitialized padded border.
- PCSX2 A57N reproduced the displaced secret-door artwork unchanged. BSP
  inspection then confirmed that the affected `basebutn3` / `+0basebtn`
  surfaces and textures are `32x32`, excluding NPOT upload as the cause for
  this scene. Add the isolated A58G `--gs-brush-span-guard` profile: brush
  colour is eligible only when the complete projected polygon agrees with the
  final Software span coverage. A partial door-jamb or secret-door face now
  rejects the whole atomic GS compare layer and leaves Software visible.
- Validate A58G in PCSX2. A fully visible scene retained the combined GS layer
  with `C6/6 R0`, `GC1:27/27`, `GL27/27`, and `F1`. At the problematic secret
  door, two of three brush candidates failed the span guard (`C1/3 R2`), the
  atomic layer remained unsubmitted (`GC0:0/0`, `GL0/0`, `F0`), and the single
  correctly aligned Software diamond confirmed that full-polygon GS overdraw,
  rather than NPOT texture upload, caused the apparent texture displacement.
- Add the isolated A59S `--gs-brush-span-clip` comparison profile. A brush face
  which fails A58's complete-polygon coverage test is retained as one atomic
  batch surface but its final colour and lightmap are emitted as one-pixel-high
  quads matching Quake's visible span list. Base STQ, lightmap STQ, and inverse
  depth are evaluated from affine screen planes derived from the projected
  face. The shared pool is bounded to Quake's 3000-span frame capacity; invalid
  geometry or exhaustion rejects the candidate and preserves whole-layer
  Software fallback. `BM ... Xsurfaces/fragments CMP` exposes use of the path.
- PCSX2 A59S exercised two span-clipped surfaces and 129 fragments (`X2/129`)
  with complete `C3/3 R0`, `GC1`, and `F1`, but retained the duplicate diamond.
  Add A60Q `--gs-brush-software-stq`: before GS capture, Quake now calculates
  the same miplevel and `D_CalcGradients` used by `D_DrawSpans8`. Span base STQ
  is derived from those exact s/z, t/z, 1/z planes, fixed-point phase
  adjustments, and texture minima; projected-polygon STQ remains the A59
  control path and lightmap coordinates remain planar.
- PCSX2 A60Q still showed the duplicate diamond with `X2/119`, `C3/3 R0`, and
  `GC1`; a fully visible view used no span fragments (`X0/0`, `C6/6 R0`) yet
  retained large incorrect/black brush regions. Add A61A
  `--gs-brush-all-spans` to route every visible brush surface through its final
  Software spans and exact Software-gradient base STQ. The surfaces remain in
  A56's single atomic world/brush batch, and any invalid fragment or bounded
  pool exhaustion still suppresses the whole GS colour layer.
- PCSX2 A61A routed all brush candidates through exact spans (`X3/155` and
  `X6/293`) with complete `C3/3` or `C6/6`, `R0`, and `GC1`, but retained both
  the duplicate diamond and the black/right-side corruption. Add the isolated
  A62B `--gs-brush-base-only` profile: ordinary BSP lightmaps remain enabled,
  while only brush GS lightmap blending is omitted so one visual comparison
  separates brush base sampling/STQ from brush lightmap coordinates/blending.
- PCSX2 A62B retained the displaced button/base texture and right-side brush
  corruption after only brush GS lightmaps were removed, isolating the defect
  to base sampling rather than lightmap coordinates or blending. Add A63U
  `--gs-brush-affine-uv`: span-rendered brush base textures now use fixed GS
  `UV` interpolation, mirroring the earlier correction that aligned displaced
  alias skins with Quake's Software rasterizer; ordinary BSP STQ is unchanged.
- PCSX2 A63U froze during the comparison, with the last completed diagnostics
  showing `GC0/F0`. Remove dynamic affine-UV selection from the test profile.
  Add A64A `--gs-brush-affine-st`, which keeps the stable STQ GIF/register
  sequence, uses constant texture `Q=1` for affine brush base interpolation,
  and preserves true inverse depth separately for XYZ/Z testing.
- PCSX2 A64A restored stable execution but left the two-part displaced diamond
  unchanged, excluding perspective versus affine interpolation. Add A65C
  `--gs-brush-surface-cache`: after `D_CacheSurface`, each brush face uploads
  Quake's exact mip-selected, phased, and already lightmapped Software cache as
  a unique GS texture and addresses it in surface-local coordinates. Ordinary
  BSP textures and the atomic combined-layer fallback remain unchanged.
- PCSX2 A65C aligned the diamond, confirming that Software's surface-local
  cache phase is correct. The image then exposed two cache-transport issues:
  animation changes pixels behind a stable cache pointer, so normal key hits
  did not re-upload them; and NPOT surface-cache rectangles were sampled using
  the larger power-of-two TEX0 extent, stretching the large door into empty
  texels. A66R refreshes resident brush cache payloads and applies the bounded
  nearest-resample conversion to the encoded TEX0 size.
- PCSX2 A66R restored both the animated aligned button and the large door, but
  showed jumping lighting and dark rectangular texture substitutions. The
  brush upload key was the recyclable `surfcache_t` allocation address, so a
  later surface could replace an earlier face's resident GS payload in the
  same frame. A67K `--gs-brush-stable-cache-key` instead keys each payload by
  its owning surface's stable mip-cache slot while retaining forced content
  refresh and NPOT-to-TEX0 resampling.
- PCSX2 A67K retained dark rectangular regions on static world geometry despite
  stable per-surface brush keys and complete `GC1:45/45`, `R0` accounting. Add
  A68B `--gs-world-base-only`, which intentionally skips the separate complete
  GS world lightmap draw while retaining world base colour, corrected brush
  surface caches, resource preflight, and atomic Software fallback.
- PCSX2 A68B removed every dark rectangle with the world lightmap draw omitted,
  proving that ordinary base textures and geometry were not producing those
  blocks. Add A69Q `--gs-lightmap-aligned-stage`: every staged RGBA lightmap now
  begins on the 16-byte boundary required by the GIF DMA `REF` emitted by
  `draw_texture_transfer`, and atomic dry replay follows the same padded layout.
  This prevents an odd-sized preceding surface from shifting all later DMA
  sources while retaining the existing bounded cache and whole-layer fallback.
- PCSX2 A69Q substantially reduced the lightmap corruption but left isolated
  bright, surface-sized rectangles with complete `GC1/GL/R0/F1` accounting.
  Add A70S `--gs-lightmap-draw-stream`: after the unchanged aligned preflight
  and bounded residency proof, the final colour pass uploads each surface's
  exact staged lightmap into one fixed GS slot immediately before submitting
  that surface. This removes LRU identity/reuse from final sampling without
  weakening whole-layer Software fallback.
- PCSX2 A70S left the bright rectangles unchanged even when every final
  lightmap was uploaded immediately before its matching surface, excluding
  cache identity and reuse. Add A71L `--gs-lightmap-linear`: restore the
  aligned bounded cache and enable bilinear minification/magnification only for
  the low-resolution lightmap. This matches Software's interpolation between
  16-unit lighting samples without blurring indexed world base textures.
- PCSX2 A71L softened but did not remove the bright regions, proving they were
  values from the approximate separate lightmap overlay rather than cache or
  geometry holes. Add A72C `--gs-world-surface-cache`: ordinary BSP faces now
  use Quake's exact mip-selected, phased, palette-lighted Software cache just as
  the corrected brush path does. Payloads are copied into a bounded aligned EE
  frame stage before cache recycling, streamed through the 24 GS slots under
  preflight, and drawn without a second lightmap layer.
- PCSX2 A72C removed the remaining light blocks and ordinary-world texture
  displacement, validating exact Software surface-cache content and STQ, but
  fell to about 5 FPS because every visible face was synchronously uploaded at
  capture, residency, and final draw. Add A73D
  `--gs-world-surface-defer`: capture copies only to the bounded EE stage and
  residency validates that staged stream without touching GS; the sole physical
  transfer is deferred to the surface's final draw use.
- PCSX2 A73D retained the exact corrected image but remained limited to roughly
  7.5-10 FPS: 48-97 visible surfaces still meant 48-97 synchronous final GIF
  transfers. Add A74A `--gs-world-surface-atlas`: pack all exact world and brush
  surface-cache payloads into one guarded 1024x1024 PSMT8 frame atlas, transform
  their established perspective STQ into atlas space, and upload/bind it once.
  The exact-pixel profile also makes residency of the now-unused staged
  lightmaps validation-only instead of performing one physical upload per face.
  Allocation, packing, and residency remain inside the atomic preflight gate;
  overflow selects the complete Software fallback.
- PCSX2 A74A reduced representative complete frames from A73's 100-133 ms to
  67-77 ms, while preserving the corrected image. A dense 92-candidate view
  exposed traversal-order shelf fragmentation and safely fell back with
  `WB91/92`, `D1`, and `F0R3`. A75P stages the complete bounded source stream,
  sorts rectangles tallest-first only for atlas placement, then copies them
  into the atlas without changing batch/draw order or atomic fallback.
- A75P accepted the previously overflowing dense scene (`WB94/94`, `GC1`) but
  also exposed an older segmented-scan lifetime defect: a `MAXSPANS` flush
  called `D_DrawSurfaces` early and reset the GS batch, producing `F0R4` in one
  view. Add A76C `--gs-software-color-defer`: begin the GS frame once per full
  `R_ScanEdges`, preserve accepted surface-cache pixels and copied spans across
  segment flushes, and postpone Software colour writes. After one complete
  atomic finalize, successful GS frames discard the replay list; failures
  restore every deferred Software span before leaving the scanner. Software Z,
  sky, background, turbulent surfaces, entities, viewmodel and HUD remain.
- PCSX2 validation of A76C showed complete GS batches with `GC1` and reduced
  world colour cost to `COL 0.0-4.9` ms; total frame time is now dominated by
  edge scanning and scene traversal rather than duplicate colour rasterizing.
  A close wall crossing Quake's near plane exposed a full-screen stretched
  polygon. Add A77N `--gs-near-color-guard`: any opaque world/brush face that
  was near-clipped rejects GS colour ownership for the complete frame and
  triggers the existing exact Software replay. Ordinary non-crossing frames
  retain A76C's fast path. This is deliberately conservative until the normal
  world batch has matching near-plane geometry clipping.
- A77N correctly rejected the close-wall GS frame (`GC0`, near rejection), but
  its Software replay could still produce the brown canvas away from the wall.
  A78R fixes the replay state: each deferred surface now preserves and restores
  its complete `1/z` plane together with `s/z` and `t/z`. `D_DrawSpans8` no
  longer samples a surface using the final surface's depth gradients.
- A78R retained the canvas in a frame with three near rejects. The remaining
  defect was ordering across segmented edge scans: already deferred surfaces
  were replayed at frame end, after newly rejected surfaces had been drawn
  immediately. A79O flushes the accumulated replay at the first opaque reject,
  restores the current surface state, and disables further colour deferral for
  that frame. Software draw order is therefore identical to the original path.
- A79O still showed partial brown regions, so A80P moves the conservative
  decision before colour deferral. At the start of every edge-scan segment it
  checks Quake's already computed closest inverse depth (`surf_t.nearzi`). If
  any ordinary opaque surface reaches the five-unit near plane (with a small
  epsilon), earlier segments are replayed immediately and the current and all
  later segments use the original Software colour path.
- A80P left the reported partial canvases unchanged. Add A81S as a controlled
  safety/bisect build: retain the same GS participants and near rejection but
  compile out Software-colour deferral entirely. The build intentionally pays
  the old duplicate-colour cost so one PCSX2 comparison can distinguish the
  deferred/replay architecture from another renderer pass or source geometry.
- PCSX2 A81S removed both brown canvases, conclusively isolating the defect to
  A76-A80 deferred colour rather than another direct GS participant. A82I gives
  every deferred surface an immutable copy of its exact Software `surfcache`
  pixels and dimensions. Fallback no longer obtains its source indirectly from
  the most recent GS batch entry; successful `GC1` frames retain colour defer.
- A82I returned directly to PS2 Browser before program start. Its additional
  2 MiB static pixel pool raised `.bss` from 5.60 MiB in A81S to 7.94 MiB and
  the load segment to 8.75 MiB. A83M bounds the immutable replay pool to 1 MiB;
  exhaustion takes the existing ordered Software abort instead of risking
  corruption, and the executable returns below the observed loader boundary.
- A83M still returned to PS2 Browser. ELF program-header inspection identified
  the actual boundary: its load segment ended at virtual address `0x857C48`,
  while working builds ended below `0x800000`. A84L reduces the private pool to
  512 KiB, placing the calculated segment end below `0x800000`; pool exhaustion
  remains an image-safe Software fallback.
- A84L also returned to PS2 Browser, disproving `0x800000` as a sufficient
  loader boundary. The startup budget also includes the fixed 24 MiB Quake
  heap: A84L left only about 161 KiB below the 32 MiB EE limit. A85H subtracts
  the 512 KiB immutable replay pool from that allocation, restoring the
  combined executable-plus-heap footprint of the bootable A76-A80 builds.
- A85H booted after the heap compensation, confirming the combined EE memory
  budget diagnosis, but immutable cache replay still produced brown canvases
  on `GC0` fallback. A86R rasterises deferred Software colour into a private
  screen scratch buffer while the original cache and gradient state are live;
  fallback now copies finished pixels along saved spans instead of invoking
  `D_DrawSpans8` later with reconstructed global state.
- A86R retained the canvases, proving their pixels were correctly rasterised
  but composed in the wrong order. A87O makes immediate Software sky,
  background, and turbulent draws an ordering barrier: older deferred spans
  are restored first and the frame is explicitly forced out of GS colour.
  The central abort now always marks the GS frame invalid, including the near
  guard path, rather than relying on each caller to do so independently.
- A87O retained the same canvas geometry, excluding Software class ordering as
  the remaining source. A88S makes presentation atomic: after uploading a
  rejected (`GC0`) Software frame, it skips the entire direct GS scene pass,
  including the nominal depth-only world batch and direct entities. Direct GS
  composition now runs only for a validated `GC1` world frame.
- A88S exposed that the canvas frames were accepted GS colour frames: `GC1`
  could contain far fewer depth-safe surfaces (`Z`) than queued world faces.
  A89D requires every queued ordinary BSP face to pass the existing exact-span
  coverage/depth audit before `GC1`; one unsafe polygon now selects the atomic
  Software fallback instead of drawing its complete GS fan.
- A89D selected `GC0` as intended but retained the canvases, finally isolating
  them to Software-colour defer itself. A90C removes defer/replay/scratch from
  the active profile and restores immediate Software colour while preserving
  one GS candidate batch across the complete edge frame. Strict `GC1` may
  overlay validated GS colour; `GC0` presents the untouched Software image.
- A90C was clean at both former canvas scenes. A91W reuses Quake's final
  horizontal edge spans for ordinary BSP faces which fail the full-polygon
  coverage audit. Safe faces remain triangle fans; any invalid span or the
  fixed 3000-fragment budget still rejects the whole GS layer to clean A90C
  Software colour.
- A91W reached clean complete GS coverage in both test scenes (`GC1`, with
  `WB140/Z140` and `WB154/Z154`). A92O gives successfully queued world and
  brush spans exclusive colour ownership after one validated warm-up frame,
  while retaining Software Z. If the following frame fails atomic validation,
  it is not presented and the next frame automatically restores full Software
  colour, avoiding a visible partial-frame fallback.
- A92O reduced ordinary Software colour from roughly 12 ms to 0.1вЂ“2.6 ms but
  remained limited by 23вЂ“28 ms of edge scanning and up to 19.4 ms of GS span
  fragments. A93P activates Quake's dormant clipped-polygon driver path after
  a validated warm-up frame: visible BSP faces go straight to the existing
  surface-cache atlas and hardware Z batch without building edges or spans.
  Near-plane, sky, or turbulent faces reject that direct frame and trigger the
  held-frame/full-A92 recovery policy instead of exposing incomplete colour.
- A93P validation removed edge scanning and all Software world raster costs,
  but exposed that alias models still consulted the now-absent Software Z
  buffer. A94E captures both ordinary and Quake-clipped alias triangles on
  direct polygon frames, draws enemies against the shared GS world depth, and
  draws the weapon in an isolated final GS depth pass. Recovery frames retain
  the original complete Software alias path.
- A95S stops consulting the absent Software Z buffer for sprites on direct
  polygon frames, so explosion sprites reach the shared GS depth pass. It also
  enables colour filtering for the pre-lit surface-cache atlas, reducing the
  scanline-like sampling bands exposed by dynamic lights while indexed model
  and HUD textures remain point sampled.
- A96D keeps dynamic illumination out of the paletted surface cache used by
  direct world polygons. Static lighting remains baked; active dynamic lights
  are rebuilt into a small PSM32 texture and additively blended with bilinear
  GS sampling, avoiding palette-row moire without blurring the base world.
- A96D testing exposed excessive additive intensity and retained sampling
  bands in its replacement pass. A97N establishes a clean direct-rendering
  baseline by omitting world-surface dynamic lights entirely while retaining
  static lighting, weapon flashes, explosion sprites, models, and sharp base
  textures. The unstable additive pass remains isolated behind its own flag.
- Added the `A98D` direct-GS diagnostic profile. It keeps A97N's stable
  no-dynamic-light baseline and applies an 8x8 ordered distribution to the
  fractional lighting grade when Quake builds its paletted surface cache.
  This targets the static-light contour stripes without restoring the broken
  additive light pass or changing the GS atlas footprint.
- A98D testing turned the ordered cache pattern into large black GS-projected
  stripes, showing that point-sampled palette dithering is unsuitable for the
  direct polygon path. A99C instead expands only the visible cache rectangles
  to RGB16 in a 1024x512 atlas and filters actual colours. The reduced atlas
  height keeps its VRAM and EE footprint equal to the former 1024x1024 PSMT8
  atlas while retaining A97N's disabled dynamic world illumination.
- A99C blurred the world as expected from colour-space bilinear filtering but
  left the stripe geometry unchanged, excluding PSMT8 index filtering and the
  CLUT as its cause. A100Z returns to A97N's sharp point-sampled atlas and
  upgrades the shared world/entity depth buffer from PSMZ16 to PSMZ32, with a
  higher-precision inverse-depth mapping. This isolates screen-row polygon
  fighting between nearly coincident BSP world and brush-model surfaces.
- A100Z changed the former horizontal bands into larger camera-dependent
  polygon regions, confirming competing geometry rather than texture or
  lighting corruption. A101E retains high-precision PSMZ32 and changes the
  opaque world pass from strict `GREATER` to `GEQUAL`, allowing later brush
  faces to resolve an exactly coplanar tie consistently instead of winning
  different interpolated fragments across the screen.
- A101E testing left the camera-dependent regions essentially unchanged,
  proving the competing planes are close but not bit-identical in interpolated
  depth. A102B gives only later BSP brush surfaces a small fixed PSMZ32 bias so
  a platform or door stopped flush with the static floor wins consistently;
  the sharp A97N surface-cache atlas and disabled dynamic lights are unchanged.
- A102B testing also left the regions essentially unchanged, excluding
  world/brush depth competition. A103A preserves the same geometry and Z32
  values but divides the cached atlas coordinates on the EE and submits Q=1,
  intentionally switching the base world to affine interpolation. This
  isolates GS perspective ST/Q as the source of triangle-fan-shaped regions;
  oblique texture distortion is expected in this diagnostic profile.
- A103A distorted texture projection as expected but did not remove the
  light/dark regions, excluding perspective ST/Q. Inspection then found a
  concrete packet overflow: a clipped 24-vertex BSP face requires up to 207
  A+D writes, while the shared GIF scratch packet held only 160. A104P expands
  it to 256 entries, adds a compile-time maximum-face assertion, and restores
  the normal sharp, perspective-correct A100Z world path.
- A104P removed the packet overflow but left the reported light/dark regions,
  proving it was an independent safety bug. A105F disables texture mapping
  only for the ordinary GS BSP batch and draws every submitted world/brush
  triangle with the same flat colour. Geometry, clipping, ordering, and Z32
  remain unchanged, so any textured regions identify missing GS coverage and
  visible Software underlay; uniform output instead implicates cache/atlas data.
- A105F produced a completely uniform world with no underlying textured
  regions, proving GS polygon coverage is complete and locating the artifact
  exclusively in the textured surface-cache path. A106U restores normal
  perspective texture mapping and atlas packing but rebuilds each diagnostic
  cache without static or dynamic lightmaps. It separates cache lighting from
  atlas placement/coordinates while keeping the A104 packet fix.
- A106U removed every light/dark region while retaining sharp, correctly
  mapped textures, definitively locating the artifact in Quake's lightmap
  contribution to the paletted surface cache. A107L restores static lighting
  but replaces the lightmap samples within each surface by their average. This
  separates erroneous within-face interpolation from bad per-face light data.
- A107L reduced the artifact to uniform BSP-face regions, confirming that the
  internal light gradient exposes the discontinuities while the atlas still
  addresses the intended face. A108H keeps exact static-light gradients but
  builds a parallel RGB16 cache, blending adjacent Quake colormap rows with
  the original fractional light value before atlas upload.
- Added a masked full-scene software entity overlay for the exclusive hybrid
  profile. It captures only pixels changed by Quake's Z-tested entity pass and
  restores them after the direct GS world, preserving correct wall occlusion.
- Added `--gs-exclusive-ownership`, an explicit migration policy where a
  successfully queued direct GS sprite or particle suppresses its software
  copy while failed captures retain the software fallback.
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
- Added an optional GS world batch, originally limited to 48 surfaces and now
  expanded to the complete default software surface pool, grouped by base texture with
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
- Added `--gs-alias-probe`, a bounded capture of projected alias-model
  triangles that mirrors Quake's backface rejection and seam correction while
  leaving the validated software model renderer unchanged.
- Added `AL`, `VM`, and `DROP` diagnostics for captured alias models,
  view-model triangles, and probe-buffer overflow.
- Added an isolated `--gs-alias-direct` validation profile for submitting
  captured alias triangles as flat-colour GS geometry while retaining the
  software-rendered models as a fallback.
- Added software-Z visibility sampling for alias-direct triangles so BSP walls
  outside the bounded GS world batch still occlude experimental model geometry.
- Added Gouraud alias lighting and an experimental per-model PSMT8 skin upload
  with perspective-correct GS texture coordinates to the alias-direct profile.
- Added an L3 test shortcut that enables god mode and grants all base-game
  weapons with full ammunition for faster renderer testing.
- Added an optional direct GS sprite profile with clipped polygon capture,
  PSMT8 frame uploads, transparent-index testing, depth writes, diagnostics,
  and conservative software-Z fallback for partially occluded sprites.
- Added an optional direct GS particle profile that reuses the software
  projection, size and palette colour, batches GS sprites, and retains the
  software result wherever the full particle rectangle is not depth-visible.
- Added an optional direct GS view-model profile that reuses captured alias
  triangles, draws the first-person weapon after the scene with an isolated
  depth clear, and retains software rendering for menus and underwater warp.
- Added an optional direct GS turbulent-surface profile that regenerates
  Quake's original animated 64x64 water/lava tile each frame, uploads it
  through aligned PSMT8 staging, and submits conservative BSP triangle fans.

### Fixed

- Restored alias entities to a single software owner in the validated
  exclusive profile. Per-frame GS/software ownership changes caused complete
  models and body parts to flicker even after clipping fallbacks were made
  conservative; direct alias capture remains available only as an experiment.
  A masked entity overlay prevents the later GS world pass from overwriting
  these software-owned models.
- Kept every alias model entering Quake's general clipping path wholly
  software-owned. This prevents close enemies from splitting between clipped
  software triangles and unclipped GS triangles, which caused detached body
  parts and flicker at the near plane and viewport edges.
- Treated a failed sparse software-Z visibility sample for an alias triangle
  as ambiguous ownership requiring software fallback, rather than permission
  to discard it. This prevents limbs and whole models from intermittently
  disappearing when their own earlier triangles cover the sampled points.
- Made direct alias ownership transactional: partially captured fast-path
  models now discard their queued GS prefix before the complete software
  fallback is drawn, while clipped models retain per-triangle ownership.
- Kept the validated software-owned first-person weapon out of the exclusive
  alias queue, removing unused duplicate capture and making `VM 0` explicit.
- Returned the validated hybrid profile to a single owner for the first-person
  weapon: its complete software-rendered delta layer is composited after the
  GS world, while the incomplete direct-viewmodel path remains opt-in only.
  This avoids cross-renderer near-plane, edge-coverage, depth, and lighting
  seams seen on the shotgun, nailgun, and rocket-launcher firing frames.
- Kept first-person weapon skins fully opaque instead of treating palette
  index 255 as transparent. Normalized the software view model's intentional
  triple inverse-depth bias before GS submission and remapped the shared Z16
  range to Quake's five-unit alias near plane, preserving self-occlusion on
  the double shotgun and muzzle-close rocket model.
- Normalized direct sprite coordinates against the power-of-two dimensions
  encoded in GS `TEX0`, preventing non-power-of-two explosion frames from
  sampling padded texture memory during rocket impacts.
- Latched Quake's underwater full-screen warp state to the completed frame,
  disabled all direct GS scene passes for that presentation, retained software
  alias models, and skipped the incompatible view-model overlay capture. This
  prevents unwarped geometry from appearing over the distorted software frame.
- Explicitly clear all direct GS queues after underwater composition and block
  their world, alias, sprite, particle, and view-model capture while warped,
  preventing geometry from the last dry frame from persisting underwater.
- Reset inherited GS alpha/depth state before drawing the opaque indexed
  software framebuffer, preventing stale direct geometry from showing through
  underwater pixels that previously failed the retained depth test.
- Kept the experimental direct turbulent-surface profile disabled in the
  validated build after large water polygons proved that visible-area
  heuristics cannot replace span-accurate clipping against occluders.
- Reconstructed software sky rays from the active viewport centre and its
  independent projection scales, avoiding pitch-dependent movement caused by
  the PS2 framebuffer, status-bar area, and aspect correction.
- Prevented direct GS world, alias-model, and view-model passes from drawing
  over the fully composed software menu or console frame.
- Restored software alias models beneath menu and console overlays when direct
  GS scene submission is paused.

### Changed

- Documented renderer ownership per scene class and made exclusive migration
  builds reject direct view-model ownership until GS near-plane clipping is
  implemented.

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
  geometry and texture are not submitted directly in the validated profile.
  The opt-in direct path lacks GS-side near-plane clipping and must not be
  combined with a software underlay as a final rendering strategy.
- Dynamic lightmaps are available only in the opt-in experimental GS profile;
  the renderer still relies on software passes for unsupported scene classes.
- On real PS2 hardware, the direct PSMT8 world batch can intermittently show
  magenta/fuchsia rectangular texture fragments even though the same builds
  appear stable in PCSX2. The artifacts remain when alias-direct and GS
  lightmaps are disabled, when the base-texture cache is reduced from 24 to 8
  slots, and when non-power-of-two textures are expanded to their TEX0 extent.
  The renderer therefore remains PCSX2-only for ongoing development until
  PSMT8 transfer/state behaviour is investigated further on retail hardware.
- The flat-colour alias-direct experiment is not feature-complete. An early
  hardware build drew the view model twice and used an incompatible inverse-Z
  scale with depth testing disabled, producing white edge dots and models
  visible through walls. The current experimental code excludes the view
  model, normalizes alias depth, uses the shared world Z-buffer, and rejects
  triangles hidden by Quake's complete software Z-buffer before submission.
  Gouraud lighting has been visually confirmed in PCSX2; PSMT8 alias skins and
  their perspective-correct coordinates are the next validation stage.
- The first textured-alias build normalized GS `ST` coordinates against the
  fixed 512x256 backing allocation instead of each skin's TEX0 extent and
  treated palette index 255 as opaque, causing displaced enemy skins and blue
  silhouettes around transparent alias models such as torches. Alias `ST/Q`
  now uses each skin's power-of-two extent, and a dedicated CLUT plus alpha
  test discards index 255 without changing the world-texture palette.
- Alias skins now use GS `UV` coordinates and affine interpolation, matching
  Quake's software MDL rasterizer instead of imposing perspective correction.
- Added region-clamp against each alias skin's real dimensions.
- Alias skins are copied from their potentially unaligned MDL payload into a
  64-byte-aligned staging buffer before PS2 GIF DMA upload.
- Removed stale unsupported PC-video and VR cvars from the local PS2 test
  configuration so startup no longer reports them as unknown commands.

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

- Reduced measured palette-conversion time by roughly 31вЂ“35 percent.
- Reduced measured Z-span time by roughly 66вЂ“80 percent.
- Reduced stable color-span time by roughly 9вЂ“16 percent with the 16-pixel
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

## A166W water restoration (pending visual validation)

Fixed R_GenTurbTile destination overflow (16384 bytes written into 4096), matched
128x128 GS texture storage and STQ, disabled duplicate legacy span capture, and
placed water before entity masks. See docs/A166W.md; A165F remains the measured
baseline. Host tile/span equivalence test and EE build/memory audit passed.

## A167S (experimental)

User rejected A166W due to portal stretching/disappearance and waterline geometry
leaks. Captured turbulent surfaces in the span-rendering path and replaced fast
polygon promotion with exact BSP span coverage for GS water. Queue/coordinate
host tests and EE audit passed; performance/visual validation pending.
