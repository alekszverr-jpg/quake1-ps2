# Roadmap

## Deferred work — gamepad settings (2026-12-12)

A310H already offers Crosshair (Off, Dot, Cross) and Diagnostics (Off, FPS,
Full). Keep both available from the gamepad and off by default.

- [ ] Reorganize Start → Options (proposed build A311M). Remove the console
  shortcut, group settings by category and offer Reset Defaults for each
  category and for all settings.
- [ ] Save and load settings on the PS2 memory card. Verify persistence after
  restarting and allow play with defaults when no card is available.
- [ ] Controls — separate horizontal and vertical look sensitivity, right-stick
  acceleration, vertical inversion, both dead zones, button remapping, auto-run
  and vibration.
- [ ] Video — FOV (70–110°), brightness, 4:3 and 16:9, nearest and bilinear
  filtering, underwater distortion strength and frame cap (30, 60 or uncapped).
- [ ] Interface — crosshair shape, size and color, HUD scale, inventory bar
  visibility, camera and viewmodel bob, FPS counter and full diagnostics.
- [ ] Audio — effects and music volume, stereo and mono output.
- [ ] Developer — group benchmarks and renderer comparisons in a submenu.

Reuse existing controls where available. Bilinear filtering and vibration
need engine support before their menu entries can be enabled.

## Renderer measurements

A278L (2026-12-08) PCSX2 640x224, camera XYZ 436.41 1541.91 46.03,
angles 0.00 59.18 0.00. All three runs measured 55.16 ms with 60/60 native
frames each. PREP 30.21 ms, SUBMIT 22.90 ms, ADMIT 8.38 ms. Lightmap build
2.75 ms and staging copy 0.30 ms. All 64260 staged requests matched the
previous frame at the same queue position, with zero dynamic requests.
This frozen view establishes recurrence, while reuse during movement and
under animated lighting still needs measurement. About 5.33 ms of admission
lies outside these two measured intervals, including diagnostic bookkeeping.
A277P used a different view, so the frame-time difference cannot quantify
instrumentation overhead. A bounded static cache can target build time;
its savings depend on lookup overhead, capacity and retained staging copies.

A277P (2026-12-08) PCSX2 640x224, camera XYZ 432.03 1553.41 46.03,
angles 0.00 60.32 0.00. Each of three runs measured 53.92 ms with 60/60 native
frames. PREP 29.33 ms, SUBMIT 22.62 ms, final GS WAIT 0.00 ms, OTHER 1.97 ms.
PREP split (ms): BSP walk 4.31, brush 0.94, clip 5.06, project 3.22,
capture remainder 7.91, admission 7.74, preparation remainder 0.15.
Projection is 6.0% of frame time and clipping plus projection is 15.4%.
Capture remainder includes surface setup and queueing. Admission includes
resource validation, lightmap staging, sky checks and residency checks.
Prioritize separating these two larger mixed scopes before selecting changes.

A276P (2026-12-08): PCSX2 640x224 world profile at XYZ 433.91 1545.41 46.03,
angles 0.00 59.55 0.00. Runs 54.15/54.16/54.16 ms, each 60/60 native.
PREP 29.39 ms, SUBMIT 22.83 ms, GS WAIT 0.00 ms, OTHER 1.93 ms.
PREP includes view setup, visibility/capture and native admission. SUBMIT
includes page preparation, packet construction and synchronous submissions.
GS WAIT measures the final FINISH wait after the marker submission, so earlier
GIF/GS backpressure can be charged elsewhere. Split PREP into world/brush
capture and admission before selecting a VU1 or static geometry experiment.

A275L (2026-12-08): fixed-camera 640x224 native world lightmap A/B in PCSX2.
Three pairs each measured 53.75 ms LM ON and 50.19 ms LM OFF. Delta 3.56 ms
(6.6% of LM ON), 360/360 native frames, 62820/0 lightmap draws. Camera
XYZ 428.03 1553.53 46.03, angles 0.00 62.87 0.00. LM OFF skips the lightmap
draw call and its transfers. Shared lightmap preflight, staging and page
planning still run. The next measurement should split world preparation from
GS command generation and submission, including the final GS completion wait.

A273P (2026-10-26): protect currently resident base keys needed by future
world groups; prefer consumed/unneeded fitting slots, preserve LRU fallback and
draw order. Exact draw pixels/order, refresh/DMA, water/benchmark and PS2 build
checks pass. Synthetic uploads1799->829. Device both views15FPS/66.9ms; demanding
H22 M8 A7, hall H12 M0 A0. No extra FPS gain; A272F stays accepted reference.
Moving visual checks pending.
See docs/A273P.md and quake-a273p-gameplay.elf.

A272F (2026-10-25): normal A270S; omit the identical second Refresh upload
after Touch miss. Changed-content hits still refresh. No persistent pixel cache.
Full state/pixel/DMA, water/benchmark and PS2 build checks pass. Device demanding
15FPS/66.8ms, RF SKIP5 (nearby A270S12FPS, visible sets differ); hall15FPS unchanged.
User reports no new visual issue (2026-10-26); A272F is the normal reference.
RF SKIP counts avoided repeats. See docs/A272F.md and quake-a272f-gameplay.elf.

A271R (2026-10-25): normal A270S exact NPOT column map and row-copy reuse.
1024-byte temporary table, no new VRAM/persistent pixels. Full pixel/upload,
water/benchmark and PS2 build checks pass. Device demand12FPS unchanged, hall
14.6FPS vs A270S15FPS with different visible sets; no extra gain established.
A270S remains the device-checked reference; user reports no visual issue.
See docs/A271R.md and quake-a271r-gameplay.elf.

A270S (2026-10-25): normal A265R with exact NPOT coordinate shifts instead
of pixel divisions. Full pixel/upload equality, water/benchmark and PS2 build
pass; EE disassembly confirms div->srav. Demand view12FPS/83.5ms vs nearby10FPS;
visible set differs339->358. Hall15FPS/66.9ms matches baseline, PAGE4/DRAW390;
moving texture/lighting/water checks pending.
See docs/A270S.md and quake-a270s-gameplay.elf.

A269D (2026-10-25): low-frequency per-group cache prep vs NPOT resampling;
hit/miss/refresh/evict and byte/upload counters. Per-face clocks disabled.
Exact2000-call payload/counter/partition tests and PS2 build pass; device pending.
See docs/A269D.md and quake-a269d-gameplay.elf.

A268D (2026-10-25): exclusive base/lightmap material, cache preparation, group
index scopes plus64-empty-scope overhead probe outside WORLD. Exact AD/timing/
DMA tests and PS2 build pass; demanding-view/hall device data pending.
See docs/A268D.md and quake-a268d-gameplay.elf.

A267D (2026-10-24): isolate direct world packet cache/send/wait and exclusive
geometry from A266D REST55.48ms. Exact AD/timing/DMA checks and PS2 build pass.
Device demanding view then hall pending. See docs/A267D.md.

A266D (2026-10-24): diagnostic A265R with current fast/resident page timing.
Pixel/counter and full GIF equivalence tests, active timing, PS2 build pass.
Device demanding-scene/hall measurements pending; normal A265R stays available.
See docs/A266D.md and quake-a266d-gameplay.elf.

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
Actual water/caller, recovery and presentation tests plus PS2 build pass. Device
fix pending; close-water Software frames can be slower.
Artifact: `quake-a259n-gameplay.elf`. Details:[docs/A259N.md](docs/A259N.md).

## A258C: joined world/texture DMA chains (2026-10-11)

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
Device diagnostic result pending; accepted baseline remains A241S.

## A253L: remove redundant lightmap residency uploads (2026-10-11)

A252T's OTHER classifier omitted the final lightmap stream: 390 of its 400 calls
were second lightmap uploads. A253L preserves preflight/stage replay and validates
the fixed draw destination, then skips unused residency transfers. Final paired
geometry and streaming uploads remain unchanged. Host checks reduce 390-face
lightmap transfers from 780 to 390 with identical streamed payloads; both PS2
builds pass. Normal and corrected nine-class audit ELFs are available. Device
performance/visual result pending; accepted baseline remains A241S.
Details: [docs/A253L.md](docs/A253L.md).

## A252T: texture upload/preparation audit (2026-10-11)

A251W live hall: 12 FPS / 83.6 ms, native F1R0/Q0, versus A250R 8.4 FPS.
A252T separates base/light/sky/other transfers and CPU preparation, retains
completed-segment data across overlay/reset and exposes all 106 diagnostic rows.
PS2 build and transfer/cache/sky/geometry/recovery/presentation checks pass.
Device diagnostic result pending. A241S remains accepted gameplay baseline.
Details: docs/A252T.md; artifact quake-a252t-gameplay.elf.

## Current native baseline � A241S (2026-10-05)

User gameplay check passed without reported problems. PCSX2 demo1: 27.46 FPS,
DIRECT 2901 / EARLY 0 / LATE 0, all first-failure counters zero. Accepted native
baseline: `quake-a241s-gameplay.elf`; benchmark: `quake-a241s-benchmark.elf`.
A242P: 27.47 FPS, TOTAL 36.415 ms; GS submit/wait 13.860 ms, World/PVS capture
8.907 ms, residual 6.255 ms. All 2901 frames native with no retries. A243G: World 10.435 / GS parent total 14.711 ms; SYNC is heavily perturbed by
profiling (23.04 FPS vs PASSES 26.81). All frames direct. Next target World CPU
texture grouping/GIF packet preparation; keep synchronization and lighting intact.
See [A243G](docs/A243G.md). See [A242P](docs/A242P.md).
A244G implements ordered draw-time texture grouping; builds and equivalence
checks pass. PCSX2: 27.51 FPS versus A242P 27.47 (+0.15%), total 36.360 ms,
GS 13.804 ms; all frames direct. No substantial speedup established. Next
investigate World packet preparation/material setup/submission. A244G gameplay
and real PS2 checks pending. See [A244G](docs/A244G.md).
A245R now reuses exact geometry within base/lightmap pairs; trace equivalence
and both builds pass. PCSX2: 27.64 FPS (+0.62% versus A242P), total 36.197 ms,
GS 13.642 ms; all frames direct. Small improvement; next investigate packet
preparation/submission and material/texture transfers. Gameplay check pending.
Derived directly from A241S/A242P, without A244G grouping; baseline unchanged. See [A245R](docs/A245R.md).
A246P constructs world AD commands directly in final pair packets, removing
scratch-to-pair copies. Trace/capacity/recovery checks and both builds pass.
PCSX2: 28.20 FPS (+2.03% versus A245R, +2.66% versus A242P), total 35.479 ms,
GS 12.916 ms; all frames direct. Gameplay check pending. Next target redundant
material preparation or packet sends, preserving barriers and lighting order. See [A246P](docs/A246P.md).
Start hall screenshot differs sharply from demo1: ~8.1 FPS and heavy CPU
scan/surface work with F0R3. A247H live audit records rejection before recovery
clears evidence; build/tests pass. Hall: PATH 3 / GATE 0 / FIRST SKY / MASK 2;
late Software recovery is confirmed. Sky is rejected before frustum testing.
Next check unsupported-face visibility first, preserving visible/uncertain-sky
fallback; support native sky if actual visible faces remain blockers. See [A247H](docs/A247H.md).
A248C implements conservative four-plane culling before unsupported sky/background
forcing. Actual clipping/capture and recovery tests plus PS2 build pass. Visible
or uncertain faces retain Software; the native near plane is not an absence
proof. Repeat the same hall view and record FPS/PATH/FIRST/SKIP. If visible sky
still blocks native drawing, native sky support remains the next target.
PCSX2 hall: ~7.9 FPS, PATH 3 / FIRST SKY, SKIP 12 / DROP 9.
Remaining sky still forces recovery; no substantial speedup. Next target
native sky with correct world depth/occlusion. See [A248C](docs/A248C.md).
A249S adds bounded native animated sky polygons with actual BSP depth and
existing sky-layer generation. Close/invalid/resource/capacity cases still fall
back atomically. Production capture/ray/tile/packet and recovery tests plus PS2
build pass. Repeat the hall and inspect open sky, turns, brush/entity occlusion
and SKY triangle counts. Device FPS and visuals pending; accepted A241S remains.
See [A249S](docs/A249S.md).
A249S hall now captures SKY 307 without force/drop, but still falls back at
ordinary resource preflight: PATH 3 / F0R5 / FIRST NONE, ~8.5 FPS. Native sky
visuals are not yet validated. A250R retains resource subreason/dimensions and
stage counters through recovery; rendering unchanged, build/tests pass. Capture
the new RES row to choose a resource fix. See [A250R](docs/A250R.md).
A250R hall identifies BASE/ATLAS 288x64: this non-atlas native path rejects
width above the 256-slot limit (NPOT upload would need 512). Next target bounded
wide-slot support, matching allocation, resampler, upload stride and TEX0 state.
Do not remove only the size guard. Stage-full is not the observed failure.
A251W implements one reserved 512x128 lane replacing a 256x256 slot with the
same 64 KiB VRAM footprint. Preflight, lane-aware LRU, resampling, upload pitch,
TEX0 and brush clamp bounds agree. Actual production-path checks and build pass.
Repeat the hall: record FPS/PATH/FIRST/RES and inspect wide textures, open sky,
platforms and turns. Device benefit/visuals pending; accepted A241S unchanged.
See [A251W](docs/A251W.md).
Preserve complete Software recovery and older ELFs.
Real-PS2 validation of A241S remains pending. See [A241S](docs/A241S.md).


A211U centres direct GS MDL skin UV samples to address blue muzzle-edge pixels. The user confirmed A209C magenta world strips disappear in the tested scene at PCSX2 Native; A211U therefore retains A209C world geometry without A210V zero-span retention. Build/packet checks pass; weapon visuals and real PS2 remain pending. [Details](docs/A211U.md).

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
- [x] Validate viewport-correct sky movement when camera pitch changes.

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
- [x] Replace the diagnostic world selection heuristics with original-polygon
  GS scissoring, a complete 800-surface queue, and explicit
  candidate/reject/drop diagnostics.
- [x] Trial exclusive GS colour ownership for accepted ordinary BSP surfaces,
  then suspend it in A37Z after mixed-depth overdraw remained possible.
- [x] Retain complete software BSP colour while using accepted world polygons
  as a colour-masked GS depth bridge for direct scene classes.
- [x] Define atomic layer ownership: GS BSP colour may be enabled only when
  every required surface is accepted before submission; otherwise the whole
  layer remains Software for that frame.
- [x] Add the A38B diagnostic ordinary-BSP frame builder and separate complete
  builder acceptance (`WB`, `F`, `R`) from the conservative A37Z depth subset
  (`Z`).
- [x] Split A39D builder rejection diagnostics into invalid input (`G`),
  near-plane (`N`), signed coordinate range (`O`), UV range (`U`), and queue
  capacity (`D`) before changing any clipping behaviour.
- [x] Add A40N near-plane clipping to the diagnostic ordinary-BSP builder,
  including interpolated base/lightmap coordinates, while keeping generated
  vertices out of the validated A37Z depth bridge.
- [x] Add A41F clipping against Quake's four original frustum planes to the
  diagnostic ordinary-BSP builder, while keeping all generated vertices out
  of the validated A37Z depth bridge.
- [x] Add the A42P resource manifest and validate base-texture/lightmap
  streamability plus GS cache allocation before marking an atomic BSP frame
  ready, without enabling GS colour.
- [x] Add A43Q resource-preflight reason and dimension diagnostics while
  preserving the A37Z visible renderer and atomic Software fallback.
- [x] Accept ambient-only BSP surfaces in A44A without weakening atomic
  resource validation or enabling GS colour.
- [x] Add the A45M dry-run resource schedule for the complete ordinary-BSP
  layer, reporting predicted base-texture uploads, lightmap uploads, and
  lightmap transfer size without touching GS VRAM or final colour.
- [x] Materialize the complete A46S lightmap stream in a bounded EE staging
  pool before rendering, with atomic `Q6` fallback on capacity exhaustion.
- [x] Dry-replay the complete A47R staged lightmap sequence, reject pointer or
  extent mismatches as `Q7`, and make staged data the future upload source
  without submitting GS BSP colour.
- [x] Preflight texture and lightmap residency for the complete ordinary-BSP
  builder in A48U: validate already touched base textures and execute staged
  lightmap uploads without changing final colour.
- [x] Add the A49C opt-in whole-layer Software/GS comparison profile, gated by
  successful frame preflight/residency and falling back atomically before the
  first GS colour primitive.
- [x] Audit the completed GS BSP colour pass in A50V with previous-frame
  submitted/expected base-surface and lightmap counters.
- [x] Separate A51V current-frame and published lightmap counters so `GL`
  measures one completed GS pass without feeding its prior value forward.
- [x] Promote the unchanged, fully audited ordinary-BSP base/lightmap path to
  the explicit A52P `--gs-world-color` profile after `185/185`, `57/57`, and
  `29/29` PCSX2 submission checks passed with `GC1`, `F1R0`, and `Q0`.
- [x] Reconfirm the promoted A52P baseline in PCSX2 with complete `182/182`,
  `89/89`, and `29/29` base/lightmap pairs and no world-colour regression.
- [x] Validate corrected A54D brush-model inventory
  (`BM Evisible/total Ssurfaces SW`) in fixed closed-door and platform scenes:
  the captures reported `E4/8 S6 SW` and `E2/8 S3 SW` respectively.
- [x] Validate A55C capture-only brush preflight for the ordinary world, closed
  door, and nearby platform in PCSX2: every brush candidate was ready, no
  surface was rejected, and the fixed-scene captures remained stable.
- [ ] Validate A56C with the closed door and nearby platform, then while either
  brush moves. Require `CMP`, complete `Cready/candidate`, `R0`, `GC1`, and
  submitted/expected base and lightmap counts to match. Any brush rejection or
  preflight/residency failure must leave the complete GS compare colour layer
  disabled over the Software underlay.
- [x] Test the A57N NPOT-resample hypothesis. The same displacement remained,
  and the affected E1M1 secret-door texture was confirmed as power-of-two
  `32x32`; NPOT upload is therefore not the cause of this scene.
- [x] Validate A58G at the same secret door. The fully visible brush scene kept
  `C6/6 R0`, `GC1:27/27`, `GL27/27`, and `F1`. The partly visible secret door
  produced `C1/3 R2`, atomically disabled the complete compare layer with
  `GC0:0/0`, `GL0/0`, and `F0`, and left a clean Software image with one
  correctly placed red diamond.
- [x] Test A59S span-clipped brush submission at the same secret door.
  Partially visible candidates are represented by their final Software spans,
  with base STQ, lightmap STQ, and Q reconstructed from the projected planar
  polygon. Require `X2/nonzero`, complete `C3/3 R0`, `GC1`, and `F1`, while the
  image keeps the single correctly placed diamond. Any invalid span, degenerate
  interpolation plane, or global 3000-fragment overflow must retain A58's
  atomic Software fallback. PCSX2 reported `X2/129`, complete `C3/3 R0`,
  `GC1`, and `F1`, but the duplicate diamond remained. Exact coverage alone is
  insufficient; the partial surface's reconstructed base-texture phase is the
  remaining fault.
- [x] Validate A60Q at the same secret door. Keep A59's exact span geometry but
  derive base S*Q, T*Q, and Q from the selected Software miplevel,
  `D_CalcGradients`, fixed-point adjustments, and texture minima. Require
  `X2/nonzero`, `C3/3 R0`, `GC1`, `F1`, and one correctly placed diamond.
  PCSX2 reported `X2/119`, `C3/3 R0`, and `GC1`, but the duplicate diamond
  remained. A second view reported `X0/0`, `C6/6 R0`, and `GC1` while large
  incorrect/black regions remained on the brush geometry. The shared defect is
  therefore in complete-polygon brush submission, not only in span coverage or
  reconstructed base STQ for the two partial surfaces.
- [x] Validate A61A with the same secret door and fully visible platform/room.
  Route every visible brush surface through its exact final Software spans and
  exact Software-gradient base STQ. Expect `X3/nonzero` at the three-surface
  door view and `X6/nonzero` in the six-surface view, with `R0`, `GC1`, `F1`,
  one correctly placed diamond, and no black brush polygons. Record the FPS
  impact of fragmenting all brush faces. Any invalid span or capacity failure
  must still disable the complete combined GS colour layer atomically. PCSX2
  exercised all candidates (`X3/155` and `X6/293`) with `C3/3` or `C6/6`,
  `R0`, and `GC1`, but both the duplicate diamond and black/right-side brush
  corruption remained. Whole-polygon coverage is therefore excluded.
- [x] Run A62B in those same two views. It keeps ordinary BSP base+lightmap and
  all A61 brush base span fragments, but intentionally omits only GS brush
  lightmaps. `GC1` remained complete while `GL` reported only ordinary BSP
  lightmaps, but the bright unlightmapped brush faces retained the shifted
  button/base texture and right-side corruption. The fault is in base sampling.
- [x] Test A63U in the same two A62B views. Keep exact Software spans and the
  base-only isolation, but submit brush base coordinates through affine GS
  `UV`, mirroring the earlier alias-skin displacement fix, instead of
  perspective `STQ`. Require unchanged `R0`, `GC1`, `F1`, and compare texture
  alignment directly; intentionally missing brush lightmaps still make these
  surfaces brighter than the final target. PCSX2 froze during the comparison
  with `GC0/F0` visible on the last completed overlay, so dynamic `FST/UV`
  switching is rejected for this shared world batch.
- [x] Test A64A in the same views. Retain the stable STQ packet/register path,
  but set texture `Q=1` for affine brush base interpolation and carry the real
  inverse depth separately into XYZ. Require normal frame progression plus
  `R0`, `GC1`, and `F1` before judging texture alignment. PCSX2 remained
  stable, but the displaced two-part diamond was unchanged, excluding
  perspective versus affine interpolation as the cause.
- [x] Test A65C in the same view. Upload each brush face's mip-selected,
  correctly phased, already lightmapped Quake `surface cache` as its unique GS
  texture, and address it in surface-local coordinates over the exact spans.
  Expect normal lighting without a separate brush `GL` pass, stable execution,
  and a single aligned diamond. Any cache dimension/residency failure must keep
  the complete GS colour layer off. PCSX2 showed one correctly aligned diamond,
  proving the surface-local cache phase, but it stopped animating because its
  pixels changed behind a stable cache pointer. NPOT surface-cache dimensions
  were interpreted against the larger power-of-two TEX0 extent, severely
  stretching the large door and exposing uninitialised black texels.
- [x] Validate A66R at the diamond and large door. Refresh resident brush cache
  payloads even when their pointer key is unchanged, and nearest-resample NPOT
  cache rectangles to their exact TEX0 extent. Require the aligned diamond to
  animate, the door to remain intact, normal lighting, stable execution, and
  complete `R0`, `GC1`, `F1` atomic accounting. The diamond aligned and
  animated again and the large door recovered, but lighting jumped and dark
  rectangular substitutions appeared. A recyclable `surfcache_t` allocation
  was incorrectly being used as the persistent GS texture identity.
- [x] Validate A67K while moving through the same room. Key each brush payload
  by the stable address of its `msurface_t::cachespots[mip]` field rather than
  the recyclable cache allocation. Require stable lighting, no dark texture
  substitutions, continuing button animation, intact doors, and `R0/GC1/F1`.
  The dark rectangles remained with a complete `GC1:45/45`, `R0` frame and
  appeared across static world geometry; they are not caused solely by brush
  cache-key aliasing.
- [x] Run A68B in the same dark-block scene. Keep GS world base colour and the
  corrected brush surface-cache path, but intentionally omit the complete
  separate world lightmap draw. Expect a brighter world and `GL0/expected`.
  Disappearing blocks implicate world lightmap cache/upload; persistent blocks
  implicate world base texture coordinates or payloads. PCSX2 showed a complete
  bright world with no dark blocks, isolating the defect to the GS lightmap
  layer. It also made a small, consistent ordinary-world base texture phase
  difference easier to see; that remains a separate follow-up.
- [x] Validate A69Q in the same room with world lightmaps restored. Qword-align
  every staged RGBA lightmap before its GIF DMA `REF`, and make dry replay use
  the identical padded layout. Require stable lighting, no dark rectangles,
  complete `GC1`, `GL expected/expected`, `R0`, and `F1` while moving. The
  large dark corruption became significantly better, confirming the alignment
  defect, but isolated bright surface-sized blocks remained.
- [x] Validate A70S in the same view. Keep A69's aligned atomic staging and
  residency proof, but bypass final-draw lightmap LRU hits by uploading each
  exact staged payload into one fixed slot immediately before its surface.
  Disappearing bright blocks implicate final cache reuse; persistent blocks
  move the next investigation to lightmap STQ or blend/depth coverage. The
  blocks remained unchanged with complete accounting, excluding LRU reuse.
- [x] Validate A71L while moving through the same dark room. Restore A69's
  efficient aligned lightmap cache and linearly filter only the low-resolution
  lightmap; retain nearest sampling for indexed base textures. The bright
  16-unit blocks should blend smoothly like Software lighting while
  `GC1/GL/R0/F1` remains complete. PCSX2 softened the regions but did not
  remove them, confirming that the approximate GS overlay still differs from
  Software's palette-lighted surface result.
- [x] Validate A72C in the same room, at the shifted world texture seams, and
  at the door/button. Ordinary BSP and brush faces now use their exact staged
  Software surface-cache pixels, including mip, texture phase, lightstyle and
  dynamic lighting; the separate GS lightmap draw is disabled. Require no
  bright/dark blocks, corrected world texture phase, working animation, intact
  doors, and complete atomic `GC1`, `R0`, `F1` accounting (`GL0/expected` is
  intentional for this comparison). PCSX2 confirmed that both lighting blocks
  and world texture displacement disappeared, but synchronous per-face capture,
  residency and draw uploads reduced performance to roughly 5 FPS.
- [x] Validate A73D in the same scene. Retain the exact A72 staged pixels and
  rendering, but make capture and residency validation EE-only so each surface
  reaches GS exactly once at final draw. Require unchanged correct image and a
  substantial recovery from A72's ~202 ms frame time; further optimization can
  then batch the remaining final transfers. PCSX2 preserved the corrected
  image, but 48-97 final per-surface transfers still produced only 7.5-10 FPS
  and 100-133 ms frames.
- [x] Validate A74A in the same three performance locations. Pack all exact
  surface-cache rectangles into one guarded 1024x1024 PSMT8 frame atlas and
  perform one final GIF upload/bind. Require the A72/A73 image to remain exact,
  `GC1`, `R0`, `F1` and complete `WB` accounting, and a material reduction in
  GS/frame time. Any atlas overflow must reject the complete compare layer and
  leave Software visible. PCSX2 improved complete 81- and 59-surface frames to
  77 and 67 ms, but traversal-order shelf packing overflowed at 92 candidates
  (`WB91/92`, `D1`, `F0R3`) and correctly retained Software.
- [x] Validate A75P in the 92-surface overflow view and the two successful A74
  views. Preserve A74's single upload, but stage all exact rectangles first and
  shelf-pack them tallest-first during atomic preflight. Require `WB92/92`,
  `GC1`, `F1R0`, no visual regression, and no loss of the A74 speedup. The dense
  view reached `WB94/94` and `GC1`; another view exposed a separate segmented
  `D_DrawSurfaces` reset as `F0R4`, addressed by A76C.
- [x] Validate A76C as the first Software-retirement step toward the 60 FPS
  target. Keep edge scanning, exact surface-cache generation and Software Z,
  but copy accepted colour spans into a bounded replay list instead of writing
  them immediately. Finalize the complete atomic GS frame at the end of
  `R_ScanEdges`; discard deferred colour on success or replay it before leaving
  the scanner on any reject, atlas/preflight failure, or replay-pool overflow.
  `GC1` scenes reduced `COL` to 0.0-4.9 ms and preserved complete batch
  accounting across span-pool flushes. Working sound remains a separate
  release requirement after frame time approaches 16.7 ms.
- [ ] Validate A77N near-plane colour guard. Reproduce the close-wall view that
  became a full brown canvas in A76C; it must report atomic GS rejection and
  show the exact Software result. Confirm ordinary views still report `GC1`,
  complete `WB`, and A76C-level `COL`. Replace the guard only after ordinary
  world polygons gain matching near-plane clipping.
- [ ] Validate A78R Software replay correction in both the reported distant
  brown-canvas position and the original close-wall position. Both must retain
  the A77 atomic fallback diagnostics while matching the normal Software image;
  ordinary `GC1` frames must remain unchanged.
- [ ] Validate A79O ordered early abort in the `N3` scene from A78R. The first
  unsupported opaque surface must flush earlier deferred spans before drawing
  itself, with all later surfaces staying Software-owned for that frame.
- [ ] Validate A80P pre-segment near guard in both partial-canvas screenshots.
  A near segment must enter Software before deferring its first colour span;
  distant scenes must retain A76's successful `GC1` and low `COL` path.
- [x] Run the A81S no-defer control at the two fixed canvas positions. Ignore
  performance for this build: disappearance isolates deferred colour; an
  unchanged canvas excludes the entire A76-A80 replay path.
- [ ] Validate A82I immutable replay sources at the two A80 canvas positions,
  then verify a distant complete frame still reaches `GC1` with A76-level
  `COL`. Treat A81S as a validated diagnostic control, not a performance build.
- [ ] Boot and validate A83M, the 1 MiB bounded form of A82I. Confirm it reaches
  the game instead of PS2 Browser, then record whether its pool is sufficient
  for complete `GC1` frames and whether both fallback canvas scenes are fixed.
- [ ] Boot A84L and verify its ELF `LOAD` end remains below `0x800000`. If it
  starts, measure whether the 512 KiB immutable pool completes representative
  `GC1` frames before testing the two canvas fallback scenes.
- [ ] Boot A85H after compensating the fixed 24 MiB Quake heap for the 512 KiB
  immutable replay BSS pool. This tests the complete 32 MiB EE memory budget,
  rather than only the ELF load-segment endpoint.
- [ ] Validate A86R scratch-raster fallback at both A85H brown-canvas scenes.
  Treat its retained Software colour cost as a correctness bridge before
  removing that work from complete `GC1` frames.
- [ ] Validate A87O at the two canvas scenes and confirm `GC0` fallback matches
  the original Software surface order around sky/background/turbulent draws.
- [ ] Validate A88S at both canvas scenes. On `GC0`, confirm the uploaded
  Software framebuffer remains untouched by every direct GS scene pass.
- [ ] Validate A89D at both former `GC1` canvas scenes. Confirm the unsafe
  `WB`/`Z` mismatch selects `GC0` and produces a clean Software frame.
- [x] Validate A90C at both canvas scenes. Confirm immediate Software colour
  removes the artifacts while frame-lifetime GS candidate accounting remains
  active independently of the removed defer path.
- [x] Validate A91W at both former canvas scenes. Exact edge spans should let
  occluded ordinary BSP faces pass the strict coverage audit and produce
  `GC1`; capacity or unsupported geometry must remain a clean `GC0` fallback.
- [ ] Validate A92O after its first warm-up frame. `COL` should fall sharply
  while `GC1` and matched `WB/Z` remain stable; deliberately approach a near
  plane and confirm a failed ownership frame freezes for at most one refresh
  before a complete Software recovery.
- [ ] Validate A93P in the two opaque test scenes after one warm-up frame.
  Confirm `SCN` approaches zero, `GC1` remains complete, texture alignment is
  unchanged, and special sky/turbulent or near-plane views recover through a
  held frame rather than displaying missing geometry.
- [x] Validate A94E alias ownership on direct frames: weapon and enemies must
  remain stable at viewport/near-plane boundaries, `AL`/`VMO` must become
  nonzero when models are visible, and fallback frames must remain Software.
  The later A135G shared-depth path supersedes the original sparse bridge:
  direct enemies remain visible, close models remain complete, and enemies
  behind walls or doors no longer leak through GS colour.
- [x] Close the remaining GS BSP coverage seams with A138U. Nearest-subpixel
  rounding in A137R was insufficient; retaining Quake's exact visible-span
  colour beneath GS polygons removes the T-junction gaps without regressing
  enemy occlusion or first-person weapon rendering. The full underlay cost is
  now an optimisation target rather than a correctness blocker.
- [ ] After brush cache stability, capture any displaced texture on ordinary
  static BSP geometry separately; A65-A67 intentionally change brush models
  only and do not modify the established world base+lightmap STQ path.
- [x] Reapply the software-composed HUD as a final GS overlay after direct 3D.
- [x] Share fallback BSP depth with GS before re-enabling ownership of
  boundary-crossing/scissored world polygons.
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
- [x] Capture projected alias-model triangles with the software renderer's
  backface and seam rules as a non-rendering GS migration probe.
- [x] Validate direct flat-colour alias geometry with view-model exclusion and
  occlusion against Quake's complete software Z-buffer.
- [x] Validate Gouraud alias lighting on direct GS geometry.
- [x] Validate aligned PSMT8 alias-skin upload, affine texture coordinates,
  region clamping, and alias depth writes in PCSX2.
- [x] Validate direct PSMT8 sprite rendering with conservative software-Z
  visibility fallback in PCSX2.
- [x] Validate direct solid-colour GS particles with full-rectangle
  software-Z fallback in PCSX2.
- [x] Add an explicit exclusive-ownership profile so accepted GS sprites and
  particles no longer retain duplicate software copies.
- [x] Extend exclusive ownership to alias entities with per-triangle capture
  results and transactional whole-model rollback on queue failure.
- [x] Keep alias models intersecting the near plane or viewport boundaries
  wholly software-owned until equivalent GS polygon clipping is available.
- [x] Restore all alias entities to stable software ownership in the validated
  exclusive profile after frame-dependent GS ownership produced flicker.
- [x] Composite the software entity pass as a masked indexed overlay after the
  direct world so GS surfaces cannot overwrite software-owned visible models.
- [x] Validate direct PSMT8 first-person weapon rendering with isolated
  self-depth and software fallback for menus and underwater warp.
- [ ] Replace the failed visible-area heuristic for direct turbulent surfaces
  with span-accurate clipping or tessellation before enabling the profile:
  large water polygons can otherwise cover their occluders and flicker.
- [x] Add an L3 renderer-test shortcut for god mode, all base-game weapons,
  and full ammunition.
- [ ] Port sky, turbulent water, alias models, sprites, particles, and the
  view model, retaining the software path until feature parity is reached.
- [ ] Remove the GS world batch's dependency on software span rendering and
  make BSP geometry exclusively GS-owned. First validate A29Q with queued
  equal to candidates minus rejected and capacity drops equal to zero.
- [x] Validate A142G in PCSX2: complete ordinary BSP polygons participate in
  the atomic GS depth layer, GS presentation remains stable, moving floor and
  wall seams disappear, weapons and enemies remain visible, and enemies stay
  correctly occluded.
- [x] Validate A143Z as the first native-depth retirement step. Require `GC1`,
  `F1R0`, intact weapons/enemies, and no enemy leakage through ordinary walls
  or moving doors. This profile retains the Software Z calculation but skips
  its GS upload, so any change isolates the GS-rendered BSP depth layer. PCSX2
  testing found no geometry, model, or occlusion regressions.
- [ ] Validate A144S with enemies visible, behind ordinary BSP, and behind a
  moving door. Require the A143Z image and occlusion result, while `SCN`, `SUR`,
  and CPU frame time should fall because supported GS frames no longer execute
  the unused Software span/Z pass. Water, portals, menus, warp, and rejected
  atomic frames must still recover through Software.
- [x] Reject A144S as a standalone native-depth result. It reached `SCN 0.0`
  and stable `GC1`, but small enemy fragments leaked through both static BSP
  and doors once Software-Z triangle pre-culling was absent.
- [ ] Validate A145Z in the same wall and door positions. It preserves A144S's
  zero Software scan pass while moving the complete GS world, brush, and alias
  depth comparison to Z32. Require no leaked model fragments, no missing
  visible models, stable `GC1/F1R0`, and no return of BSP seams.
- [x] Reject A145Z as a precision-only fix: Z32 retained the distant alias
  leaks, and their visibility changed with camera angle.
- [ ] Validate A146P from the same distant wall/door positions while rotating
  the camera slowly. Require stable occlusion at every angle, `SCN 0.0`,
  `GC1/F1R0`, intact visible enemies, and no return of floor or wall seams.
- [x] Reject A146P: it retained enemy leakage and made hidden map surfaces
  visible through foreground BSP geometry.
- [ ] Validate A147S at the same distant wall/door positions while rotating
  the camera. Require stable enemy occlusion, intact visible enemies,
  `SCN 0.0`, `GC1/F1R0`, and the seam-free A145Z map geometry.
- [x] Reject A147S: distant enemy leakage remained and subpixel alias geometry
  occasionally produced long model-derived screen artifacts.
- [ ] Validate A148O as the exact-occlusion checkpoint. Require no enemy pixels
  through walls or doors at any distance/angle, no long alias artifacts,
  intact weapon/enemies, and seam-free GS world colour. `SCN` is expected to
  be nonzero because this build deliberately restores the CPU Z authority.
- [x] Validate A148O enemy occlusion: enemies no longer leak through the map.
  Reject its mixed viewmodel ownership because the weapon can split visually.
- [ ] Validate A149W with several weapons and animations. Require one complete
  weapon image, exact enemy occlusion, no model-derived strips, and seam-free
  GS world colour. Nonzero `SCN` remains expected.
- [ ] Validate A150N at camera-close walls and floors. Require the former
  `N9/F0R2` case to become `N0/F1R0`, with frequent GS presentation, intact
  weapon/enemy overlays, and no return of moving floor or wall seams.
- [x] Reject A150N: it reached `N0/F1R0` and stable GS presentation, but the
  near-span fallback restored a visible floor seam.
- [ ] Validate A151U in the same corridor. Require `F1R0`, no floor/wall seams
  while moving, intact weapon rendering, and exact enemy occlusion.
- [x] Validate A151U: the Software underlay closed the A150N floor seam while
  retaining stable GS presentation, weapon rendering, and enemy occlusion.
- [x] Validate A152M with enemies both visible and behind doors/walls. Direct
  GS alias statistics returned, with no enemy leakage or disappearance,
  intact weapon rendering, seam-free world colour, and stable presentation.
- [x] Reject A153V: direct GS viewmodel triangles produced visibly split or
  malformed geometry on several weapons.
- [x] Reject A154V: exact weapon masking did not correct internal deformation
  in PCSX2 or on real PS2.
- [x] User confirmed that A155C fixes the weapon models. The confirmation
  does not specify the tested platform or individual weapons/animations.
- [x] Qualify that result: subsequent A155C screenshots show the axe cropped
  at rest and during attacks at the fixed weapon-mask rectangle boundaries.
- [ ] Validate A156F full-frame weapon capture: complete axe at rest and
  throughout attacks, no tile boundaries or stale weapon pixels, and no
  regression on other weapons. Compare frame timings and both platforms.
- [x] Reject A156F at startup: return to PS2 Browser reported; ELF memory
  accounting confirms the enlarged BSS plus unchanged arena exceeds EE RAM.
- [x] Validate A157M startup and full-frame axe capture: the user reported
  normal operation after the requested boot and idle/attacking axe checks.
- [ ] Record A157M platform coverage, broader weapon checks and long-session
  stability with the reduced arena. These were not specified in the report.
- [x] User accepted A158G visually after the requested weapon checks.
  The WG reading, individual cases and platform coverage were not specified.
- [ ] Record explicit A158G `WG1`, both-platform coverage and menu/console/
  underwater fallback checks separately from the successful overall report.
- [x] Replace unconditional Software weapon
  rasterization with complete GS preflight and whole-model Software fallback.
  Preserve A158G as the comparison while validating removal of CPU rasterization.
- [x] User confirmed normal A159P operation and an approximate 1 FPS gain.
  Use A159P as the next weapon baseline; retain A158G for comparison.
- [x] User found no A160B weapon artifacts. Screenshot confirms active GS
  without Software rasterization (`WG1 WS0`) and `VM30 WP2` batched submission.
- [x] Build A163L local raster parameters; 4096 equivalence cases pass and EE
  disassembly confirms fewer global parameter loads inside the pixel loop.
- [x] Prepare automatic A162S/A163L demo1 benchmark builds with warmup,
  three timed runs and persistent results; host lifecycle checks pass.
- [x] Add A183U uncapped timedemo with an explicit GS FINISH barrier, following
  the Quake II benchmark policy; host tests and EE build pass.
- [x] Validate A183U throughput and cache-detail counters in PCSX2: 15.20 FPS,
  969 frames per pass; lit cache generation costs 7.096 of 7.289 ms/frame.
- [x] Build A184L local palette/interpolation/stride cache drawers; 4096
  byte/state equivalence cases and benchmark layout tests pass.
- [x] Measure A184L in PCSX2: 15.40 FPS; cache pixel generation 6.215 ms,
  versus A183U's 15.20 FPS and 7.096 ms.
- [x] Build A185U four-way local pixel-loop unrolling; both local variants
  pass 4096 equivalence cases each, benchmark tests and EE memory audit.
- [x] Measure A185U in PCSX2 with No VSync: 15.72 FPS; cache generation
  4.921 ms/frame versus A184L's 15.40 FPS and 6.215 ms.
- [x] Build A186F full-frame summary with A185U rendering and No VSync.
- [x] Measure A186F: 15.75 FPS; Scan + surfaces 23.748 ms (37.4%),
  Other residual 15.770 ms (24.8%), total 63.503 ms; no negative residuals.
- [x] Build A187O breakdown of the unmeasured frame residual; host checks
  and EE build/memory audit pass.
- [x] Measure A187O: 15.75 FPS; Render rest 13.250 ms of 15.789 ms Other;
  total 63.512 ms, with zero negative frame residuals.
- [x] Build A188R focused render-rest summary; host checks and EE build pass.
- [x] Measure A188R: 15.74 FPS; World finalize 12.462 ms of Render rest
  13.274 ms; full frame 63.521 ms.
- [x] Build A189L skipping unused atlas lightmap payload work; 20 host gate
  comparisons, benchmark checks and EE build/memory audit pass.
- [x] Measure A189L: 15.98 FPS, World finalize 11.505 ms versus 12.462 ms.
- [ ] Validate A189L lighting/coverage in playback and target the remaining
  atlas preparation cost.
- [x] Build A190A atlas sort/copy/edge detail; host checks and EE build pass.
- [x] Measure A190A: 15.82 FPS; row/side-edge copies 11.347 ms of 12.119 ms
  atlas total; World finalize 12.148 ms, full frame 63.213 ms.
- [x] Build A191G original BSP textures plus independent GS lightmaps using
  the existing polygon/atomic pipeline; brush cache and fallback retained.
- [ ] Validate A191G lighting, coverage and actual GC/GL ownership in PCSX2,
  measure its frame breakdown, then remove redundant Software work in stages.
- [x] Record A191G visual rejection: large black patches with GC1 and matching
  GL counts; submission counters alone do not prove lighting correctness.
- [x] Build A192D sharing raster geometry across base/lightmap passes and
  applying actual lightmap region clamps; host geometry/packet checks pass.
- [ ] Recheck A192D affected scenes; only measure performance after the black
  patches are resolved. Software work removal remains gated on visual proof.
- [x] Record A192D partial improvement: substantial visual recovery, with
  remaining dark regions and suspect lighting; not visually accepted.
- [x] Build A193P per-surface base/lightmap pairing with complete base state
  restoration and equal-depth base overwrite; host and build checks pass.
- [ ] Recheck A193P same hall/archway/combat views before benchmarking or
  changing lighting intensity/removing more Software work.
- [x] Obtain annotated A193P gameplay view with incorrect wall/floor brightness.
- [x] Build A194E gameplay disabling inherited BSP dilation; projected XY/Z/Q
  and paired-pass host checks plus EE build pass.
- [x] Record A194E visual rejection: brightness patches persist and seams appear.
- [x] Build A195S per-face staged lightmap uploads, restoring A193P coverage;
  geometry/stream/pair checks and EE build pass.
- [x] Record A195S remaining brightness patches and seam; cache bypass did not
  visibly solve the defect.
- [x] Reproduce neighbouring coplanar depth disagreement with actual dilated
  geometry packets; audit GLQuake intensity and local lightmap normalization.
- [x] Build A196P preserving affine ST/Q, lightmap ST/Q and depth at expanded
  coverage; adjacent-plane packet checks and EE build pass.
- [x] Record A196P visual regression: stretched/black floor textures.
- [x] Build A197R stable reference-triangle selection and per-vertex dilation
  correction; reproduce A196P clipped-noise failure and pass corrected tests.
- [x] Record A197R hall feedback: severe stretching absent in submitted view,
  original lighting patches and seam persist.
- [x] Build A198D runtime normal/Software/lightmap comparison; host mode/gate
  checks and EE build pass.
- [x] Obtain A198D hall views: Software brighter, textured horizontal line
  persists amongst grey lightmaps; brush/underlay identity remains uncertain.
- [x] Build A199L light scale correction and red cached-brush marker; actual
  lightmap builder and mode checks plus EE build pass.
- [x] Obtain A199L views: horizontal line remains textured rather than red,
  excluding the GS cached-brush marker path in the supplied view.
- [x] Build A200S common raw STQ/lightmap basis for ordinary near-span surfaces;
  actual plane and renderer host checks plus EE build pass.
- [x] Record A200S remaining textured line and floor transition, plus a separate
  report of distant bright patches in dark geometry.
- [x] Build A201V no-gun lightmap state; four-mode/material host checks pass.
- [ ] Compare A201V LIGHTMAP/NO-GUN line and NORMAL/SOFTWARE dark-region view
  before attributing these separate defects to one renderer stage.
- [x] Obtain complete v2 demo1 results: 969 frames per run; A162S 13.50 FPS,
  A163L 13.52 FPS in PCSX2. No practically useful improvement established.
- [x] Build an exclusive ENT profile with five buckets and three-run averages.
- [x] Obtain coarse ENT profile: alias preparation is largest at 4.036 ms.
- [x] Build detailed alias setup/vertex/triangle profile; host checks pass.
- [x] Obtain ENT DETAIL: triangle loop/clip 2.423 ms, vertices 1.299 ms,
  setup/rest 0.362 ms. Select repeated face rejection for bounded optimization.
- [x] Build A164R reused face rejection with host payload-equivalence checks.
- [x] Compare A164R demo1: 969 frames/run, Combined 13.53 FPS versus A163L
  13.52 FPS in PCSX2; no practically useful gain established.
- [ ] Validate A164R gameplay visibility and animation.
- [x] Build A165F fused world-model walk; host stream/queue comparisons pass.
- [x] Compare A165F demo1: 969 frames/run, Combined 13.54 FPS versus A164R
  13.53 FPS in PCSX2; no practically useful gain established.
- [ ] Validate A165F gameplay visuals.
- [x] Build whole-frame diagnostic with raw stage means and signed residuals.
- [ ] Obtain FRAME PROFILE screenshot and choose the next frame-level target.
- [ ] Validate A163L visuals and compare ENT/FRAME/FPS against A162S.
- [x] Record two A162S combat screenshots; differing scene loads prevent
  attributing their 8.3/8.6 FPS to the span-bound change alone.
- [x] Build A162S span-level alias mask bounds; 4096 host equivalence cases pass.
- [ ] Validate A162S enemy visibility/animations and compare ENT/FPS against
  A161B at matching camera positions. Software color/Z and fallback remain.
- [ ] Validate A161B world-alias batching: visible enemies/items are intact,
  no wall/door leaks or skin corruption, weapon remains correct; compare
  `AP`, GS/frame time and FPS against A160B in scenes with several models.
- [x] Observe A161B multi-enemy screenshot: `AL9/1163 VM60 WG1 WS0 WP3
  AP42 D0`, FPS 7.8, ENT 31.1 ms, GS 17.7 ms. Batching is active; matched
  performance comparison and full visual acceptance are still pending.
- [x] Record subsequent A160B combat-area screenshot: FPS 7.1, FRAME 140.4 ms,
  GS 26.0 ms, ENT 29.9 ms, `AL10/967 VM41`. A161B's screenshot shows +0.7 FPS
  and -8.3 ms GS time, but differs in camera/animation/load; this supports
  batching benefit without establishing a controlled or general speedup.
- [ ] Compare A160B GS/frame time/FPS against A159P in matching scenes and
  record platform coverage. The supplied screenshot alone establishes no speedup.
- [ ] Record explicit A159P `WG1 WS0`, individual fallback cases and platform
  coverage. Compare `GUN`, frame time and FPS in controlled matching scenes;
  the reported gain is an estimate, not a controlled measurement.
- [ ] Complete A155C validation across several weapons, firing
  and switching animations in PCSX2 and on real PS2. Compare with A152M;
  require no internal splits, wrong front faces, enemy leaks or world seams.
  Record platform coverage separately from the confirmed weapon fix.
- [ ] Compare image correctness and frame timings in PCSX2 and on real PS2
  hardware before making the GS renderer the default.
- [ ] Eliminate intermittent magenta/fuchsia texture blocks in the direct GS
  world batch on real PS2 hardware before treating that path as hardware-safe.

The current v0.5.0 hybrid keeps software rendering as its correctness base and
presents the 8-bit framebuffer through a palette-indexed GS texture. In A37Z,
the bounded visible-BSP queue is a colour-masked depth bridge only: the complete
BSP colour and lightmapped image remains software-owned while direct GS scene
classes receive hardware depth. Exclusive BSP colour, VU1 transformation, and
complete shared-depth handling remain before the hardware renderer can replace
the corresponding software pass. A bounded probe captures projected alias
triangles using the original culling and seam rules without changing their
software-rendered image. Changed software view-model pixels are captured into
a transparent PSMCT32 layer and composited after the direct scene passes.

The direct view-model experiment remains outside the validated profile. A
scene class must have one final image owner: the software overlay remains the
owner until GS-side near-plane clipping and matching edge rules are complete;
software and direct copies will not be stacked as a permanent fallback.

Real-hardware validation currently has one deferred blocker: the direct
PSMT8 world batch can show intermittent magenta/fuchsia rectangular texture
fragments. The issue does not reproduce in PCSX2. It remains present with the
alias-direct pass disabled, with all GS lightmap passes disabled, with the
base-texture cache reduced from 24 to 8 slots, and after expanding non-power-
of-two BSP textures to the TEX0 extent. Those tests exclude alias geometry,
lightmap blending, simple cache capacity, and uninitialised TEX0 padding as
sole causes. Further work should inspect PSMT8 transfer layout/synchronisation,
TBP/TBW validity, CLUT state, and retail-GS texture-cache hazards. Development
may continue against PCSX2, but the GS renderer must not be marked hardware-
validated until this issue is resolved on a real console.

## 0.6.0 — Input

- [ ] Implement stateful DualShock 2 button handling.
- [ ] Add analog movement, analog look, dead zones, and sensitivity controls.
- [ ] Support simultaneous button combinations.
- [ ] Add configurable bindings with sensible PS2 defaults.

### Deferred work — USB keyboard and mouse (2026-12-12)

- [ ] Allow keyboard, mouse and DualShock 2 input together without a mode
  switch. Keep gamepad-only play working when USB devices are absent.
- [ ] Enable USB input on the PCSX2 `host:` startup path and include mouse
  movement in gameplay builds. Verify held buttons and simultaneous input.
- [ ] Provide configurable defaults for WASD movement, mouse look, left click
  to fire, right click or Space to jump, Shift to run, wheel to cycle weapons,
  1–8 to select weapons, Esc for the menu and tilde for the console.
- [ ] Add mouse sensitivity, vertical inversion and an acceleration toggle.
- [ ] Test in PCSX2 and on a real PS2, including a USB hub with keyboard,
  mouse and game data on a USB drive connected at the same time.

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

A166W next validation: water/portal/lava appearance, approach and crossing,
entity occlusion, then demo1. No unconditional visible-water fallback in this
experimental build; incomplete queues and underwater warp still use Software.

A167S: repeat portal distance/close-up/below and swimming at waterline tests before
benchmarking. GS remains active; BSP scan conversion always runs in this build.
A166W must not be treated as visually validated.

- [x] A202P: EXACT improves wall/platform/ramp seams; floor seam and lighting persist.
- [x] A203Q reviewed: wall-bottom light patches persist; floor line remains segmented.
- [x] A204T: user confirms all light patches disappeared after completing odd-size lightmap uploads.
- [x] A205J reviewed: mesh T-junction repair alone did not remove the floor seam.
- [x] A206N reviewed: user confirms most seams disappeared; distant and inclined-surface seams remain.
- [x] A207G reviewed: distant seam remains; exclude guard from subsequent gameplay profile.
- [x] A208W reviewed: nearby water seams disappeared; distant seams remain.
- [x] A209C reviewed: magenta holes at distant water/dry boundaries and bottom viewport.
- [ ] A210V: validate zero-span full-face capture against remaining distant holes and resource/runtime cost. Production clipping/dispatch tests and EE build pass.
- [ ] Investigate bottom viewport coverage line.
- [ ] Complete water occlusion/underwater transition validation.
