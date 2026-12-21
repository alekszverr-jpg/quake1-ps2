# A174B eligibility diagnostics

User PCSX2 LAZY DETAIL: 13.36 FPS, 2901 samples; queue 0.969 ms,
ordinary raster 7.313 ms, resolve 0.194 ms; tried 60.761, queued 16.708,
capacity rejects 0.673; tested blocks 5502.735, skipped 3126.098,
skipped pixels 50017.561; replay fraction 0.011.

`--lazy-reject-profile` adds diagnostic counters, requiring A174B LAZY DETAIL.
It does not change acceptance, mask generation, rendering or fallback. The result
screen is labeled `A174B / ELIGIBILITY`. All entries are averages per eligible
sampled frame, except Queue ms is milliseconds per sampled frame. Warmup and
first-frame handling are identical to LAZY DETAIL.

The attempts partition into queued, capacity rejects, unsupported, all spans
narrow, and neighbour coverage. Capacity has precedence if the surface limit
coincides with an unsupported mode, matching the existing capacity counter.
Unsupported includes brush models, mode/dimensions/raster restrictions and invalid
span bounds. Narrow means no span reaches 48 pixels (16 pixels retained on each
edge plus one potential interior block); an empty list belongs to this category.
Neighbour coverage means at least one sufficiently wide span, but none satisfies
the unchanged adjacent-row coverage rule. These are surface-level causes.

Spans inspected counts validated spans before the span-capacity check, excluding
surfaces rejected by the initial gate or invalid bounds. Spans saved counts all
spans journaled for accepted surfaces, including preserved boundary spans. Pixels
skipped and Queue ms provide continuity with the prior diagnostic.

Important: Surfaces tried includes only calls after successful GS consideration;
it is not a count of all scene geometry or of GS rejection reasons. Reasons explain
the 60.761-to-16.708 difference, not every remaining Software pixel.

Build: `python tools/build_a174b_eligibility.py`. Separate directory and root ELF:
`quake-a174b-demo1-eligibility.elf`. Prior gameplay/LAZY DETAIL files preserved.
Commands, build log, test logs and hash manifest are under `build/a174b-eligibility-*`.

Validation covers each rejection cause and their exact partition, span counters,
frame reset, counter aggregation across benchmark runs, and result layout, alongside
the mask/raster/fallback regression suite. Device measurements remain pending.
One PCSX2 run of ELIGIBILITY is sufficient for this diagnostic iteration.
