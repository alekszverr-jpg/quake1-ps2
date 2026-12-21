# A216J HUD sampling isolation test

The user reports moving pixels along the upper HUD boundary. The original
inventory image has a top border, but that does not explain scene-dependent
movement. The cause has not yet been confirmed in PCSX2.

This test keeps the accepted A216J gameplay renderer and restricts HUD texture
sampling to the centered 320-pixel status-bar region. Both the initial indexed
presenter and final HUD overlay use region clamp and texel-center UV coordinates.
The presenter and final HUD overlay explicitly reset XYOFFSET to zero.
The original HUD asset is unchanged.

Build: `python tools/build_a216j_hud_isolation.py`

Artifact: `quake-a216j-hud-isolation-test.elf`. The metrics label remains A216J;
use the filename to distinguish this test from the accepted gameplay ELF.
Existing release ELFs are preserved.

Validation: PS2 toolchain build succeeded. Checked final overlay packet count
(16 AD entries), split presenter count (21 entries), and HUD sampling bounds.
These checks do not establish actual emulator rasterization behavior.

User validation: the moving strip remains. This change did not resolve the
reported artifact. The user requested retaining the isolation change and
continuing performance work; A219S and its matched control both include it.
The moving HUD boundary remains an open visual issue.
