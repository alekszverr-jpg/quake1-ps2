# A169C colour diagnostics

SCAN DETAIL PCSX2: 13.11 FPS, cache 7.243 ms, Software colour 10.639 ms,
Software Z 2.578 ms, surface rest 4.181 ms, scan/audio rest 3.325 ms,
total 27.966 ms. User emphasizes the objective is to remove redundant Software
rendering, not only optimize/profile it.

--color-profile requires --scan-profile. The same two existing clock reads
around each colour call feed both the original total and one category: ordinary
world/brush/deferred/flat, turbulent water/portal, sky, or background. No extra
clock reads per raster call. The four category rows are subdivisions of Colour
TOTAL, not extra time to add to SCAN TOTAL. Reset alongside the original timers.
Renderer behavior remains A169C.

Build tools/build_a169c_colour_profile.py produces the separate
quake-a169c-demo1-colour-detail.elf. Twelve host benchmark variants pass,
including real timing macro attribution, category mapping and screen layout.
EE build and memory audit pass. Actual measurement pending.

Next implementation direction: remove redundant Software colour for surfaces
whose GS replacement is guaranteed, preserving visibility spans and an atomic
fallback/replay path. Software visibility and Software colour are separate
responsibilities; removing both at once would discard the tested water coverage.
