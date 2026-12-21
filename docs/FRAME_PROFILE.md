# A165F whole-frame demo1 profile

Diagnostic ELF: `quake-a165f-demo1-frame-profile.elf`. Launch beside the same
id1 directory in PCSX2 with unchanged settings, leave controls untouched, and
photograph the final FRAME PROFILE screen after warmup plus three timed runs.
Runtime validation is pending. Detailed ENT profiling is disabled.

## Reading the result

The final screen aggregates raw existing renderer/VID timings, not smoothed HUD
values. Units are mean milliseconds per sampled presentation interval. Loading,
incomplete signon, non-game input and the initial timedemo frame are excluded.
Each run's first eligible presentation establishes an interval boundary; only
subsequent eligible intervals count. After any ineligible frame a new boundary
is required. The sample count therefore need not match timedemo's frame count.
Warmup counters reset and do not enter the three-run aggregate.

| Row | Scope |
| --- | --- |
| World | rw_time1..rw_time2: world traversal/rendering and any work included there |
| Brush models | db_time1..db_time2: brush entity rendering |
| Scan + surfaces | se_time1..se_time2: edge scan/surface work, including enclosed sound updates |
| Entities | de_time1..de_time2: entities and mask capture |
| Weapon | dv_time1..dv_time2, including separately timed Software fallback |
| Particles | dp_time1..dp_time2 |
| VID prep | update_start..convert_end: metrics drawing and pre-presentation preparation |
| GS submit/wait | upload_start..frame_end: CPU submission/conversion/upload and waits in presentation; not GS hardware busy time |
| Other (residual) | presentation interval minus the eight named stages |
| TOTAL FRAME | interval between consecutive eligible presentation endpoints |

Other includes work not enclosed by the existing stages: client/demo processing,
audio outside named intervals, rendering setup/finalization, UI and bookkeeping.
It is not a separately timed function. The first nine rows sum to TOTAL FRAME,
apart from rounding. Surface/cache/color/Z submetrics are intentionally not
added to Scan: they would double-count its nested work. Negative residuals are
retained and counted explicitly, rather than clamped away. A nonzero count
calls for checking boundaries before drawing conclusions from the breakdown.

Aggregation adds a small amount of CPU work; no extra fine-grained timer calls
are introduced. This is a diagnostic, and does not demonstrate a performance
improvement by itself. Timedemo lacks live server simulation and differs from
normal animation interpolation; PCSX2 results do not establish PS2 hardware costs.

## Build and checks

Use [A165F](A165F.md) benchmark flags plus `--frame-profile`. Requires A165F,
demo1 benchmark and diagnostic metrics; incompatible with the ENT profiler.
Output: `build/ntsc-gs-a165f-640-demo1-bench-frame-profile`.
Log: `build/a165f-frame-profile.log`. Packed size: 322532 bytes.
Memory headroom: 848848 bytes after executable, arena and SDK stack.
SHA256: `3B079683C3C8FB974AC16326DBCEF72D12BC07249A8871D1B84E354A32898D41`.
Original A165F benchmark artifact hash was verified unchanged.

The host benchmark test now exercises seven variants. Frame-specific tests
cover boundary seeding, invalid intervals, raw stage totals, signed residuals,
negative-residual counting, run reset, warmup exclusion and three-run aggregation.
All 18 result lines fit 640x224 without overlap. Tests, Python syntax, whitespace
checks and NTSC 640 compile/pack pass. Host stubs do not validate actual timer
boundaries or the final screen on PCSX2; the user run is the next check.
