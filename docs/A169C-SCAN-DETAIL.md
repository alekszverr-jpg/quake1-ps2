# A169C SCAN DETAIL

User PCSX2 GS DETAIL result for A169C: 13.10 FPS, water generation/RGBA 0.461 ms,
upload 0.008 ms, drawing 0.246 ms, GS total 14.735 ms. Same 2901 samples, 2841
GS frames, 585 GS-water frames and 60 SW frames. This supports texture reuse as
the source of the performance gain; standalone visual confirmation is separate.

Next diagnostic build aggregates already-existing scan/surface timers, retaining
A169C rendering and adding no per-surface clock calls. --scan-profile requires
A169C --frame-profile, with GS detail disabled.

Exclusive mean milliseconds per measured frame:

- Surface cache: existing D_CacheSurface timing.
- Software colour: existing Software colour raster calls, including turbulence.
- Software Z: existing D_DrawZSpans calls.
- Surface rest: D_DrawSurfaces total minus cache/colour/Z; includes gradients,
  GS capture/staging and bookkeeping, not solely GS capture.
- Scan/audio rest: se_time2-se_time1 minus D_DrawSurfaces total. Includes edge
  scanning, adjacent S_ExtraUpdate/locking and timing overhead, not pure scanning.
- SCAN TOTAL: se_time2-se_time1, matching the whole-frame scan category.

Residuals remain signed. The five exclusive rows sum to SCAN TOTAL. Sampling,
warmup exclusion and three-run aggregation use the existing frame-profile gate.

Build: python tools/build_a169c_scan_profile.py.
ELF: quake-a169c-demo1-scan-detail.elf.
Host benchmark tests pass eleven variants including decomposition, sample/reset
gating, signed residuals and screen bounds/overlap. EE build/memory audit pass.
Run in PCSX2 under the same settings and send the final SCAN DETAIL screen.
