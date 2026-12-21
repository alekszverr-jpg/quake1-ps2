# Lighting and seams after A195S

The user reports the same suspect wall/ledge brightness and floor seam in A195S.
Per-draw staged uploads did not visibly resolve the defect. Draw-time lightmap
LRU reuse is therefore a weaker explanation, not a proven root cause.

## Reproduced geometry discrepancy

`draw_world_surface_geometry` expands projected XY by one pixel (bounded
two-pixel miters), retaining original base ST, lightmap ST and RGBAQ Q. The
A195S command does not enable `PS2_GS_WORLD_DILATED_DEPTH_PLANE`, so Z also uses
the old Q. Even enabling that old option would only repair Z: ST/Q would remain
attached to the old vertex locations.

`python tools/audit_glquake_lighting.py` executes the actual geometry function
in a host packet harness. Two adjacent rectangles on one affine inverse-depth
plane have, at their shared boundary:

| Mode | First face Q | Second face Q | Difference |
| --- | --- | --- | --- |
| A195S-style dilation | 0.003784616 | 0.003815385 | 0.000030769 |
| Exact coverage control | 0.003800000 | 0.003800000 | 0 |

This is a reproducible plane-consistency defect. It can change which neighbour
wins overlap and distort its texture/lightmap interpolation. It does not prove
that every rectangle marked in the screenshot has this cause. A194E removed
the expansion but did not pass visual acceptance; simply returning to exact
coverage is not a complete solution to cracks/T-junctions or lighting.

The existing packet tests compared base/lightmap XY/Z/Q against each other.
They did not verify the original affine planes or neighbouring coplanar faces.
Both passes can therefore agree while both are geometrically wrong.

## Light intensity is not GLQuake-equivalent

The official id Software `R_BuildLightMap` accumulates lighting in 8.8 and shifts
the sum by 7, then clamps to 255. Our `build_lightmap_probe` shifts each map by 8
and adds ambient separately. With ambient zero, no dynamic lights and a single
style of 256, a sample of 64 produces brightness 64/255 here, versus 128/255 in
GLQuake. Sample 128 produces 128/255 here versus saturated 255/255 there.

Reference: [id Software GLQuake gl_rsurf.c](https://github.com/id-Software/Quake/blob/master/WinQuake/gl_rsurf.c),
`R_BuildLightMap` lines 129-211 (raw source inspected 2026-10-01).

Our ordinary faces use this RGB darkening pass while cached brushes and
Software fallback use Quake palette colormap shading. These are different
lighting pipelines; fixing the factor alone cannot establish seam or ownership
correctness. Fullbright/no-world-lightdata handling also differs: Software
explicitly bypasses lighting; the probe function has no equivalent branch.

## Coordinates checked

For extents divisible by 16, the mesh normalization reduces exactly to
`((s - texturemins) / 16 + 0.5) / power_of_two_width`. The audit checks 99 cases
against this texel-centre expression. Dynamic light sample accumulation uses
the same surface-light helper as Software. Neither check demonstrates a
sampling-coordinate root cause. GS rasterization is not emulated by the audit.

## Next implementation scope

1. Keep original affine S, T, Q and lightmap S/T planes when coverage changes,
   and evaluate all attributes and Z at the emitted XY. Verify shared-boundary
   depth and texture phase, not only identical base/lightmap packets.
2. Address shared-edge/T-junction coverage using consistent geometry, rather
   than treating per-face dilation as final topology repair.
3. Validate the lighting scale and mixed cached-brush/Software result against
   an identical reference view; keep this separate from the geometry change.

No new gameplay ELF was produced during this audit. A195S remains a rejected
visual diagnostic; the defects are not claimed resolved.
