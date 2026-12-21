# Renderer Ownership

## A165F experiment

Wholly unclipped world models with ready queues capture during the Software
triangle loop. All Software colors/Z/masks are retained. Queue failures abort
captured prefixes after complete Software drawing. Weapons and clipped models
retain their paths. Host equivalence passes; runtime pending. [Details](docs/A165F.md).

## A164R experiment

Reuse the integer face rejection result for individual in-bounds triangles
and final clipped fan faces. A culled face emits no Software pixels; accepted
faces and queue failures retain their existing mask/fallback behavior. No
world/weapon ownership changes. Runtime validation pending. [Details](docs/A164R.md).

## A163L experiment (2026-09-06)

Local snapshots of immutable alias raster parameters reduce global loads in
the EE pixel loop. Color/Z/mask and all fallback ownership remain unchanged.
Host comparisons pass; runtime validation is pending. [Details](docs/A163L.md).

## A162S experiment (2026-09-06)

Alias span mask bounds are maintained once per span. Exact per-pixel mask,
Software color/Z and fallback ownership remain unchanged. Host equivalence
checks pass; runtime validation is pending. [Details](docs/A162S.md).

## A161B experiment (2026-09-06)

A160B remains the validated comparison. A161B extends DMA batching to world
alias models while keeping their Software visibility mask and prior colour/
depth ownership. Packet boundaries never cross model/skin changes. Weapon
ownership stays as in A159P/A160B. Runtime validation is pending; [details](docs/A161B.md).

## A160B experiment (2026-09-06)

A160B is the latest visually accepted weapon baseline; A159P remains the
previous comparison. A160B changes only direct weapon
geometry packet boundaries, batching up to 28 triangles per packet with the
existing scratch buffer. Model boundaries flush pending geometry before any
skin upload. Ownership and fallback rules are unchanged. The user found no
weapon artifacts and supplied `VM30 WG1 WS0 WP2`. Speedup and both-platform
coverage remain unconfirmed; [packet test details](docs/A160B.md).

## A159P experiment (2026-09-06)

A159P is the latest user-validated weapon baseline; normal operation and an
approximate 1 FPS gain were reported. A158G remains the earlier reference.
A159P captures the weapon without
Software raster writes and chooses its owner after particles and final world
acceptance. GS acceptance (`WG1 WS0`) skips CPU pixel capture/overlay entirely.
Failure replays the whole Software weapon before UI with GS recapture disabled.
World aliases keep their prior policy. Broader platform/fallback coverage and
controlled timing measurements remain open. See [A159P](docs/A159P.md).

## A158G experiment (2026-09-06)

A158G passed the user's visual test; A157M remains the earlier comparison.
A158G selects GS weapon colour only
after whole-model capture and final current-world acceptance (`WG1`), removes
the Software weapon from the base image and skips its overlay and stencil.
Rejected frames use the complete Software weapon (`WG0`); partial GS weapon
queues never draw in that mode. Software still rasterizes the fallback, so
this is a colour-ownership test, not complete CPU removal. No new ownership
policy is applied to world aliases. [Details and pending checks](docs/A158G.md).

## Current experiment (2026-09-05)

A152M is the validated Software-weapon comparison: GS world over a Software
underlay, direct GS enemy colour constrained by Software visibility, and a
Software weapon overlay. A153V/A154V weapon colour tests failed; A154V failed
on both PCSX2 and real PS2. A155C retains those temporary overlays and masks
while correcting incomplete clipped weapon capture. The user confirmed that
A155C fixes the earlier deformation; the tested platform was not specified.
Subsequent screenshots show axe cropping at the fixed weapon-mask boundaries.
A156F expands CPU capture to the full frame and streams nonempty tiles through
the same GS texture, preserving current hybrid ownership. Visual validation
failed at the A156F boot stage. A157M compensates the expanded CPU storage
with a smaller Quake arena and retains the same ownership/capture path.
The user confirmed normal operation after the A157M startup and axe checks;
the report did not specify coverage of both platforms or extended gameplay.
See [A157M diagnostics](docs/A157M.md). The matrix
below describes the historical A37Z ownership baseline,
not the later experimental profiles. See [A155C diagnostics](docs/A155C.md).

The migration renderer must assign every submitted primitive to one final
image owner. A primitive accepted by GS must not also write a software colour
copy. If GS cannot accept it, the software renderer remains the owner for that
frame.

## Policies

- The default GS profile is a compatibility/reference hybrid.
- `--gs-exclusive-ownership` enables strict ownership for scene classes whose
  GS capture path can report success or failure.
- Capture failure, queue overflow, ambiguous visibility, menus, the console,
  and underwater warp retain an explicit software fallback.
- Direct view-model ownership is rejected in exclusive builds until GS-side
  near-plane clipping is complete.
- UI, HUD, and console composition are separate final 2D passes and may remain
  software-generated without competing for 3D scene depth.
- Opaque layer ownership is atomic. A future GS BSP colour pass must accept and
  preflight every required surface before drawing, or the complete layer stays
  software-owned for that frame. See `GS_ATOMIC_MIGRATION.md`.

## Current matrix

| Scene class | Current final owner | Status |
| --- | --- | --- |
| BSP world | Software colour plus GS depth bridge | A37Z retains the complete software BSP image; eligible queued polygons write GS depth only, while shared fallback depth is designed |
| Brush models | Software | Not migrated |
| Alias entities | Software rasterization plus a masked final entity overlay | The overlay restores only software-visible pixels after the GS world; direct alias capture remains experimental |
| First-person weapon | Software overlay | Direct path is experimental and excluded from exclusive builds |
| Sprites | GS after successful capture, otherwise software | Exclusive with `--gs-exclusive-ownership` |
| Particles | GS after successful capture, otherwise software | Exclusive with `--gs-exclusive-ownership` |
| Sky | Software | Correctness reference retained |
| Turbulent water/lava | Software | Direct visible-area heuristic remains disabled |
| Underwater warp | Software completed frame | All direct scene queues are suppressed |
| HUD/menu/console | Software-generated final 2D composition | HUD is reapplied after direct 3D; menu and console suppress direct scene passes |

The entity overlay is a temporary hybrid bridge, not duplicate geometry: it
captures only framebuffer pixels changed by Quake's already Z-tested software
entity pass and restores those pixels after the direct GS world. This keeps
alias and brush entities stable without drawing hidden pixels through walls.

For A37Z the diagnostic line reports `WB queued/candidates Cscissored Xclip
Uuv Ddropped`. `C` remains zero because boundary-crossing surfaces are
deliberately classified as `X`. Queue acceptance adds only a colour-masked GS
depth copy; every BSP surface remains software-owned for final colour, so the
diagnostics never represent missing world geometry.

A38B changes the diagnostics without changing final colour ownership. `WB`
reports accepted/candidate entries in the complete ordinary-BSP builder, `Z`
reports the conservative subset used by the current depth bridge, and `F/R`
reports atomic builder readiness and its failure reason. Boundary and
partially occluded entries can belong to the complete builder while remaining
excluded from `Z`.

A39D replaces the aggregate geometric `X` diagnostic with `G/N/O`: invalid
input, near-plane rejection, and signed GS coordinate-range rejection. This
instrumentation does not promote any additional final-colour ownership.

## Promotion requirements

A scene class becomes GS-owned only when it has complete clipping, deterministic
queue fallback, matching palette/transparency semantics, shared depth rules,
and validation in PCSX2. Real-PS2 validation remains mandatory before the GS
backend can become the release default.

A166W exception (experimental): visible turbulent surfaces use atomic clipped GS
polygons with a full 128x128 generated texture, before entity masks. Unconditional
water fallback is omitted only in the A166W build recipe. Underwater warp and
rejected queues remain Software-owned. See docs/A166W.md.

A167S (--gs-turbulent-spans): BSP spans own turbulent visibility, GS renders
textured one-row rectangles after world and before entities. r_drawpolys promotion
is disabled; no blanket water Software fallback. Invalid/incomplete queues and
underwater warp still use Software. A166W visual validation failed; see docs/A167S.md.
