# Automatic demo1 comparison: A162S and A163L

## Uncapped throughput mode (2026-09-30)

[A183U](A183U.md) adds `--benchmark-no-vsync`. Timedemo already bypasses the
stock 72 FPS cap; this option also replaces display-refresh waiting with an
explicit GS FINISH completion barrier. Warmup, three measurements and full
frame rendering remain. VSync resumes after playback. Use the new mode as a
separate baseline and keep emulator speed fixed when comparing builds.

## Result screen v2 (2026-09-10)

The user confirmed v2 output through complete PCSX2 screenshots. All six
measured runs report 969 frames. A162S: 71.80/71.77/71.80 seconds, Combined
13.50 FPS. A163L: 71.67/71.62/71.70 seconds, Combined 13.52 FPS. The about
0.15% difference is too small to call a useful speedup; hardware is unmeasured.
The dedicated screen is now visually verified in PCSX2. Next diagnostic:
[ENT profile](ENT_PROFILE.md).

The user confirmed v2 output through complete PCSX2 screenshots. All six
measured runs report 969 frames. A162S: 71.80/71.77/71.80 seconds, Combined
13.50 FPS. A163L: 71.67/71.62/71.70 seconds, Combined 13.52 FPS. The about
0.15% difference is too small to call a useful speedup; hardware is unmeasured.
The dedicated screen is now visually verified in PCSX2. Next diagnostic:
[ENT profile](ENT_PROFILE.md).

Use `quake-a162s-demo1-benchmark-v2.elf` and
`quake-a163l-demo1-benchmark-v2.elf` for subsequent comparisons. The four-run
measurement sequence is unchanged. After completion, VID draws a dedicated
black results screen with fixed 8px text, all three runs and combined FPS.
The diagnostic overlay is suppressed and HUD stretching is disabled on this
screen only. The previous console output was partly covered by diagnostics
and its bottom rows were incorrectly treated as centered 320px HUD content.

Host checks cover all nine result lines fitting within 640x224, no result
drawing during measurement, and the existing benchmark lifecycle. Both v2
compile/pack steps pass; visual verification on PCSX2/PS2 remains pending.
Logs: `build/a162s-demo1-bench-v2.log`, `build/a163l-demo1-bench-v2.log`.
Original v1 artifacts are preserved.

The user's PCSX2 v1 results were A162S 13.49/13.51/13.50 FPS and A163L
13.53/13.53/13.52 FPS. The visible first-run frame counts were both 969;
lower frame-count labels and Combined were clipped. The roughly 0.2% FPS
difference is small and is not a demonstrated hardware gain.

Two dedicated NTSC 640 benchmark ELFs use identical benchmark code and differ
in the A163L local alias raster parameter flag. The original gameplay ELFs
remain unchanged. No runtime speedup is claimed before receiving results.

## User procedure

Place `quake-a162s-demo1-benchmark-v2.elf` and `quake-a163l-demo1-benchmark-v2.elf`
beside the existing `id1` directory containing the same PAK files. Do not put
the ELFs inside `id1`. Use the same console or emulator settings for both.

Launch A162S first. It automatically runs `demo1` four times: one warmup,
then three timed measurements. Leave the controls untouched during playback.
At `DEMO1 BENCH COMPLETE`, photograph the result screen including the build label,
three run results and `Combined` FPS. Repeat with A163L. Restart an ELF to
repeat its complete test sequence. If demo1 is absent, a failure message is
shown instead; no external demo file is included in this repository.

## Behavior and limitations

The benchmark startup executes `default.cfg` and `config.cfg`, then fixes
viewsize to 100 and FOV to 90. It bypasses `quake.rc`, its attract loop and
autoexec to avoid competing startup commands. It enters game input mode during
each timed demo and opens the console on completion. Normal shutdown does not
write benchmark settings back to config.cfg. It does not automatically save a
result file. The existing diagnostic overlay remains enabled in both builds.

Combined FPS is total measured frames divided by total measured seconds;
warmup is excluded. Compare run frame counts as well as FPS. Do not interrupt
playback with menus or buttons: early termination can invalidate a result.
Quake timedemo disables normal entity interpolation and does not simulate the
live server. It is a repeatable renderer comparison, not a prediction of live
combat FPS or a substitute for visual testing.

## Reproduction and checks

Use the [A162S build](A162S.md) with `--demo1-benchmark`; add
`--gs-alias-local-steps` for A163L. The build flag requires the A162S/A163L
profile and adds `-demo1-bench` to its output directory, preserving normal builds.
All benchmark-specific engine changes are gated by `PS2_DEMO1_BENCHMARK`.

`python tools/test_demo1_benchmark.py --cc C:\msys64\mingw64\bin\gcc.exe`
extracts actual completion/start functions for both profiles. Checks cover
warmup exclusion, three measurements, combined FPS, build labels, final
console state and missing demo behavior. These checks, Python compilation and
both NTSC 640 compile/pack steps pass. Console, demo assets and hardware are
not exercised by the host stubs; PS2/PCSX2 runtime validation remains pending.

Build logs: `build/a162s-demo1-bench.log`, `build/a163l-demo1-bench.log`.
Both memory audits leave 851880 bytes after executable, arena and SDK stack.

Delivered artifacts:

- A162S: 321540 bytes, SHA256
  `FD4F365E4E6AA1B2D3BAFF4EF369A0BAB8A633D1B58AC3A8EEE0745B4B5D92AA`.
- A163L: 321556 bytes, SHA256
  `12B62C1CDCB84321B89BBB5A3A9B92A293F18E43A9C8DFBD3AD802AA911DE1D1`.
