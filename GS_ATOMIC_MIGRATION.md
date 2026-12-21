# Atomic GS Migration

Current optimization: A165F fuses GS capture into the Software walk of ready,
wholly unclipped world models, preserving full fallback and final queue
commit/abort behavior. Host checks pass; runtime pending. [Details](docs/A165F.md).

Previous optimization: A164R skips redundant per-triangle Software calls after
identical final-face rejection in capture. Host payload checks pass; runtime
results pending. Exact visibility ownership remains. [Details](docs/A164R.md).

Previous optimization (2026-09-06): A163L caches immutable alias raster steps
outside the pixel loop. EE code has fewer global loads, with exact host output
equivalence. Ownership is unchanged; runtime checks pending. [Details](docs/A163L.md).

Previous optimization (2026-09-06): A162S reduces alias mask bound maintenance
to once per span. Exact Software visibility/color/Z remain; 4096 host equivalence
cases pass. Runtime performance is unmeasured. [Details](docs/A162S.md).

Previous optimization (2026-09-06): A161B extends the accepted weapon batching
mechanism to world alias models, preserving visibility masking and depth.
This reduces submissions rather than migrating enemy visibility out of
Software. Runtime validation is pending. [Details](docs/A161B.md).

Current optimization (2026-09-06): A160B batches direct GS weapon triangle
submissions over accepted A159P. It preserves colour/depth ownership and packet
payload order, without new buffers. The user found no weapon artifacts;
the screenshot confirms `VM30 WG1 WS0 WP2`. Speedup remains unconfirmed
without a matching A159P measurement. [Details](docs/A160B.md).

Current step (2026-09-06): A159P tests removal of unconditional Software weapon
rasterization after A158G visual acceptance. Capture-only first pass, final
current-world acceptance, then whole-weapon Software replay only on rejection.
`WG1 WS0` identifies the intended GS path. The user confirmed normal operation
and an approximate 1 FPS gain. Platform coverage, explicit counters and controlled
measurements remain unrecorded. [Details](docs/A159P.md).

Next step (2026-09-06): A158G tests one weapon colour owner. Complete capture
and accepted current GS world frames select GS without weapon overlay/stencil;
other frames retain Software. Software rasterization still runs to prepare the
fallback. The user reported a successful A158G visual test; platform coverage
and the WG reading were not separately specified. [Details](docs/A158G.md).

Current experimental status (2026-09-05): A152M is the validated Software-weapon
hybrid comparison; A154V weapon masking failed in PCSX2 and on real PS2.
A155C tests complete clipped weapon capture with atomic queue cancellation
on weapon capture failure. The user confirmed that A155C fixes weapon models
(tested platform unspecified). Subsequent A155C screenshots reveal axe cropping
at the fixed mask boundaries; A156F tests full-frame capture with tiled overlay
submission, without increasing GS VRAM allocation. Broader validation remains pending; Software
underlays/visibility masks still exist. See [diagnostics](docs/A155C.md).
A156F was then rejected after returning to PS2 Browser on launch. A157M
corrects its EE memory budget while preserving full capture; the user confirmed
normal operation after startup and axe checks. Broader platform and long-session
coverage remain unrecorded. See [memory accounting](docs/A157M.md).
The A37Z baseline and migration history below remain historical references.

## Stable baseline

A37Z is the PCSX2-validated correctness baseline. The software renderer owns
the complete BSP colour image. The GS world pass is colour-masked and may
write depth only for the conservative subset used by direct GS scene classes.
HUD, menus, console, and diagnostics are final 2D overlays.

## Non-negotiable ownership rule

An opaque 3D layer changes final colour owner atomically. Individual BSP
polygons must never alternate between Software and GS colour ownership inside
one frame. A future GS BSP layer may replace the software BSP image only when
all required surfaces were accepted and validated before submission. Any
unsupported surface, queue overflow, allocation failure, or accounting
mismatch rejects the complete GS colour layer for that frame.

This rule exists because GS geometry cannot safely compete with software-only
occluders without one authoritative depth buffer. A single accepted convex GS
polygon can cover geometry that was visible only through Quake's final edge
spans, producing full-screen strips or large flat-coloured planes.

## Migration phases

1. Keep A37Z as the visible result and build the complete ordinary-BSP frame
   in diagnostic mode.
2. Validate geometry, clipping, texture coordinates, queue capacity, texture
   residency, and lightmap data without changing final colour.
3. Add a whole-layer Software/GS comparison switch. GS colour is enabled only
   after the complete ordinary-BSP builder succeeds.
4. Promote the remaining opaque classes to the same GS depth domain: sky,
   brush models, alias models, and the view model.
5. Draw transparent/turbulent surfaces, sprites, and particles after opaque
   geometry with explicit ordering and depth-write policy.
6. Draw HUD, menu, console, and diagnostics last, without 3D depth testing.

## A38B diagnostic builder

A38B separates future frame eligibility from current hybrid depth safety:

- `WB accepted/candidates` describes the atomic ordinary-BSP builder.
- `Z` is the accepted subset that the A37Z depth bridge actually draws.
- `C`, `X`, `U`, and `D` retain clipped, geometric-reject, UV-reject, and
  capacity-drop counters.
- `F1R0` means the ordinary-BSP layer was assembled without loss.
- `F0R1` means no ordinary BSP candidates were present.
- `F0R2` means at least one candidate was unsupported.
- `F0R3` means the bounded queue overflowed.
- `F0R4` means accepted/candidate accounting did not match.

`F1R0` does not enable GS colour. It proves only that this one layer is ready
for a later opt-in comparison pass; all other scene-class gates remain closed.

A39D splits the former aggregate `X` failure into actionable counters:

- `G` is invalid polygon, texture, or queue input data;
- `N` crosses the currently unsupported five-unit near plane;
- `O` projects outside the signed GS coordinate window;
- `U` exceeds the validated base-texture coordinate range.

Accepted viewport-boundary surfaces continue to appear under `C`; they are
valid builder entries but remain outside the conservative depth subset `Z`.

A40N adds view-space clipping at `z=5` to the diagnostic builder. Position,
base-texture coordinates, lightmap coordinates, and view depth are interpolated
at the new boundary vertices. Near-clipped polygons remain excluded from `Z`,
so this stage validates builder completeness without submitting generated
vertices to the visible A37Z hybrid pass.

A41F clips the near-clipped diagnostic polygon against Quake's four original
world-space frustum planes before projection. This prevents valid
boundary-crossing surfaces from overflowing the signed GS coordinate window.
All polygons containing generated near or frustum vertices remain excluded
from `Z`; A41F changes builder accounting only and preserves the visible A37Z
result.

A42P adds a resource-manifest preflight after geometry and accounting succeed.
Before reporting `F1R0`, it verifies that every accepted surface has a
streamable base texture, an eligible lightmap, and an initialized GS cache
allocation. `P textures/lightmaps` reports the unique base-texture count and
validated lightmap count. A resource failure reports `F0R5`. This stage does
not upload the complete manifest or enable GS BSP colour.

A43Q makes an A42P resource failure actionable without changing rendering or
eligibility. The second diagnostics line reports `Q reason widthxheight` for
the first rejected resource: `Q1` cache unavailable, `Q2` invalid base texture
descriptor or dimensions, `Q3` missing lightmap samples, `Q4` invalid or
oversized lightmap dimensions, `Q5` a dynamic lightmap without a supported
source, and `Q6` exhausted EE lightmap staging. `Q0 0x0` means the resource
manifest passed. The `P` counters retain the partial texture/lightmap progress
when preflight fails.

A44A accepts Quake's legal `lightofs = -1` ordinary BSP surfaces as
ambient-only lightmaps. They use the stable `msurface` identity as their cache
key and synthesize the same ambient contribution as the software renderer;
static sample reads are skipped. `Q3` is now reserved for an entry that has
neither lightmap samples nor a surface identity. This expands resource support
without enabling GS BSP colour or changing the visible A37Z result.

A45M adds a non-rendering resource schedule to the atomic preflight. It
simulates the 24-slot base-texture cache and the actually allocated lightmap
LRU in ordinary-BSP submission order, including lightstyle state and dynamic
lightmap invalidation. `RP texture-uploads/lightmap-uploads/lightmap-KiB`
reports the complete predicted upload traffic. The simulation neither uploads
resources nor enables GS BSP colour; it exists to prove the bounded streaming
plan before the ownership switch is implemented.

The schedule is necessary because ordinary scenes can contain far more
lightmaps than the eight persistent slots that safely fit in GS VRAM. A prior
32-slot experiment exhausted VRAM headroom and corrupted unrelated resources,
so atomic promotion must prevalidate deterministic streaming instead of
requiring every lightmap to be simultaneously resident.

The three fixed A45M scenes reported `RP8/182/31K`, `RP12/87/13K`, and
`RP7/59/13K`. Every lightmap required exactly one upload, while the largest
complete frame transferred only 31 KiB of RGBA lightmap data. This rules out a
larger persistent GS cache as unnecessary risk and selects a small sequential
stream as the migration path.

A46S materializes every validated lightmap into a bounded 256 KiB EE staging
pool during preflight. `S KiB` reports the staged payload. Pool exhaustion is
reported as `Q6` and rejects the complete ordinary-BSP layer before any future
GS colour can be submitted. This stage still preserves A37Z Software colour;
the staged pointers are intentionally not consumed by the visible renderer.

The fixed A46S scenes staged `31K`, `13K`, and `6K`, exactly matching their
complete validated payloads with `Q0` and no visible regression. A47R follows
that proof with a dry replay over every staged texel in future submission
order. `SR surfaces/KiB` and `H checksum` prove the full payload remained
contiguous and readable after preflight; `Q7` rejects any pointer or extent
mismatch. The dormant GS lightmap upload path now consumes these staged
payloads, but the replay itself performs no GS write and BSP colour ownership
remains Software.

The A47R fixed-scene captures confirmed exact dry replay of all staged payloads:
the large, medium, and small views reported `182/31K`, `89/13K`, and `22/5K`
respectively, with stable nonzero checksums, `Q0`, and `F1R0`.

A48U is the first real upload-only residency pass. The Software surface walk
already touches each visible base texture with the same `texture_t` key stored
in the ordinary-BSP batch, so A48U validates those unique keys are still
simultaneously resident instead of uploading them twice. It then resets only
the logical eight-slot lightmap LRU and sends every staged payload to its
allocated GS texture memory in the exact dry-run order. `UR
resident-base-textures/lightmap-uploads/lightmap-KiB` reports the executed
pass. `Q8` and frame reason `F0R6` reject any residency or upload-count mismatch.
The pass writes texture VRAM only: it changes no framebuffer state, submits no
BSP colour primitive, and leaves A37Z Software colour as the visible result.

A49C is the first opt-in whole-layer colour comparison. The normal build keeps
the A48V depth-only bridge. A build with `--gs-world-color-compare` removes the
framebuffer write mask only when the complete ordinary-BSP layer reports
`F1R0/Q0`, draws all accepted base polygons, and then applies the staged
lightmap stream. Any frame that fails accounting, preflight, or residency stays
on the complete Software colour image before the first GS BSP colour primitive.
This comparison does not promote sky, turbulent surfaces, brush models, or the
remaining scene classes; their existing ownership rules remain unchanged.

The three fixed A49C PCSX2 scenes passed with `F1R0/Q0` and complete resource
replay/residency: `192/192` surfaces with 38 KiB of lightmaps, `89/89` with
13 KiB, and `44/44` with 9 KiB. No striping, brown framebuffer cover, missing
world texture, or visible lightmap regression was observed.

A50V preserves the A49C image path and adds post-submit accounting from the
previous completed direct pass. `GC active:submitted/expected` audits base BSP
surfaces and `GL submitted/expected` audits lightmap overlays. A promotable
frame requires `GC1` and equality in both pairs; these counters do not weaken
the pre-submit `F1R0/Q0` gate.

The first A50V captures showed complete `GC` pairs but an accumulating `GL`
numerator because the published previous-frame count was reused as the current
frame accumulator. A51V splits current submission counting from delayed
publication. This is a diagnostics-only correction; GS drawing and ownership
are unchanged.

The three fixed A51V PCSX2 scenes then completed their actual GIF submission
audits with `GC1`, `F1R0`, and `Q0`: base/lightmap pairs were `185/185`,
`57/57`, and `29/29`. A52P promotes that exact, unchanged atomic path to the
explicit `--gs-world-color` profile. The older `--gs-world-color-compare`
profile remains available as the A51V audit/rollback point. This promotion does
not add another render class or weaken any preflight fallback.

A52P was subsequently reconfirmed in the same three PCSX2 viewpoints with
complete current-frame colour/lightmap accounting (`182/182`, `89/89`, and
`29/29`; the exact visible count varies with the viewpoint). No stripes,
full-screen colour contamination, or HUD/diagnostics ordering regression was
observed. This is the stable baseline for the next migration class.

A53D adds a diagnostics-only inventory for brush-model entities. `BM Evisible/total
Ssurfaces SW` reports visible/candidate brush entities, submodel surfaces that
actually reached the software span renderer, and confirms that ownership is
still Software. It does not submit brush geometry to GS or alter world, model,
HUD, depth, batching, or fallback behaviour. Brush ownership must not change
until these counts are stable in moving-door and platform scenes.

The first A53D capture exposed a diagnostics lifetime bug: the entity inventory
was collected before `D_DrawSurfaces`, whose texture-cache segment reset erased
`E` while later surface draws repopulated only `S`. A54D gives the brush
inventory its own frame lifetime. It resets immediately before the brush-entity
walk and survives every later texture-cache segment reset. This correction is
diagnostics-only; rendering and Software ownership are unchanged.

The corrected A54D lifetime was validated in two fixed PCSX2 scenes. A closed
door reported `BM E4/8 S6 SW`; the nearby platform reported `BM E2/8 S3 SW`.
These values establish the Software-owned surface baselines for the first
brush capture and avoid relying on a screenshot during the door's short motion.

A55C adds that first capture as a preflight-only stage after
`R_RotateBmodel`. Brush vertices remain in model-local coordinates while the
camera origin and frustum have already been transformed into the same local
space by Quake's brush-model path. The capture reuses the ordinary BSP near and
frustum clipping, projection, perspective texture coordinates, and checksum
logic, but returns before queueing or submitting any GS colour primitive.
`BM Etotal/visible Ssoftware Cready/candidate Rrejected Vvertices Hchecksum SW`
therefore audits the future GS input while final brush ownership remains
Software. Promotion is blocked until the closed door and platform both report
all candidates ready, zero rejects, non-zero captured vertices, and stable
checksums at fixed viewpoints, followed by a moving-brush test.

The fixed A55C PCSX2 captures have now passed that first gate: the ordinary
world, closed door, and nearby platform remained stable, every brush candidate
was ready, and no candidate was rejected. Moving-brush behaviour remains part
of the colour-comparison validation rather than a reason to keep a separate
brush renderer.

A56C promotes the captured brush inputs into the existing world batch, not a
second brush pass. Ordinary world entries retain `world_queued`; successful
brush entries retain their separate `brush_capture_ready` accounting, and the
shared batch must contain exactly the sum of both before any colour can be
selected. Resource preflight, staged lightmap replay, texture residency, and
lightmap residency traverse the complete combined batch. A brush rejection,
an incomplete ready/candidate pair, an accounting mismatch, or any preflight
or residency failure keeps the complete GS compare colour layer disabled. The
Software-rendered world and brush models remain underneath it as the atomic
fallback. The `A56C` overlay and `BM ... CMP` suffix identify this test profile.

The first A56C PCSX2 captures proved the combined accounting path: the closed
door frame submitted `27/27` world-plus-brush bases and lightmaps, while the
platform/button frame submitted `22/22`, both with `R0`, `F1R0`, and `Q0`.
They also exposed a texture-format issue outside that accounting gate. Quake's
animated `+0button` family is `48x48`; TEX0 necessarily describes it as
`64x64`, while the old cache uploaded only the original rectangle. Normalized
ST therefore sampled the larger extent and displaced the button artwork.

A57N adds a bounded NPOT upload conversion. Each non-power-of-two indexed base
texture is nearest-resampled into the exact power-of-two extent encoded by
TEX0 before DMA. Surface ST remains unchanged, so its phase and number of
repeats remain those authored by Quake; simple zero or repeat padding would not
provide that property. Power-of-two textures keep the existing direct upload.
The change is isolated behind `--gs-npot-resample` for PCSX2 comparison before
it can become part of the validated cache path.

The A57N PCSX2 comparison reproduced the same displaced artwork. Inspection of
the actual E1M1 faces identified `basebutn3` / `+0basebtn` at `32x32`, so NPOT
resampling is not involved in this failure. The image instead matches a full GS
brush polygon over a smaller Software-visible span region at a moving secret
door. A58G adds `--gs-brush-span-guard`: if the final edge spans do not cover
the projected brush polygon conservatively, that brush candidate is rejected.
Because brush and world colour share A56's atomic decision, the rejection
suppresses the complete GS compare layer for the frame and exposes only the
safe Software underlay. Fully visible brush surfaces remain eligible.

PCSX2 validation passed both sides of that decision. A fully visible brush
scene submitted the complete combined layer (`C6/6 R0`, `GC1:27/27`,
`GL27/27`, `F1`). At the secret door, final Software visibility covered only
one of three complete brush polygons (`C1/3 R2`); A58G consequently submitted
no GS world or brush colour (`GC0:0/0`, `GL0/0`, `F0`). The remaining Software
image contained one correctly placed diamond, confirming the guard and atomic
fallback while localising the earlier displacement to full-polygon GS overdraw.

A59S keeps that guard as the admission test and adds an exact representation
for the rejected visibility shape. Each final Software span becomes a
one-pixel-high GS quad. Because S*Q, T*Q, lightmap S*Q, lightmap T*Q, and Q are
affine across the projection of a planar BSP face, A59S reconstructs those five
screen planes from three non-collinear projected vertices and evaluates them at
each span corner. The fragments remain attached to one original brush batch
entry, so A56 candidate/ready accounting and combined resource preflight are
unchanged. A fixed 3000-fragment pool matches Quake's frame span limit; invalid
span bounds, a degenerate plane, or pool exhaustion rejects the candidate and
therefore disables the entire GS compare layer. The A59 diagnostic replaces
the capture hash with `Xspan-surfaces/span-fragments` for direct PCSX2 evidence.

The A59S PCSX2 capture reached `X2/129`, `C3/3 R0`, `GC1`, and `F1`, yet the
duplicate diamond remained. This disproves visibility coverage as the sole
cause and localises the remaining mismatch to the base-texture phase on a
partial brush surface. A60Q retains the exact span quads but calculates their
base S*Q, T*Q, and Q from the same `D_CalcGradients` state consumed by
`D_DrawSpans8`: selected miplevel, s/z and t/z planes, surface 1/z, fixed-point
`sadjust`/`tadjust`, and texture minima. This avoids independently reconstructing
the phase from clipped BSP vertices while leaving A59 available as a control.

A60Q did not change the failure. The secret-door view submitted `X2/119` with
complete `C3/3 R0` and `GC1`, but the duplicate diamond remained. A fully
visible view submitted all six brush candidates as complete polygons
(`X0/0`, `C6/6 R0`, `GC1`) and still showed large incorrect or black regions.
Because the latter scene never entered the A59/A60 fragment path, the common
remaining variable is complete-polygon brush submission rather than the span
geometry or Software-derived STQ of only the partial candidates.

A61A adds `--gs-brush-all-spans` as the next isolated comparison. Every visible
brush surface, including one previously accepted as a complete depth-safe
polygon, is emitted through the exact final Software spans and A60's exact base
STQ gradients. It remains one logical surface in the shared atomic batch and
resource manifest; the fragment pool stays bounded, and any failure rejects
the complete combined GS colour layer before drawing. This should change the
problem views from `X2` and `X0` to their complete brush counts, allowing one
test to distinguish the whole-polygon path from shared lightmap or resource
state while preserving Software as the frame-safe fallback.

A61A exercised every brush candidate as spans (`X3/155` and `X6/293`) with
complete candidate accounting, `R0`, and `GC1`. The duplicate diamond and the
large black/right-side corruption were unchanged, excluding both visibility
coverage and the complete-polygon primitive path. A62B therefore keeps A61's
brush base span submission but omits only the brush GS lightmap blend; ordinary
BSP base and lightmap rendering, combined atomic preflight, and the Software
underlay remain unchanged. The resulting visual delta directly separates base
texture sampling/STQ from lightmap coordinates or blend state.

A62B left the button/base displacement and right-side corruption visible after
removing only brush GS lightmap blending. The now-bright brush surfaces prove
that lightmap payload and blend state are not the source. A63U applies the
earlier alias-skin lesson to this isolated base path: exact brush span geometry
uses fixed GS `UV` coordinates and affine screen interpolation instead of
perspective `STQ`. Ordinary BSP rendering and the combined atomic decision are
unchanged, while brush lightmaps remain intentionally absent for this test.

A63U froze PCSX2 during the comparison; the final visible overlay showed the
next frame had not reached a ready colour decision (`GC0/F0`). Dynamic
`FST/UV` switching is therefore removed from the active test profile. A64A
tests the interpolation hypothesis without changing the established packet
register format: texture ST uses constant `Q=1`, while the original inverse
depth is stored separately and used for XYZ. Any failed frame still retains
the normal atomic Software fallback.

A64A ran stably but did not move the two separated pieces of the button,
excluding interpolation mode. A65C removes the remaining independent phase
reconstruction: after Software builds a brush face with `D_CacheSurface`, that
exact mip-selected and lightmapped cache becomes the face's unique GS texture.
The span coordinates address the cache directly in surface-local mip units, so
texture animation, `texturemins`, mip phase, and lighting are inherited from
the known-correct Software path. Cache size and residency still participate in
the combined atomic preflight before any GS colour is emitted.

A65C aligned the two button pieces into one diamond, validating the cache-local
phase. It also made the next two transport requirements explicit. A Quake
surface cache can be rebuilt in place for an animated texture or changed
lighting, so pointer-key residency alone cannot mean its pixels are current.
Its dimensions also follow surface extents and are commonly NPOT, while TEX0
samples the next power-of-two extent. A66R forcibly refreshes the resident
brush payload and nearest-resamples NPOT caches into the exact encoded extent;
the logical normalized span coordinates and atomic fallback remain unchanged.

A66R restored the animated aligned button and the large door, validating both
refresh and NPOT conversion, but lighting jumped and dark rectangular payloads
appeared. Quake's surface-cache rover may recycle a `surfcache_t` allocation;
using that transient allocation address as the GS identity merged unrelated
faces whenever reuse occurred. A67K keys the upload with the stable address of
the owning `msurface_t::cachespots[mip]` field. The current cache pixels are
still forcibly refreshed, but two logical surfaces can no longer alias merely
because Quake recycled their backing allocation.

A67K did not remove the dark rectangles; a capture showed them across static
world geometry with complete `GC1:45/45` and `R0`. A68B isolates the ordinary
world lightmap layer by omitting its draw only after the normal combined
preflight succeeds. World base colour and corrected brush surface-cache colour
remain active, so a brighter but geometrically complete frame distinguishes
lightmap cache/upload corruption from world base texture coordinates or data.

A68B removed the dark rectangles, isolating the failure to the world lightmap
layer. Inspection then found that the contiguous EE staging cursor advanced by
the exact texel count, while `draw_texture_transfer` submits each surface with a
GIF DMA `REF` that requires a 16-byte-aligned source. An odd-sized RGBA lightmap
such as 7x7 left the following surface at a misaligned address. A69Q aligns each
surface start to four `uint32` texels and applies the same padding in dry replay;
the existing preflight, bounded residency schedule, and atomic Software fallback
remain unchanged. The small ordinary-world base texture phase difference seen
without lightmaps is tracked separately from this transport correction.

A69Q made the scene substantially better, confirming the unaligned-source
failure, but a smaller set of bright surface-sized blocks remained despite
complete execution accounting. A70S keeps the aligned staged stream and its
normal atomic preflight/residency proof, then bypasses final-draw LRU cache hits:
each surface's staged payload is uploaded to one fixed lightmap slot immediately
before the matching geometry. This isolates cache identity/reuse from lightmap
content, STQ, blending, and depth coverage.

A70S reproduced the same bright blocks, excluding final LRU reuse. Their size
and alignment match the lightmap sample grid: GS had nearest-filtered the small
per-surface map, while Quake's Software surface builder interpolates between
adjacent lighting values across each 16-unit block. A71L restores the efficient
A69 aligned cache and selects linear minification/magnification only for the
RGBA lightmap pass. Indexed base textures remain nearest-filtered, and all
atomic frame gates remain unchanged.

A71L softened the bright blocks but did not remove them. That confirms the
separate black-alpha lightmap overlay is only an approximation of Quake's
palette colormap and Software block interpolation. A72C extends the proven
brush surface-cache bridge to ordinary BSP: every visible face uses the exact
already mip-selected, texture-phased, lightstyle/dlight-composited Software
cache. Because Quake may recycle those allocations before the later GS pass,
each payload is copied into a bounded 2 MiB qword-aligned frame stage. Atomic
preflight validates the unique per-face stream, the 24-slot cache is no longer
required to hold every face simultaneously, and the redundant GS lightmap draw
is omitted. This also tests the reported ordinary-world base texture phase in
the same correction rather than adding a guessed half-texel bias.

A72C produced the first ordinary-world image with both exact texture phase and
no separate-lightmap blocks, but its initial conservative transport performed
three synchronous uploads per visible surface and fell to roughly 5 FPS. A73D
keeps the identical bounded copied payloads and all atomic validity checks, but
makes capture and residency read-only: no GIF transfer occurs until the final
draw needs that surface. This removes two redundant upload/wait cycles per face
without changing colour, STQ, mip selection, lighting, or Software fallback.

PCSX2 A73D confirmed that the image remained correct, but its one remaining
synchronous transfer per visible face still scaled poorly: representative
48-, 70-, and 97-surface views ran at about 10.0, 9.0, and 7.5 FPS. A74A keeps
the exact same Software-composed pixels but shelf-packs every accepted world
and brush rectangle into one 1024x1024 indexed frame atlas with duplicated
one-pixel borders. Base STQ is transformed into the atlas subrectangle, then
the complete colour layer uses one upload and one binding. Since these pixels
already contain Software lighting and `PS2_GS_WORLD_BASE_ONLY` suppresses the
separate lightmap draw, lightmap residency validates staged payloads without
performing unused per-face GS transfers. Atlas capacity and
every rectangle are validated before colour ownership; packing failure rejects
the whole compare layer while the conservative depth-only bridge and Software
underlay remain available.

A74A improved complete 81- and 59-surface scenes to 77 and 67 ms, but a
92-candidate scene fragmented the online shelves and rejected its final entry
(`WB91/92`, `D1`, `F0R3`). That confirms both the performance direction and the
atomic overflow behaviour. A75P restores the bounded 2 MiB EE source stage so
all recyclable Software cache pixels survive until preflight, sorts rectangle
indices tallest-first for placement, and then builds the same single guarded
atlas. Geometry and final draw order remain unchanged.

A75P fitted the dense view with `WB94/94` and `GC1`. A separate `F0R4` view
showed that Quake can exhaust its 3000-entry temporary span pool and invoke
`D_DrawSurfaces` before the final scanline; the old per-call GS reset then lost
earlier batch entries. A76C moves GS begin/finalize to the lifetime of the full
`R_ScanEdges` call and introduces the first reversible Software-colour removal.
Accepted opaque world/brush spans and all sampling gradients are copied into a
bounded replay manifest while Software Z continues normally. A successful
atomic atlas frame discards those colour writes; any failure or manifest limit
replays their exact staged pixels before the local span storage disappears.

PCSX2 A76C measurements reached `COL 0.0-4.9` ms on complete `GC1` frames,
confirming that accepted world colour was no longer rasterized twice. A camera
position against a wall then exposed an unsupported boundary case: the
ordinary world builder retained a polygon that crossed Quake's near plane and
GS expanded it across the viewport as a brown textured canvas. A77N adds a
reversible near-colour guard. If any opaque world or brush face was near-clipped
during the frame, atomic GS colour ownership is rejected and A76C's saved spans
are replayed in Software. Frames containing no such face are unchanged. This
guard prioritizes correctness; true GS ownership for this case requires
clipping the ordinary world polygon itself and preserving its perspective STQ.

A77N's first fallback test reported the intended `GC0`/near rejection but still
showed the brown canvas at a more distant camera position. The GS guard was no
longer drawing that frame; the defect was in A76C's replay snapshot. Software's
`D_DrawSpans8` divides both texture planes by the `1/z` plane, while the replay
had saved only `s/z` and `t/z`. A78R also snapshots and restores `d_zistepu`,
`d_zistepv`, and `d_ziorigin` for every deferred surface.

A78R proved the perspective snapshot necessary but insufficient in an `N3`
frame. A rejected surface is drawn immediately, whereas accepted surfaces from
an earlier `D_DrawSurfaces` segment were still replayed at frame end; that
reversed their original colour order. A79O makes rejection an early replay
barrier: it restores every older deferred span, preserves the current raster
state, and disables further deferral until the next frame.

A79O did not remove partial canvases. A80P therefore moves the fallback barrier
ahead of the segment's colour loop. `surf_t.nearzi` is produced by Quake's own
visibility scanner and identifies the closest inverse depth of each visible
surface. If an opaque segment reaches the near-plane threshold, no surface in
that segment is deferred and the rest of the frame remains Software-owned.

A80P did not change either fixed canvas scene. A81S is therefore a controlled
bisect rather than another speculative correction: Software colour is never
deferred, while the same GS participants and near rejection remain compiled.
Its expected frame time is intentionally worse; its image identifies which
side of the hybrid boundary owns the defect.

A81S removed the canvases, proving that no independent GS participant owned
them. A82I replaces the replay's indirect pointer to the last staged GS batch
entry with an immutable, bounded copy of each exact Software surface cache.
Spans and all perspective state remain paired with that private pixel payload.

A82I's 2 MiB private pool increased `.bss` from 5.60 to 7.94 MiB and its load
segment to 8.75 MiB; the tested launch path returned to PS2 Browser before the
program began. A83M reduces this diagnostic pool to a bounded 1 MiB. Capacity
failure uses the ordered Software abort, so the smaller bound affects coverage
and performance rather than correctness.

A83M also returned to PS2 Browser. Its program header showed the load segment
ending at `0x857C48`; the relevant launch limit is the `0x800000` virtual
boundary, not `.bss` size in isolation. A84L bounds the private pool to 512 KiB
so the segment ends below that address.

## Promotion checklist

Before a layer may own final GS colour:

- expected primitives equal accepted primitives;
- rejected, unsupported, and dropped counts are zero;
- clipping covers the near plane and all viewport boundaries;
- base textures are resident and the bounded lightmap upload schedule is fully
  validated before drawing begins;
- every opaque participant uses the same GS depth mapping and buffer;
- failure is detected before any colour from the layer is submitted;
- the entire frame falls back to Software when validation fails;
- fixed overlap, boundary, water, model, and stress scenes pass in PCSX2;
- real PS2 validation is completed before the backend becomes a release
  default.
