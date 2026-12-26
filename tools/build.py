#!/usr/bin/env python3
"""Build Quake for the PlayStation 2 with a current PS2DEV toolchain."""

from __future__ import annotations

import argparse
import concurrent.futures
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[1]
SOURCE_DIR = ROOT / "source"


def check_ee_memory_budget(elf: Path, arena_bytes: int) -> int:
    """Reject an impossible EE footprint; remaining runtime use needs testing."""
    data = elf.read_bytes()
    if data[:6] != b"\x7fELF\x01\x01":
        raise ValueError("EE memory audit requires a little-endian ELF32")
    phoff = struct.unpack_from("<I", data, 28)[0]
    entsize, count = struct.unpack_from("<HH", data, 42)
    ends = []
    for index in range(count):
        kind, _, address, _, _, memsize, _, _ = struct.unpack_from(
            "<8I", data, phoff + index * entsize
        )
        if kind == 1:  # PT_LOAD includes BSS, not just packed file bytes.
            ends.append(address + memsize)
    if not ends:
        raise ValueError("EE memory audit found no loadable segments")
    # SDK linkfile supplies a 128-KiB stack. Also retain at least 512 KiB for
    # runtime allocations/alignment; this is a floor, not a boot guarantee.
    remaining = 32 * 1024 * 1024 - max(ends) - arena_bytes - 128 * 1024
    if remaining < 512 * 1024:
        raise ValueError(f"EE memory budget too small: {remaining} bytes after arena/stack")
    print(f"EE memory audit: {remaining} bytes after executable, arena and stack")
    return remaining

BASE_SOURCES = [
    "chase.c",
    "cl_demo.c",
    "cl_input.c",
    "cl_main.c",
    "cl_parse.c",
    "cl_tent.c",
    "cmd.c",
    "common.c",
    "console.c",
    "crc.c",
    "cvar.c",
    "draw.c",
    "d_edge.c",
    "d_fill.c",
    "d_init.c",
    "d_modech.c",
    "d_part.c",
    "d_polyse.c",
    "d_scan.c",
    "d_sky.c",
    "d_sprite.c",
    "d_surf.c",
    "d_vars.c",
    "d_zpoint.c",
    "host.c",
    "host_cmd.c",
    "keys.c",
    "menu.c",
    "mathlib.c",
    "model.c",
    "nonintel.c",
    "pr_cmds.c",
    "pr_edict.c",
    "pr_exec.c",
    "r_aclip.c",
    "r_alias.c",
    "r_bsp.c",
    "r_light.c",
    "r_draw.c",
    "r_efrag.c",
    "r_edge.c",
    "r_misc.c",
    "r_main.c",
    "r_sky.c",
    "r_sprite.c",
    "r_surf.c",
    "r_part.c",
    "r_vars.c",
    "screen.c",
    "sbar.c",
    "sv_main.c",
    "sv_phys.c",
    "sv_move.c",
    "sv_user.c",
    "zone.c",
    "view.c",
    "wad.c",
    "world.c",
    "cd_null.c",
    "net_vcr.c",
    "net_main.c",
    "net_loop.c",
    "net_none.c",
    "sys_ps2.c",
    "in_ps2.c",
    "ps2_gs.c",
    "vid_ps2.c",
    "ps2.c",
    "pad.c",
]

SOUND_SOURCES = [
    "snd/snd_sdl.c",
    "snd/snd_mix.c",
    "snd/snd_dma.c",
    "snd/snd_mem.c",
]

IRX_MODULES = {
    "iomanx_irx": "iomanX.irx",
    "filexio_irx": "fileXio.irx",
    "bdm_irx": "bdm.irx",
    "bdmfs_fatfs_irx": "bdmfs_fatfs.irx",
    "usbd_irx": "usbd.irx",
    "usbmass_bd_irx": "usbmass_bd.irx",
    "ps2kbd_irx": "ps2kbd.irx",
    "ps2mouse_irx": "ps2mouse.irx",
}

VIDEO_DEFINES = {
    "ntsc": "_NTSC",
    "pal": "_PAL",
    "vesa": "_VESA",
}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--video",
        choices=sorted(VIDEO_DEFINES),
        default="ntsc",
        help="video mode to compile (default: ntsc)",
    )
    parser.add_argument(
        "--renderer",
        choices=("software", "gs"),
        default="software",
        help="renderer profile; gs enables the experimental BSP mesh path",
    )
    parser.add_argument(
        "--internal-width",
        type=int,
        choices=(320, 640),
        default=640,
        help="software-renderer width before GS scaling (default: 640)",
    )
    parser.add_argument(
        "--span-block",
        type=int,
        choices=(8, 16),
        default=16,
        help="perspective-correction block size for 8-bit texture spans (default: 16)",
    )
    parser.add_argument(
        "--sound",
        action="store_true",
        help="enable the archived SDL audio backend",
    )
    parser.add_argument(
        "--metrics",
        action="store_true",
        help="draw PS2 frame-stage timing metrics on screen",
    )
    parser.add_argument(
        "--gs-texture-probe",
        action="store_true",
        help="draw one cached Quake texture directly through GS",
    )
    parser.add_argument(
        "--gs-world-probe",
        action="store_true",
        help="draw one projected BSP polygon directly through GS",
    )
    parser.add_argument(
        "--gs-world-batch",
        action="store_true",
        help="draw a bounded batch of visible BSP polygons through GS with depth testing",
    )
    parser.add_argument(
        "--gs-world-color-compare",
        action="store_true",
        help=(
            "opt in to atomic GS base-plus-lightmap colour for the complete "
            "ordinary BSP layer after successful preflight"
        ),
    )
    parser.add_argument(
        "--gs-world-color",
        action="store_true",
        help=(
            "enable the validated atomic GS base-plus-lightmap colour owner "
            "for the complete ordinary BSP layer"
        ),
    )
    parser.add_argument(
        "--gs-brush-diagnostics",
        action="store_true",
        help=(
            "count visible brush-model entities and submodel surfaces without "
            "changing their software render ownership"
        ),
    )
    parser.add_argument(
        "--gs-brush-capture",
        action="store_true",
        help=(
            "preflight projected brush-model surfaces for a future isolated "
            "GS pass while retaining software render ownership"
        ),
    )
    parser.add_argument(
        "--gs-brush-color-compare",
        action="store_true",
        help=(
            "include captured brush-model surfaces in the atomic GS world "
            "colour comparison batch"
        ),
    )
    parser.add_argument(
        "--gs-npot-resample",
        action="store_true",
        help=(
            "resample non-power-of-two BSP textures to their GS TEX0 extent "
            "without changing normalized surface coordinates"
        ),
    )
    parser.add_argument(
        "--gs-brush-span-guard",
        action="store_true",
        help=(
            "atomically reject GS brush colour when its complete polygon "
            "does not match the final visible Software span coverage"
        ),
    )
    parser.add_argument(
        "--gs-brush-span-clip",
        action="store_true",
        help=(
            "submit partially visible brush surfaces as exact Software-span "
            "GS fragments with atomic capacity fallback"
        ),
    )
    parser.add_argument(
        "--gs-brush-software-stq",
        action="store_true",
        help=(
            "derive span-clipped brush base STQ from Quake's exact Software "
            "surface gradients and texture phase"
        ),
    )
    parser.add_argument(
        "--gs-brush-all-spans",
        action="store_true",
        help=(
            "submit every visible brush surface through its exact final "
            "Software spans, including complete-polygon-safe surfaces"
        ),
    )
    parser.add_argument(
        "--gs-brush-occlusion-prefill",
        action="store_true",
        help=(
            "write the complete clipped brush polygon to GS depth before "
            "drawing its exact colour spans so direct alias models cannot "
            "leak through span coverage gaps"
        ),
    )
    parser.add_argument(
        "--gs-brush-base-only",
        action="store_true",
        help=(
            "skip only GS brush lightmap blending to isolate base-texture "
            "sampling while ordinary BSP lightmaps remain enabled"
        ),
    )
    parser.add_argument(
        "--gs-brush-affine-st",
        action="store_true",
        help=(
            "sample span-rendered brush base textures with affine ST and a "
            "constant texture Q while preserving separate GS depth"
        ),
    )
    parser.add_argument(
        "--gs-brush-surface-cache",
        action="store_true",
        help=(
            "use Quake's mip-selected, phased, lightmapped Software surface "
            "cache as the GS brush texture payload"
        ),
    )
    parser.add_argument(
        "--gs-brush-stable-cache-key",
        action="store_true",
        help=(
            "key refreshed brush surface-cache payloads by their stable "
            "surface mip slot rather than a recyclable cache allocation"
        ),
    )
    parser.add_argument(
        "--gs-world-base-only",
        action="store_true",
        help=(
            "skip the complete separate GS world lightmap draw as an isolated "
            "base-texture diagnostic while retaining atomic preflight"
        ),
    )
    parser.add_argument(
        "--gs-world-surface-cache",
        action="store_true",
        help=(
            "use Quake's fully lit mip-selected Software surface cache as "
            "the GS texture for ordinary BSP world faces"
        ),
    )
    parser.add_argument(
        "--gs-world-surface-defer",
        action="store_true",
        help=(
            "defer staged world surface-cache GS uploads until their single "
            "final draw use"
        ),
    )
    parser.add_argument(
        "--gs-world-surface-atlas",
        action="store_true",
        help=(
            "pack the exact visible world surface-cache payloads into one "
            "per-frame GS texture upload"
        ),
    )
    parser.add_argument(
        "--gs-software-color-defer",
        action="store_true",
        help=(
            "defer Software colour spans for GS-owned world surfaces and "
            "replay them only when atomic GS preflight fails"
        ),
    )
    parser.add_argument(
        "--gs-near-color-guard",
        action="store_true",
        help=(
            "reject the complete GS colour frame when an opaque world or "
            "brush face crosses the camera near plane"
        ),
    )
    parser.add_argument(
        "--gs-span-color-ownership",
        action="store_true",
        help=(
            "skip Software colour for successfully queued exact-span GS "
            "surfaces after one validated warm-up frame"
        ),
    )
    parser.add_argument(
        "--gs-direct-poly-world",
        action="store_true",
        help=(
            "use Quake's clipped polygon driver path to bypass Software "
            "edge scanning after a validated GS warm-up frame"
        ),
    )
    parser.add_argument(
        "--gs-direct-effects-fix",
        action="store_true",
        help=(
            "use GS depth for sprites on direct-world frames and smooth the "
            "pre-lit surface atlas to suppress dynamic-light sampling bands"
        ),
    )
    parser.add_argument(
        "--gs-direct-dynamic-lights",
        action="store_true",
        help=(
            "remove dynamic lights from the paletted surface cache and apply "
            "them as a bilinear true-colour GS overlay"
        ),
    )
    parser.add_argument(
        "--gs-direct-disable-dlights",
        action="store_true",
        help=(
            "keep dynamic lights out of direct-world surface caches without "
            "drawing the experimental additive replacement"
        ),
    )
    parser.add_argument(
        "--gs-surface-light-dither",
        action="store_true",
        help=(
            "dither fractional Software surface-cache lighting grades to "
            "suppress magnified contour bands in direct GS world polygons"
        ),
    )
    parser.add_argument(
        "--gs-surface-truecolor-atlas",
        action="store_true",
        help=(
            "convert the visible paletted surface cache into a compact RGB16 "
            "atlas so GS filtering interpolates colours instead of indices"
        ),
    )
    parser.add_argument(
        "--gs-world-z32",
        action="store_true",
        help=(
            "use a 32-bit GS world depth buffer and high-precision inverse-Z "
            "mapping to diagnose world/brush polygon fighting"
        ),
    )
    parser.add_argument(
        "--gs-world-gequal",
        action="store_true",
        help=(
            "allow later world/brush fragments at exactly equal Z to replace "
            "earlier ones instead of producing camera-dependent competition"
        ),
    )
    parser.add_argument(
        "--gs-brush-depth-bias",
        action="store_true",
        help=(
            "give later BSP brush surfaces a small positive Z32 priority so "
            "nearly coplanar brush/world planes resolve consistently"
        ),
    )
    parser.add_argument(
        "--gs-world-affine-st",
        action="store_true",
        help=(
            "diagnose triangle-shaped world artifacts by supplying divided "
            "atlas coordinates with Q=1 instead of GS perspective ST/Q"
        ),
    )
    parser.add_argument(
        "--gs-world-packet-expanded",
        action="store_true",
        help=(
            "size the shared GIF scratch packet for the maximum 24-vertex "
            "clipped BSP face instead of overflowing its old 160-entry limit"
        ),
    )
    parser.add_argument(
        "--gs-world-flat-shade",
        action="store_true",
        help=(
            "draw ordinary GS BSP geometry as one untextured colour to "
            "separate coverage holes from surface-cache or atlas corruption"
        ),
    )
    parser.add_argument(
        "--gs-world-cache-fullbright",
        action="store_true",
        help=(
            "retain normal GS world textures but rebuild their Software "
            "surface caches without static or dynamic lightmap contribution"
        ),
    )
    parser.add_argument(
        "--gs-world-cache-flatlight",
        action="store_true",
        help=(
            "retain static lighting but replace every lightmap sample in a "
            "GS world surface cache with that surface's average light level"
        ),
    )
    parser.add_argument(
        "--gs-world-cache-highcolor",
        action="store_true",
        help=(
            "build the direct GS surface cache in RGB16 while preserving "
            "fractional static light between Quake colormap rows"
        ),
    )
    parser.add_argument(
        "--gs-world-atlas-region-clamp",
        action="store_true",
        help=(
            "clamp every GS world draw to its own packed surface-cache "
            "rectangle instead of the complete shared atlas"
        ),
    )
    parser.add_argument(
        "--gs-world-subpixel-round",
        action="store_true",
        help=(
            "round projected BSP coordinates to the nearest GS 12.4 "
            "subpixel instead of truncating shared surface edges"
        ),
    )
    parser.add_argument(
        "--gs-world-coverage-dilate",
        action="store_true",
        help=(
            "expand ordinary opaque GS BSP polygons outward by half a pixel "
            "to cover rasterizer gaps at shared T-junctions"
        ),
    )
    parser.add_argument(
        "--gs-world-coverage-dilate-full",
        action="store_true",
        help=(
            "increase the underlay-free BSP coverage guard from half a "
            "pixel to one pixel for shallow floor edges"
        ),
    )
    parser.add_argument(
        "--gs-world-full-polygons",
        action="store_true",
        help=(
            "submit complete ordinary BSP polygons against the atomic GS "
            "world depth layer instead of Software-derived scanline fragments"
        ),
    )
    parser.add_argument(
        "--gs-world-near-span-fallback",
        action="store_true",
        help=(
            "submit near-clipped ordinary BSP surfaces through their exact "
            "Software visibility spans while retaining full polygons elsewhere"
        ),
    )
    parser.add_argument(
        "--gs-world-full-depth",
        action="store_true",
        help=(
            "classify complete ordinary BSP polygons as participants in the "
            "atomic GS world depth layer"
        ),
    )
    parser.add_argument(
        "--gs-native-world-depth",
        action="store_true",
        help=(
            "use the GS-rendered BSP Z16 layer for direct scene occlusion "
            "instead of replacing it with the Software Z16 image"
        ),
    )
    parser.add_argument(
        "--gs-native-world-no-software-z",
        action="store_true",
        help=(
            "skip Quake's Software edge/Z pass on validated native-GS-depth "
            "frames containing alias models"
        ),
    )
    parser.add_argument(
        "--gs-native-world-z32",
        action="store_true",
        help=(
            "use a high-precision native GS Z32 buffer for the full BSP and "
            "direct scene after retiring the Software Z pass"
        ),
    )
    parser.add_argument(
        "--gs-world-dilated-depth-plane",
        action="store_true",
        help=(
            "re-evaluate inverse Z on the original BSP screen plane after "
            "outward coverage dilation moves polygon vertices"
        ),
    )
    parser.add_argument(
        "--gs-alias-subpixel-xy",
        action="store_true",
        help=(
            "submit alias vertices at the fractional screen positions which "
            "correspond to their inverse-Z values"
        ),
    )
    parser.add_argument(
        "--gs-alias-software-overlay",
        action="store_true",
        help=(
            "render non-viewmodel aliases through Quake's exact Software Z "
            "pass and restore only their sparse visible pixels over the GS world"
        ),
    )
    parser.add_argument(
        "--gs-viewmodel-software-overlay",
        action="store_true",
        help=(
            "keep the first-person weapon in its exact Software overlay when "
            "world aliases also use the Software overlay"
        ),
    )
    parser.add_argument(
        "--gs-alias-visibility-mask",
        action="store_true",
        help=(
            "draw world aliases through GS while constraining their colour "
            "to the exact Software Z-tested visible-pixel mask"
        ),
    )
    parser.add_argument(
        "--gs-viewmodel-gs-color",
        action="store_true",
        help=(
            "capture the first-person weapon for the isolated final GS alias "
            "pass while retaining its Software overlay underneath"
        ),
    )
    parser.add_argument(
        "--frame-profile",
        action="store_true",
        help="aggregate whole-frame stage timings in the A165F demo1 benchmark",
    )
    parser.add_argument(
        "--ent-profile-detail",
        action="store_true",
        help="split alias setup, vertex transform and triangle processing in ENT profile",
    )
    parser.add_argument(
        "--ent-profile",
        action="store_true",
        help="exclusive ENT timing breakdown in the A163L demo1 benchmark",
    )
    parser.add_argument(
        "--demo1-benchmark",
        action="store_true",
        help="auto-run demo1 warmup and three timed runs, then show results",
    )
    parser.add_argument("--benchmark-demo", type=int, choices=(1, 2, 3), default=1,
                        help="select the stock demo for the automatic NPOT A/B benchmark")
    parser.add_argument("--water-queue-ab", type=int, nargs="?", const=48, choices=(48, 64),
                        help="compare 192 water surfaces with 48 (default) or 64 in demo2")
    parser.add_argument("--water-queue-64", action="store_true",
                        help="use a fixed 64-surface queue in the native water path")
    parser.add_argument("--demo-gate-profile", action="store_true",
                        help="count native render gate bits in the demo2 192/64 benchmark")
    parser.add_argument("--demo-warp-profile", action="store_true",
                        help="time underwater rendering, warp, and presentation in demo2")
    parser.add_argument("--demo-warp-gs-ab", action="store_true",
                        help="compare GS and software underwater distortion in demo2")
    parser.add_argument("--gs-warp-gameplay", action="store_true",
                        help="enable GS underwater distortion in the 64-surface gameplay build")
    parser.add_argument("--gs-warp-native", action="store_true",
                        help="try native underwater scene rendering before GS distortion")
    parser.add_argument("--visual-test", action="store_true",
                        help="run deterministic underwater captures in PCSX2")
    parser.add_argument("--demo2-throughput", action="store_true",
                        help="time the full visual-test playback without VSync or screenshots")
    parser.add_argument("--a306w", action="store_true", help="project near water inside the common frustum")
    parser.add_argument("--demo2-checkpoints", action="store_true", help="capture DEMO2 frames 458 and 709 in a separate replay")
    parser.add_argument("--lift-test", action="store_true", help="capture E1M1 lift depth regression")
    parser.add_argument("--hud-options", action="store_true", help="A310H gamepad crosshair and diagnostics options")
    parser.add_argument("--lift-depth", action="store_true", help="match native platform depth to snapped world planes")
    parser.add_argument("--bsp-float", action="store_true", help="use EE float comparisons in A306W BSP traversal")
    parser.add_argument("--a321r", action="store_true", help="reduce native world resource preflight work")
    parser.add_argument("--a320g", action="store_true", help="emit paired GS world fans from unique vertices")
    parser.add_argument("--a319b", action="store_true", help="reduce brush clipping and dynamic lighting work")
    parser.add_argument("--a318b", action="store_true", help="skip redundant BSP polygon clipping passes")
    parser.add_argument("--a317w", action="store_true", help="share world group index and reuse fan packet vertices")
    parser.add_argument("--a316l", action="store_true", help="use padded lightmap page edges on GS")
    parser.add_argument("--ramp-test", action="store_true", help="E1M1 ramp camera sweep")
    parser.add_argument("--a315b", action="store_true", help="reuse individual brush tiles with associative light history")
    parser.add_argument("--a314p", action="store_true", help="exact integer particle projection and shared lifetime cutoff")
    parser.add_argument("--a313b", action="store_true", help="reuse unchanged brush light blocks and expand NPOT rows")
    parser.add_argument("--a312c", action="store_true", help="allow temporary BSP clipping growth")
    parser.add_argument("--a311p", action="store_true", help="select timedemo 1-3 via host demo.id")
    parser.add_argument("--a307p", action="store_true", help="break down A306W DEMO2 BSP cost")
    parser.add_argument("--a305p", action="store_true", help="record DEMO2 frame stages")
    parser.add_argument(
        "--benchmark-no-vsync",
        action="store_true",
        help="A183U timedemo throughput without VSync; retain GS completion waits",
    )
    parser.add_argument(
        "--surface-cache-local-draw",
        action="store_true",
        help="A184L keep surface-cache palette, lighting and strides local",
    )
    parser.add_argument(
        "--surface-cache-unroll4",
        action="store_true",
        help="A185U unroll local surface-cache pixel loops by four",
    )
    parser.add_argument("--gs-lazy-full-only", action="store_true", help="A177F compare full blocks without partial raster skipping")
    parser.add_argument("--gs-lazy-value-tune", action="store_true", help="A179T halve lazy admission thresholds")
    parser.add_argument("--frame-summary", action="store_true", help="A180F full-frame benchmark summary on A174B")
    parser.add_argument("--other-summary", action="store_true", help="A187O split unmeasured frame work on the A186F benchmark")
    parser.add_argument("--render-rest-summary", action="store_true", help="A188R split renderer work outside the original stage timers")
    parser.add_argument("--gs-atlas-skip-lightmaps", action="store_true", help="A189L skip unused lightmap payloads in the lit base-only atlas")
    parser.add_argument("--atlas-summary", action="store_true", help="A190A atlas sorting/copy/edge benchmark on A189L")
    parser.add_argument("--gs-glquake-world", action="store_true", help="A191G experimental raw BSP textures plus GS lightmaps; overrides the inherited lit world atlas profile")
    parser.add_argument("--gs-glquake-shared-geometry", action="store_true", help="A192D replay identical BSP raster geometry for base and lightmap passes")
    parser.add_argument("--gs-glquake-paired-passes", action="store_true", help="A193P light each BSP surface immediately after its base pass, restoring GS state")
    parser.add_argument("--gs-glquake-exact-coverage", action="store_true", help="A194E preserve projected BSP coverage without the inherited polygon dilation")
    parser.add_argument("--gs-glquake-coverage-planes", action="store_true", help="A197R preserve affine depth and STQ when expanding BSP coverage")
    parser.add_argument("--gs-glquake-debug", action="store_true", help="A198D runtime GS/Software/lightmap comparison")
    parser.add_argument("--gs-glquake-lighting", action="store_true", help="A199L accumulate 8.8 light and apply GLQuake intensity scale")
    parser.add_argument("--gs-world-full-color-defer", action="store_true", help="A214F journal complete GS-owned ordinary surfaces and defer CPU cache/colour")
    parser.add_argument("--world-defer-profile", action="store_true", help="A215D count/time ordinary Software surfaces by GS/journal rejection cause")
    parser.add_argument("--gs-world-large-journal", action="store_true", help="A216J expand the full-colour span journal from 1024 to 8192 entries")
    parser.add_argument("--scan-work-profile", action="store_true", help="A217S split scan remainder into GS capture, journal, edges and in-scan audio")
    parser.add_argument("--edge-work-profile", action="store_true", help="A218E split edge time into insert, generate spans, remove and step/sort")
    parser.add_argument("--span-fast-walk", action="store_true", help="A219S inline ordinary BSP span transitions; preserve brush depth ordering")
    parser.add_argument("--alias-integer-edges", action="store_true", help="A220D exact integer floor division for alias triangle edge setup")
    parser.add_argument("--entity-work-profile", action="store_true", help="A221E exclusive entity work summary on A220D")
    parser.add_argument("--alias-mask-batch", action="store_true", help="A222M batch exact lazy foreground mask clears in alias spans")
    parser.add_argument("--entity-mask-word-scan", action="store_true", help="A223S skip empty four-byte groups in CPU entity overlay scan")
    parser.add_argument("--gs-sync-profile", action="store_true", help="A224D split cache flush, DMA submit/wait and GS FINISH on A220D")
    parser.add_argument("--alias-model-reuse", action="store_true", help="A225R walk model triangle ranges and reuse resident skins within each GS alias pass")
    parser.add_argument("--alias-span-unroll4", action="store_true", help="A226U unroll the scalar alias pixel loop four times on A225R")
    parser.add_argument("--alias-z-prefix-skip", action="store_true", help="A227Z skip UV/light walking for exact depth-rejected alias span prefixes on A225R")
    parser.add_argument("--alias-native-depth-audit", action="store_true", help="A228N test GS world-model depth without CPU overlay/stencil on accepted A225R frames")
    parser.add_argument("--alias-defer-raster", action="store_true", help="A229H defer CPU alias raster until rejection in sprite/particle-free A228N frames")
    parser.add_argument("--alias-defer-detail", action="store_true", help="A230B count mixed-frame blockers on A229H without changing ownership")
    parser.add_argument("--particle-defer-raster", action="store_true", help="A231P native particle depth and pre-update draw recovery on A229H")
    parser.add_argument("--sprite-defer-raster", action="store_true", help="A232S capture-only native sprites and complete ordered entity recovery on A231P")
    parser.add_argument("--world-depth-profile", action="store_true", help="A233Z measure CPU world Z writes and span demand on accepted A232S frames")
    parser.add_argument("--world-depth-defer", action="store_true", help="A234Z bounded 8192-span world depth journal with complete software recovery on A232S")
    parser.add_argument("--world-scan-bypass", action="store_true", help="A235B static BSP polygon capture with same-frame scan recovery")
    parser.add_argument("--native-gs-profile", action="store_true", help="A243G current A241S GS pass or sync diagnostic")
    parser.add_argument("--native-stage-profile", action="store_true", help="A242P coarse stage costs on accepted A241S native world path")
    parser.add_argument("--world-single-pass", action="store_true", help="A241S fuse PVS inventory and native world capture; retain complete post-world gate")
    parser.add_argument("--gs-world-group-index", action="store_true", help="A244G index world texture groups without changing draw order")
    parser.add_argument("--gs-world-pair-geometry-reuse", action="store_true", help="A245R reuse exact paired world geometry for lighting")
    parser.add_argument("--gs-world-packet-direct", action="store_true", help="A246P build world AD commands directly in paired packet")
    parser.add_argument("--start-hall-audit", action="store_true", help="A247H live native rejection audit before recovery clears evidence")
    parser.add_argument("--gs-lightmap-page-residency", action="store_true", help="A265R preserve atlas residency across proven disjoint base slot uploads")
    parser.add_argument("--gs-lightmap-pages-fast", action="store_true", help="A264F prepare page ST transform once per geometry call and copy gutter rows")
    parser.add_argument("--scene-bench", action="store_true", help="A291V stationary scene benchmark with synchronized uncapped rendering")
    parser.add_argument("--gs-world-cache-protect", action="store_true", help="A273P protect resident base textures needed by later world groups")
    parser.add_argument("--gs-refresh-upload-once", action="store_true", help="A272F avoid a second conversion/upload immediately after Refresh Touch miss")
    parser.add_argument("--gs-npot-row-resample", action="store_true", help="A271R exact NPOT column map and repeated-row copies")
    parser.add_argument("--gs-npot-shift-resample", action="store_true", help="A270S exact NPOT resampling with power-of-two shifts instead of pixel divisions")
    parser.add_argument("--gs-cache-prep-audit", action="store_true", help="A269D low-frequency world cache hits/misses/refresh and NPOT preparation audit")
    parser.add_argument("--gs-world-material-audit", action="store_true", help="A268D exclusive material/cache/group timing and empty-scope overhead probe")
    parser.add_argument("--gs-world-rest-audit", action="store_true", help="A267D separate state cache/send/wait and exclusive geometry from world residual")
    parser.add_argument("--gs-page-audit", action="store_true", help="A263D page preparation, transfer and world packet timing")
    parser.add_argument("--gs-lightmap-pages", action="store_true", help="A262P streamed lightmap pages within existing64KiB VRAM budget")
    parser.add_argument("--gs-lightmap-content-audit", action="store_true", help="A261D exact per-batch lightmap identity and page audit")
    parser.add_argument("--gs-lightmap-stream-reuse", action="store_true", help="A260L reuse consecutive byte-identical streamed lightmaps")
    parser.add_argument("--gs-water-near-fallback", action="store_true", help="A259N retain Software for visible water inside native near plane")
    parser.add_argument("--gs-world-upload-chain", action="store_true", help="A258C prepend pending world geometry to texture DMA chains")
    parser.add_argument("--pacing-audit", action="store_true", help="A257P coarse host filtering and presentation wait timing")
    parser.add_argument("--gs-world-batch-packets", action="store_true", help="A256B coalesce adjacent native world pairs across faces")
    parser.add_argument("--gs-world-clip-reuse", action="store_true", help="A255C reuse native BSP visibility clipping during capture")
    parser.add_argument("--world-stage-audit", action="store_true", help="A254D exclusive world preparation, geometry and submission timings")
    parser.add_argument("--gs-lightmap-upload-once", action="store_true", help="A253L validate staged lightmaps without redundant residency upload")
    parser.add_argument("--gs-upload-audit", action="store_true", help="A252T per-class texture uploads and preparation timings")
    parser.add_argument("--gs-wide-texture-slot", action="store_true", help="A251W one bounded 512x128 base-texture lane")
    parser.add_argument("--hall-resource-audit", action="store_true", help="A250R retain resource preflight cause across hall recovery")
    parser.add_argument("--gs-native-sky", action="store_true", help="A249S bounded native sky polygons with animated ray sampling")
    parser.add_argument("--gs-unsupported-face-cull", action="store_true", help="A248C reject sky/background only after proving frustum presence")
    parser.add_argument("--native-world-vertex-limit", action="store_true", help="A240V use native GS vertex capacity for ordinary BSP capture")
    parser.add_argument("--native-brush-polygons", action="store_true", help="A236B capture native brush polygons with a PVS entity inventory before world capture")
    parser.add_argument("--world-surface-profile", action="store_true", help="A239S split internal ordinary-surface rejection sites")
    parser.add_argument("--world-force-profile", action="store_true", help="A238F split first world failure and capacity/force overlap")
    parser.add_argument("--world-cost-profile", action="store_true", help="A237D classify late world rejection and direct/recovery frame costs")
    parser.add_argument("--gs-world-packet-batch", action="store_true", help="A213B coalesce paired world material/geometry AD packets")
    parser.add_argument("--gs-overlay-origin-fix", action="store_true", help="A212O reset screen-space GS origins before overlays and clears")
    parser.add_argument("--gs-alias-texel-center", action="store_true", help="A211U sample MDL skin texel centres in direct GS alias passes")
    parser.add_argument("--gs-world-zero-span-faces", action="store_true", help="A210V retain frustum-visible BSP faces even without Software pixel spans")
    parser.add_argument("--gs-lightmap-coverage-probe", action="store_true", help="A209C magenta coverage background in LIGHTMAP and NO-GUN")
    parser.add_argument("--gs-turbulent-full-polygons", action="store_true", help="A208W water on the same clipped GS polygon grid and depth as opaque BSP")
    parser.add_argument("--gs-world-subpixel-guard", action="store_true", help="A207G one-subpixel full-polygon coverage guard, with EXACT comparison")
    parser.add_argument("--gs-world-near-polygons", action="store_true", help="A206N use clipped full GS polygons instead of integer Software spans near the camera")
    parser.add_argument("--gs-world-tjunction-mesh", action="store_true", help="A205J split BSP T-junction edges and preserve them with an interior triangle fan")
    parser.add_argument("--gs-texture-transfer-tail", action="store_true", help="A204T complete non-qword-sized GS image uploads")
    parser.add_argument("--gs-glquake-polygon-planes", action="store_true", help="A203Q exact BSP coverage and common Software planes at rounded GS XY")
    parser.add_argument("--gs-glquake-span-planes", action="store_true", help="A202P derive near-span lightmap planes from the same raw STQ basis")
    parser.add_argument("--scan-summary", action="store_true", help="A181S scan and colour detail on A174B")
    parser.add_argument("--cache-summary", action="store_true", help="A182C surface-cache reuse and build detail")
    parser.add_argument("--gs-lazy-value-filter", action="store_true", help="A176V filter low-value lazy surfaces")
    parser.add_argument("--gs-lazy-edge4", action="store_true", help="A175E four-pixel lazy edges and partial blocks")
    parser.add_argument("--lazy-reject-profile", action="store_true", help="A174B lazy eligibility counters")
    parser.add_argument("--gs-lazy-block16", action="store_true", help="A174B specialize full-block mask checks")
    parser.add_argument("--gs-lazy-skip-project", action="store_true", help="A173P defer projection of skipped blocks")
    parser.add_argument("--gs-lazy-mask-fill", action="store_true", help="A172M bulk-fill lazy mask interiors")
    parser.add_argument("--gs-lazy-row-index", action="store_true", help="A171I index lazy spans by row")
    parser.add_argument("--lazy-profile", action="store_true", help="A170L lazy colour diagnostics")
    parser.add_argument(
        "--color-profile",
        action="store_true",
        help="split Software colour timers by surface type in A169C",
    )
    parser.add_argument(
        "--scan-profile",
        action="store_true",
        help="aggregate existing scan/surface timers for A169C demo1",
    )
    parser.add_argument(
        "--gs-profile",
        action="store_true",
        help="detailed presentation timings for the A168B demo1 benchmark",
    )
    parser.add_argument(
        "--gs-world-lazy-color",
        action="store_true",
        help="omit Software texel writes for ordinary world interiors with fallback replay (A170L)",
    )
    parser.add_argument(
        "--gs-turbulent-reuse",
        action="store_true",
        help="reuse two generated turbulent RGBA tiles within each frame (A169C)",
    )
    parser.add_argument(
        "--gs-turbulent-batch",
        action="store_true",
        help="batch exact turbulent strips in DMA packets (A168B)",
    )
    parser.add_argument(
        "--gs-turbulent-spans",
        action="store_true",
        help="use exact BSP spans for GS turbulent coverage (A167S)",
    )
    parser.add_argument(
        "--gs-alias-fused-walk",
        action="store_true",
        help="capture unclipped world aliases during the Software triangle walk (A165F)",
    )
    parser.add_argument(
        "--gs-alias-reuse-cull",
        action="store_true",
        help="reuse GS face rejection to skip redundant per-triangle Software calls (A164R)",
    )
    parser.add_argument(
        "--gs-alias-local-steps",
        action="store_true",
        help="snapshot immutable alias raster steps outside the pixel loop (A163L)",
    )
    parser.add_argument(
        "--gs-alias-span-mask-bounds",
        action="store_true",
        help="update exact alias mask bounds once per span (A162S)",
    )
    parser.add_argument(
        "--gs-alias-packet-batch",
        action="store_true",
        help="extend bounded AD DMA batches to world alias models (A161B)",
    )
    parser.add_argument(
        "--gs-viewmodel-packet-batch",
        action="store_true",
        help="batch weapon triangles into bounded AD DMA packets (A160B)",
    )
    parser.add_argument(
        "--gs-viewmodel-preflight",
        action="store_true",
        help="skip Software weapon rasterization after full GS capture (A159P)",
    )
    parser.add_argument(
        "--gs-viewmodel-single-color",
        action="store_true",
        help="use complete GS weapon colour without Software underlay or stencil (A158G)",
    )
    parser.add_argument(
        "--gs-viewmodel-memory-budget",
        action="store_true",
        help="reserve EE memory for full-frame weapon capture (A157M)",
    )
    parser.add_argument(
        "--gs-viewmodel-full-capture",
        action="store_true",
        help="capture the full weapon mask and stream it in GS tiles (A156F)",
    )
    parser.add_argument(
        "--gs-viewmodel-clipped-capture",
        action="store_true",
        help="capture clipped weapon occluders on Software-depth frames (A155C)",
    )
    parser.add_argument(
        "--gs-viewmodel-visibility-mask",
        action="store_true",
        help=(
            "constrain final direct GS viewmodel colour to the exact opaque "
            "pixel mask produced by Quake's Software viewmodel"
        ),
    )
    parser.add_argument(
        "--gs-lightmap-aligned-stage",
        action="store_true",
        help=(
            "qword-align every staged GS world lightmap payload before its "
            "GIF DMA REF upload"
        ),
    )
    parser.add_argument(
        "--gs-lightmap-draw-stream",
        action="store_true",
        help=(
            "upload each preflighted world lightmap to one fixed GS slot "
            "immediately before drawing its surface"
        ),
    )
    parser.add_argument(
        "--gs-lightmap-linear",
        action="store_true",
        help=(
            "linearly filter the GS world lightmap while retaining nearest "
            "sampling for indexed base textures"
        ),
    )
    parser.add_argument(
        "--gs-lightmap-probe",
        action="store_true",
        help="blend one static lightmap over the largest GS world-batch surface",
    )
    parser.add_argument(
        "--gs-lightmap-batch",
        action="store_true",
        help="blend static lightmaps over every eligible GS world-batch surface",
    )
    parser.add_argument(
        "--gs-lightmap-cache",
        action="store_true",
        help="cache and blend static lightmaps for the GS world batch",
    )
    parser.add_argument(
        "--gs-dynamic-lightmaps",
        action="store_true",
        help="rebuild dynamic GS lightmaps while retaining the static cache",
    )
    parser.add_argument(
        "--gs-alias-probe",
        action="store_true",
        help="capture projected alias triangles in a bounded GS-ready probe buffer",
    )
    parser.add_argument(
        "--gs-alias-direct",
        action="store_true",
        help="draw captured alias triangles directly through GS as a flat-colour test",
    )
    parser.add_argument(
        "--gs-alias-world-xyoffset",
        action="store_true",
        help=(
            "submit direct alias vertices in the same GS 12.4 coordinate "
            "space and XYOFFSET as world depth polygons"
        ),
    )
    parser.add_argument(
        "--gs-alias-software-occlusion-fallback",
        action="store_true",
        help=(
            "keep frames containing world alias models in the authoritative "
            "Software colour/depth path until shared GS occlusion is exact"
        ),
    )
    parser.add_argument(
        "--gs-software-depth-upload",
        action="store_true",
        help=(
            "upload Quake's authoritative Software Z buffer as GS Z32 before "
            "drawing direct alias models"
        ),
    )
    parser.add_argument(
        "--gs-software-depth-zero-probe",
        action="store_true",
        help=(
            "diagnose the Software-to-GS depth path by uploading an all-zero "
            "Z32 image before direct alias models"
        ),
    )
    parser.add_argument(
        "--gs-software-depth-native-z16",
        action="store_true",
        help=(
            "upload Quake's native 16-bit inverse-Z buffer without numeric "
            "conversion and use the same scale for direct alias models"
        ),
    )
    parser.add_argument(
        "--gs-software-depth-gs-present",
        action="store_true",
        help=(
            "keep a validated GS world presentable while Software edges "
            "produce authoritative depth for direct alias models"
        ),
    )
    parser.add_argument(
        "--gs-software-depth-view-height",
        action="store_true",
        help=(
            "upload authoritative Software depth only through the 3D view "
            "instead of transferring the final HUD rows"
        ),
    )
    parser.add_argument(
        "--gs-world-software-underlay",
        action="store_true",
        help=(
            "retain exact Software BSP colour beneath GS world polygons on "
            "frames which already render Software depth for alias occlusion"
        ),
    )
    parser.add_argument(
        "--gs-alias-lighting-fix",
        action="store_true",
        help=(
            "modulate direct alias skins by Quake's 64-level per-vertex "
            "lighting instead of drawing them as unlit decals"
        ),
    )
    parser.add_argument(
        "--gs-alias-atomic-ownership",
        action="store_true",
        help=(
            "give only fully accepted alias models exclusive GS ownership; "
            "clipped models remain wholly software-owned"
        ),
    )
    parser.add_argument(
        "--gs-alias-write-mask-fix",
        action="store_true",
        help=(
            "track actual Software alias pixel writes so atomic fallback "
            "overlays do not develop holes when colours match the old buffer"
        ),
    )
    parser.add_argument(
        "--gs-viewmodel-hybrid-fix",
        action="store_true",
        help=(
            "retain clipped first-person weapon triangles in the isolated "
            "Software overlay while GS owns the accepted remainder"
        ),
    )
    parser.add_argument(
        "--gs-viewmodel-overlay-sparse",
        action="store_true",
        help=(
            "build the clipped Software view-model overlay only from exact "
            "alias rasterizer writes"
        ),
    )
    parser.add_argument(
        "--gs-alias-clipped-hybrid-fix",
        action="store_true",
        help=(
            "retain GS ownership for accepted CPU-clipped triangles of "
            "near-camera world alias models"
        ),
    )
    parser.add_argument(
        "--gs-entity-overlay-sparse",
        action="store_true",
        help=(
            "build the Software alias fallback overlay only from exact "
            "rasterizer writes instead of comparing the complete framebuffer"
        ),
    )
    parser.add_argument(
        "--gs-sprite-direct",
        action="store_true",
        help="draw captured sprite polygons directly through GS",
    )
    parser.add_argument(
        "--gs-sprite-overlay-atomic-fix",
        action="store_true",
        help=(
            "reject direct frames that mix GS sprites with depthless "
            "Software entity-overlay fragments"
        ),
    )
    parser.add_argument(
        "--gs-particle-direct",
        action="store_true",
        help="draw software-projected particles directly through GS",
    )
    parser.add_argument(
        "--gs-particle-direct-frame-fix",
        action="store_true",
        help=(
            "use shared GS depth for particles on direct-world frames and "
            "reject frames whose particle capture is incomplete"
        ),
    )
    parser.add_argument(
        "--gs-viewmodel-direct",
        action="store_true",
        help="draw the captured first-person weapon directly through GS",
    )
    parser.add_argument(
        "--gs-turbulent-direct",
        action="store_true",
        help="draw animated turbulent world surfaces directly through GS",
    )
    parser.add_argument(
        "--gs-turbulent-depth-fix",
        action="store_true",
        help=(
            "capture clipped direct-polygon water/lava and occlude it with "
            "the complete GS world depth buffer"
        ),
    )
    parser.add_argument(
        "--gs-turbulent-st-rebase",
        action="store_true",
        help=(
            "rebase turbulent texture coordinates to a local repeat origin "
            "and reject unsafe GS coordinate ranges atomically"
        ),
    )
    parser.add_argument(
        "--gs-turbulent-packet-fix",
        action="store_true",
        help=(
            "declare the complete turbulent GS state packet so GIF remains "
            "synchronised before triangle submission"
        ),
    )
    parser.add_argument(
        "--gs-turbulent-rgba-texture",
        action="store_true",
        help=(
            "upload turbulent tiles to an isolated RGBA32 texture instead "
            "of reusing the indexed alias-model VRAM and CLUT"
        ),
    )
    parser.add_argument(
        "--gs-turbulent-software-fallback",
        action="store_true",
        help=(
            "keep frames containing visible water, lava or portals in the "
            "validated Software path instead of retrying direct ownership"
        ),
    )
    parser.add_argument(
        "--gs-exclusive-ownership",
        action="store_true",
        help=(
            "give successfully captured GS sprites and particles exclusive "
            "ownership; unstable alias models remain software-owned"
        ),
    )
    parser.add_argument(
        "--jobs",
        type=int,
        default=max(1, os.cpu_count() or 1),
        help="parallel compiler processes",
    )
    parser.add_argument(
        "--clean",
        action="store_true",
        help="remove the selected build directory before compiling",
    )
    return parser.parse_args()


def executable(directory: Path, name: str) -> Path:
    suffix = ".exe" if os.name == "nt" else ""
    candidate = directory / f"{name}{suffix}"
    if not candidate.is_file():
        raise FileNotFoundError(f"required tool not found: {candidate}")
    return candidate


def find_ps2dev() -> Path:
    configured = os.environ.get("PS2DEV")
    candidates = [Path(configured)] if configured else []
    candidates.append(ROOT / ".cache" / "ps2dev")
    for candidate in candidates:
        if (candidate / "ps2sdk").is_dir() and (candidate / "ee").is_dir():
            return candidate.resolve()
    raise FileNotFoundError(
        "PS2DEV was not found. Set PS2DEV or run tools/bootstrap_ps2dev.py."
    )


def run(command: list[str], env: dict[str, str]) -> None:
    display = " ".join(command)
    print(f"+ {display}", flush=True)
    subprocess.run(command, cwd=ROOT, env=env, check=True)


def main() -> int:
    args = parse_args()
    if args.water_queue_ab and not (args.demo1_benchmark and args.scene_bench and
                                    args.benchmark_demo == 2 and args.gs_native_sky and
                                    args.gs_turbulent_full_polygons and args.benchmark_no_vsync):
        raise ValueError("--water-queue-ab requires the uncapped demo2 scene benchmark with native water")
    if args.water_queue_64 and (not args.gs_turbulent_full_polygons or args.water_queue_ab):
        raise ValueError("--water-queue-64 requires full native water polygons and a fixed queue")
    if args.demo_gate_profile and (args.water_queue_ab != 64 or not args.start_hall_audit):
        raise ValueError("--demo-gate-profile requires the water 192/64 benchmark and hall audit")
    if args.demo_warp_profile and not args.demo_gate_profile:
        raise ValueError("--demo-warp-profile requires --demo-gate-profile")
    if args.demo_warp_gs_ab and not (args.demo_warp_profile and args.gs_alias_direct):
        raise ValueError("--demo-warp-gs-ab requires underwater profiling and native alias textures")
    if args.gs_warp_gameplay and not (args.water_queue_64 and args.gs_alias_direct and
                                     args.gs_exclusive_ownership and not args.scene_bench):
        raise ValueError("--gs-warp-gameplay requires the 64-surface native gameplay profile")
    if args.gs_warp_native and not (args.gs_warp_gameplay and args.world_scan_bypass and
                                    args.gs_native_world_z32 and args.video == "ntsc"):
        raise ValueError("--gs-warp-native requires the NTSC native gameplay profile with Z32")
    if args.visual_test and not (args.gs_warp_gameplay and args.video == "ntsc" and
                                 args.internal_width == 640 and not args.scene_bench and
                                 not args.demo1_benchmark):
        raise ValueError("--visual-test requires 640-wide NTSC warp gameplay")
    if args.benchmark_demo != 1 and not (args.demo1_benchmark and args.scene_bench):
        raise ValueError("--benchmark-demo requires --demo1-benchmark and --scene-bench")
    ps2dev = find_ps2dev()
    ps2sdk = ps2dev / "ps2sdk"
    tool_bin = ps2dev / "ee" / "bin"
    sdk_bin = ps2sdk / "bin"

    compiler = executable(tool_bin, "mips64r5900el-ps2-elf-gcc")
    bin2c = executable(sdk_bin, "bin2c")
    packer = executable(ps2dev / "bin", "ps2-packer")

    env = os.environ.copy()
    env["PS2DEV"] = str(ps2dev)
    env["PS2SDK"] = str(ps2sdk)
    env["GSKIT"] = str(ps2dev / "gsKit")
    path_entries = [
        ps2dev / "bin",
        tool_bin,
        ps2dev / "iop" / "bin",
        ps2dev / "dvp" / "bin",
        sdk_bin,
    ]
    env["PATH"] = os.pathsep.join(map(str, path_entries)) + os.pathsep + env["PATH"]

    build_profile = args.video
    if args.renderer != "software":
        build_profile = f"{build_profile}-{args.renderer}"
    if args.internal_width != 640:
        build_profile = f"{build_profile}-{args.internal_width}"
    if args.metrics:
        build_profile = f"{build_profile}-metrics"
    if args.gs_texture_probe:
        build_profile = f"{build_profile}-texture-probe"
    if args.gs_world_probe:
        build_profile = f"{build_profile}-world-probe"
    if args.gs_world_batch:
        build_profile = f"{build_profile}-world-batch"
    if args.gs_world_color_compare:
        build_profile = f"{build_profile}-world-color-compare"
    if args.gs_world_color:
        build_profile = f"{build_profile}-world-color"
    if args.gs_brush_diagnostics:
        build_profile = f"{build_profile}-brush-diagnostics"
    if args.gs_brush_capture:
        build_profile = f"{build_profile}-brush-capture"
    if args.gs_brush_color_compare:
        build_profile = f"{build_profile}-brush-color-compare"
    if args.gs_npot_resample and not args.gs_brush_surface_cache:
        build_profile = f"{build_profile}-npot"
    if args.gs_brush_span_guard and not args.gs_brush_span_clip:
        # Keep generated paths below Windows' legacy MAX_PATH limit.
        build_profile = f"{build_profile}-bspan"
    if args.gs_brush_span_clip and not args.gs_brush_software_stq:
        build_profile = f"{build_profile}-bclip"
    if args.gs_brush_software_stq and not args.gs_brush_all_spans:
        build_profile = f"{build_profile}-bstq"
    if (args.gs_brush_all_spans and not args.gs_brush_affine_st
            and not args.gs_brush_surface_cache):
        build_profile = f"{build_profile}-ball"
    if args.gs_brush_occlusion_prefill:
        build_profile = f"{build_profile}-brush-depth-prefill"
    if (args.gs_brush_base_only and not args.gs_brush_affine_st
            and not args.gs_brush_surface_cache):
        build_profile = f"{build_profile}-bbase"
    if args.gs_brush_affine_st:
        build_profile = f"{build_profile}-bast"
    if args.gs_brush_surface_cache and not args.gs_brush_stable_cache_key:
        build_profile = f"{build_profile}-bcache"
    if args.gs_brush_stable_cache_key:
        build_profile = f"{build_profile}-bkey"
    if args.gs_world_base_only and not args.gs_world_surface_cache:
        build_profile = f"{build_profile}-wbase"
    if args.gs_world_surface_cache and not args.gs_world_surface_defer:
        build_profile = f"{build_profile}-wcache"
    if args.gs_world_surface_atlas:
        # Keep generated paths below Windows' legacy MAX_PATH limit.
        build_profile = f"{build_profile}-watlas"
    elif args.gs_world_surface_defer:
        # Keep generated paths below Windows' legacy MAX_PATH limit.
        build_profile = f"{build_profile}-wdef"
    if args.gs_software_color_defer:
        build_profile = f"{build_profile}-cdef"
    if args.gs_near_color_guard:
        build_profile = f"{build_profile}-nguard"
    if (args.gs_lightmap_aligned_stage and not args.gs_lightmap_draw_stream
            and not args.gs_lightmap_linear
            and not args.gs_world_surface_cache):
        build_profile = f"{build_profile}-lmalign"
    if args.gs_lightmap_draw_stream:
        # Keep generated paths below Windows' legacy MAX_PATH limit.
        build_profile = f"{build_profile}-lms"
    if args.gs_lightmap_linear:
        build_profile = f"{build_profile}-lmlin"
    if args.gs_lightmap_probe:
        build_profile = f"{build_profile}-lightmap-probe"
    if args.gs_lightmap_batch:
        build_profile = f"{build_profile}-lightmap-batch"
    if args.gs_lightmap_cache:
        build_profile = f"{build_profile}-lightmap-cache"
    if args.gs_dynamic_lightmaps:
        build_profile = f"{build_profile}-dynamic-lightmaps"
    if args.gs_alias_probe:
        build_profile = f"{build_profile}-alias-probe"
    if args.gs_alias_direct:
        build_profile = f"{build_profile}-alias-direct"
    if args.gs_alias_world_xyoffset:
        build_profile = f"{build_profile}-alias-world-xyoffset"
    if args.gs_alias_software_occlusion_fallback:
        build_profile = f"{build_profile}-alias-software-occlusion"
    if args.gs_software_depth_upload:
        build_profile = f"{build_profile}-software-depth-upload"
    if args.gs_software_depth_zero_probe:
        build_profile = f"{build_profile}-software-depth-zero-probe"
    if args.gs_software_depth_native_z16:
        build_profile = f"{build_profile}-software-depth-native-z16"
    if args.gs_software_depth_gs_present:
        build_profile = f"{build_profile}-software-depth-gs-present"
    if args.gs_software_depth_view_height:
        build_profile = f"{build_profile}-software-depth-view-height"
    if args.gs_world_software_underlay:
        build_profile = f"{build_profile}-world-software-underlay"
    if args.gs_world_coverage_dilate:
        build_profile = f"{build_profile}-world-coverage-dilate"
    if args.gs_world_coverage_dilate_full:
        build_profile = f"{build_profile}-world-coverage-dilate-full"
    if args.gs_world_full_polygons:
        build_profile = f"{build_profile}-world-full-polygons"
    if args.gs_world_near_span_fallback:
        build_profile = f"{build_profile}-world-near-span-fallback"
    if args.gs_world_full_depth:
        build_profile = f"{build_profile}-world-full-depth"
    if args.gs_native_world_depth:
        build_profile = f"{build_profile}-native-world-depth"
    if args.gs_native_world_no_software_z:
        build_profile = f"{build_profile}-native-world-no-software-z"
    if args.gs_native_world_z32:
        build_profile = f"{build_profile}-native-world-z32"
    if args.gs_world_dilated_depth_plane:
        build_profile = f"{build_profile}-world-dilated-depth-plane"
    if args.gs_alias_subpixel_xy:
        build_profile = f"{build_profile}-alias-subpixel-xy"
    if args.gs_alias_software_overlay:
        build_profile = f"{build_profile}-alias-software-overlay"
    if args.gs_viewmodel_software_overlay:
        build_profile = f"{build_profile}-viewmodel-software-overlay"
    if args.gs_alias_visibility_mask:
        build_profile = f"{build_profile}-alias-visibility-mask"
    if args.gs_viewmodel_gs_color:
        build_profile = f"{build_profile}-viewmodel-gs-color"
    if args.gs_viewmodel_visibility_mask:
        build_profile = f"{build_profile}-viewmodel-visibility-mask"
    if args.gs_alias_lighting_fix:
        build_profile = f"{build_profile}-alias-light"
    if args.gs_alias_atomic_ownership:
        build_profile = f"{build_profile}-alias-atomic"
    if args.gs_alias_write_mask_fix:
        build_profile = f"{build_profile}-alias-mask"
    if args.gs_viewmodel_hybrid_fix:
        build_profile = f"{build_profile}-viewmodel-hybrid"
    if args.gs_viewmodel_overlay_sparse:
        build_profile = f"{build_profile}-viewmodel-overlay-sparse"
    if args.gs_alias_clipped_hybrid_fix:
        build_profile = f"{build_profile}-alias-clipped-hybrid"
    if args.gs_entity_overlay_sparse:
        build_profile = f"{build_profile}-entity-overlay-sparse"
    if args.gs_sprite_direct:
        build_profile = f"{build_profile}-sprite-direct"
    if args.gs_sprite_overlay_atomic_fix:
        build_profile = f"{build_profile}-sprite-overlay-atomic"
    if args.gs_particle_direct:
        build_profile = f"{build_profile}-particle-direct"
    if args.gs_particle_direct_frame_fix:
        build_profile = f"{build_profile}-particle-frame-fix"
    if args.gs_viewmodel_direct:
        build_profile = f"{build_profile}-viewmodel-direct"
    if args.gs_turbulent_direct:
        build_profile = f"{build_profile}-turbulent-direct"
    if args.gs_turbulent_depth_fix:
        build_profile = f"{build_profile}-turbulent-depth"
    if args.gs_turbulent_st_rebase:
        build_profile = f"{build_profile}-turbulent-st"
    if args.gs_turbulent_packet_fix:
        build_profile = f"{build_profile}-turbulent-packet"
    if args.gs_turbulent_rgba_texture:
        build_profile = f"{build_profile}-turbulent-rgba"
    if args.gs_turbulent_software_fallback:
        build_profile = f"{build_profile}-turbulent-software"
    if args.gs_exclusive_ownership:
        build_profile = f"{build_profile}-exclusive"
    if args.span_block != 16:
        build_profile = f"{build_profile}-span{args.span_block}"
    if args.gs_world_lazy_color:
        build_profile = f"{args.video}-gs-a170l-{args.internal_width}" + ("-lazy-detail" if args.lazy_profile else "")
        if args.gs_lazy_row_index:
            build_profile = build_profile.replace("a170l", "a171i")
        if args.gs_lazy_mask_fill:
            build_profile = build_profile.replace("a171i", "a172m")
        if args.gs_lazy_skip_project:
            build_profile = build_profile.replace("a172m", "a173p")
        if args.gs_lazy_block16:
            build_profile = build_profile.replace("a173p", "a174b")
        if args.gs_lazy_edge4:
            build_profile = build_profile.replace("a174b", "a175e")
        if args.gs_lazy_value_filter:
            build_profile = build_profile.replace("a175e", "a176v")
        if args.gs_lazy_full_only:
            if args.gs_lazy_value_filter:
                build_profile = build_profile.replace("a176v", "a177f")
            else:
                build_profile = build_profile.replace("a175e", "a178n")
        if args.gs_lazy_value_tune:
            build_profile = build_profile.replace("a177f", "a179t")
        if args.frame_summary:
            build_profile = build_profile.replace("a174b", "a180f")
        if args.other_summary:
            build_profile = build_profile.replace("a180f", "a187o")
        if args.render_rest_summary:
            build_profile = build_profile.replace("a187o", "a188r")
        if args.gs_atlas_skip_lightmaps:
            build_profile = build_profile.replace("a188r", "a189l")
        if args.atlas_summary:
            build_profile = build_profile.replace("a189l", "a190a")
        if args.gs_glquake_world:
            build_profile = build_profile.replace("a180f", "a191g").replace("a174b", "a191g")
        if args.gs_glquake_shared_geometry:
            build_profile = build_profile.replace("a191g", "a192d")
        if args.gs_glquake_paired_passes:
            build_profile = build_profile.replace("a192d", "a193p")
            if args.gs_lightmap_draw_stream:
                build_profile = build_profile.replace("a193p", "a195s")
        if args.gs_glquake_exact_coverage:
            build_profile = build_profile.replace("a193p", "a194e")
        if args.gs_glquake_coverage_planes:
            build_profile = build_profile.replace("a193p", "a197r").replace("a195s", "a197r")
        if args.gs_glquake_debug:
            build_profile = build_profile.replace("a197r", "a198d")
        if args.gs_glquake_lighting:
            build_profile = build_profile.replace("a198d", "a199l")
        if args.gs_glquake_span_planes:
            build_profile = build_profile.replace("a199l", "a202p")
        if args.gs_glquake_polygon_planes:
            build_profile = build_profile.replace("a202p", "a203q")
        if args.gs_texture_transfer_tail:
            build_profile = build_profile.replace("a203q", "a204t")
        if args.gs_world_tjunction_mesh:
            build_profile = build_profile.replace("a204t", "a205j")
        if args.gs_world_near_polygons:
            build_profile = build_profile.replace("a205j", "a206n")
        if args.gs_world_subpixel_guard:
            build_profile = build_profile.replace("a206n", "a207g")
        if args.gs_turbulent_full_polygons:
            build_profile = build_profile.replace("a206n", "a208w").replace("a207g", "a208w")
        if args.gs_lightmap_coverage_probe:
            build_profile = build_profile.replace("a208w", "a209c")
        if args.gs_world_zero_span_faces:
            build_profile = build_profile.replace("a209c", "a210v")
        if args.gs_alias_texel_center:
            build_profile = build_profile.replace("a209c", "a211u").replace("a210v", "a211u")
        if args.gs_overlay_origin_fix:
            build_profile = build_profile.replace("a209c", "a212o").replace("a211u", "a212o")
        if args.gs_world_packet_batch:
            build_profile = build_profile.replace("a212o", "a213b")
        if args.gs_world_full_color_defer:
            build_profile = build_profile.replace("a213b", "a214f").replace("a212o", "a214f")
        if args.world_defer_profile:
            build_profile = build_profile.replace("a214f", "a215d")
        if args.gs_world_large_journal:
            build_profile = build_profile.replace("a214f", "a216j").replace("a215d", "a216j")
        if args.scan_work_profile:
            build_profile = build_profile.replace("a216j", "a217s")
        if args.edge_work_profile:
            build_profile = build_profile.replace("a217s", "a218e")
        if args.span_fast_walk:
            build_profile = build_profile.replace("a216j", "a219s").replace("a217s", "a219s").replace("a218e", "a219s")
        if args.alias_integer_edges:
            build_profile = build_profile.replace("a219s", "a220d")
        if args.entity_work_profile:
            build_profile = build_profile.replace("a220d", "a221e")
        if args.alias_mask_batch:
            build_profile = build_profile.replace("a220d", "a222m").replace("a221e", "a222m")
        if args.entity_mask_word_scan:
            build_profile = build_profile.replace("a220d", "a223s").replace("a221e", "a223s")
        if args.gs_sync_profile and not args.native_gs_profile:
            build_profile = build_profile.replace("a220d", "a224d")
        if args.alias_model_reuse:
            build_profile = build_profile.replace("a220d", "a225r")
        if args.alias_span_unroll4:
            build_profile = build_profile.replace("a225r", "a226u")
        if args.alias_z_prefix_skip:
            build_profile = build_profile.replace("a225r", "a227z")
        if args.alias_native_depth_audit:
            build_profile = build_profile.replace("a225r", "a228n")
        if args.alias_defer_raster:
            build_profile = build_profile.replace("a228n", "a229h")
        if args.alias_defer_detail:
            build_profile = build_profile.replace("a229h", "a230b")
        if args.particle_defer_raster:
            build_profile = build_profile.replace("a229h", "a231p")
        if args.sprite_defer_raster:
            build_profile = build_profile.replace("a231p", "a232s")
        if args.world_depth_profile:
            build_profile = build_profile.replace("a232s", "a233z")
        if args.world_depth_defer:
            build_profile = build_profile.replace("a232s", "a234z")
        if args.world_scan_bypass:
            build_profile = build_profile.replace("a234z", "a235b")
        if args.native_brush_polygons:
            build_profile = build_profile.replace("a235b", "a236b")
        if args.world_cost_profile:
            build_profile = build_profile.replace("a236b", "a237d")
        if args.world_force_profile:
            build_profile = build_profile.replace("a237d", "a238f")
        if args.world_surface_profile:
            build_profile = build_profile.replace("a238f", "a239s")
        if args.native_world_vertex_limit:
            for previous in ("a236b", "a237d", "a238f", "a239s"):
                build_profile = build_profile.replace(previous, "a240v")
        if args.world_single_pass:
            build_profile = build_profile.replace("a240v", "a241s")
        if args.native_stage_profile:
            build_profile = build_profile.replace("a241s", "a242p")
        if args.native_gs_profile:
            build_profile = build_profile.replace("a241s", "a243g")
        if args.gs_world_group_index:
            for previous in ("a241s", "a242p", "a243g"):
                build_profile = build_profile.replace(previous, "a244g")
        if args.gs_world_pair_geometry_reuse:
            for previous in ("a241s", "a242p", "a243g", "a244g"):
                build_profile = build_profile.replace(previous, "a245r")
        if args.gs_world_packet_direct:
            build_profile = build_profile.replace("a245r", "a246p")
        if args.start_hall_audit:
            build_profile = build_profile.replace("a246p", "a247h")
        if args.gs_unsupported_face_cull:
            for previous in ("a246p", "a247h"):
                build_profile = build_profile.replace(previous, "a248c")
        if args.gs_native_sky:
            build_profile = build_profile.replace("a248c", "a249s")
        if args.hall_resource_audit:
            build_profile = build_profile.replace("a249s", "a250r")
        if args.gs_wide_texture_slot:
            build_profile = build_profile.replace("a250r", "a251w")
        if args.gs_upload_audit:
            build_profile = build_profile.replace("a251w", "a252t")
        if args.gs_lightmap_upload_once:
            build_profile = build_profile.replace("a252t", "a253l-audit") if args.gs_upload_audit else build_profile.replace("a251w", "a253l")
        if args.world_stage_audit:
            build_profile = build_profile.replace("a253l-audit", "a254d")
        if args.gs_world_clip_reuse:
            build_profile = build_profile.replace("a253l", "a255c").replace("a254d", "a255c-audit")
        if args.gs_world_batch_packets:
            build_profile = build_profile.replace("a255c", "a256b")
        if args.pacing_audit:
            build_profile = build_profile.replace("a256b", "a257p")
        if args.gs_world_upload_chain:
            build_profile = build_profile.replace("a256b", "a258c")
        if args.gs_water_near_fallback:
            build_profile = build_profile.replace("a258c", "a259n")
        if args.gs_lightmap_stream_reuse:
            build_profile = build_profile.replace("a259n", "a260l")
        if args.gs_lightmap_content_audit:
            build_profile = build_profile.replace("a260l", "a261d")
        if args.gs_lightmap_pages:
            build_profile = build_profile.replace("a260l", "a262p")
        if args.gs_lightmap_pages_fast:
            build_profile = build_profile.replace("a262p", "a264f")
        if args.gs_lightmap_page_residency:
            build_profile = build_profile.replace("a264f", "a265r")
        if args.gs_page_audit:
            build_profile = build_profile.replace("a265r", "a266d").replace("a264f", "a264f-page-audit").replace("a262p", "a263d")
        if args.gs_world_rest_audit:
            build_profile = build_profile.replace("a266d", "a267d")
        if args.gs_world_material_audit:
            build_profile = build_profile.replace("a267d", "a268d")
        if args.gs_cache_prep_audit:
            build_profile = build_profile.replace("a266d", "a269d")
        if args.gs_npot_shift_resample:
            build_profile = build_profile.replace("a265r", "a270s")
        if args.gs_npot_row_resample:
            build_profile = build_profile.replace("a270s", "a271r")
        if args.gs_refresh_upload_once:
            build_profile = build_profile.replace("a270s", "a272f")
        if args.gs_world_cache_protect:
            build_profile = build_profile.replace("a272f", "a273p")
        if args.scan_summary:
            build_profile = build_profile.replace("a174b", "a181s")
        if args.cache_summary:
            build_profile = build_profile.replace("a174b", "a182c")
    elif args.gs_turbulent_reuse:
        build_profile = f"{args.video}-gs-a169c-{args.internal_width}"
    elif args.gs_turbulent_batch:
        build_profile = f"{args.video}-gs-a168b-{args.internal_width}"
    elif args.gs_turbulent_spans:
        build_profile = f"{args.video}-gs-a167s-{args.internal_width}"
    elif args.gs_turbulent_rgba_texture and args.gs_alias_fused_walk:
        build_profile = f"{args.video}-gs-a166w-{args.internal_width}"
    elif args.gs_alias_fused_walk:
        build_profile = f"{args.video}-gs-a165f-{args.internal_width}"
    elif args.gs_alias_reuse_cull:
        build_profile = f"{args.video}-gs-a164r-{args.internal_width}"
    elif args.gs_alias_local_steps:
        build_profile = f"{args.video}-gs-a163l-{args.internal_width}"
    elif args.gs_alias_span_mask_bounds:
        build_profile = f"{args.video}-gs-a162s-{args.internal_width}"
    elif args.gs_alias_packet_batch:
        build_profile = f"{args.video}-gs-a161b-{args.internal_width}"
    elif args.gs_viewmodel_packet_batch:
        build_profile = f"{args.video}-gs-a160b-{args.internal_width}"
    elif args.gs_viewmodel_preflight:
        build_profile = f"{args.video}-gs-a159p-{args.internal_width}"
    elif args.gs_viewmodel_single_color:
        build_profile = f"{args.video}-gs-a158g-{args.internal_width}"
    elif args.gs_viewmodel_memory_budget:
        build_profile = f"{args.video}-gs-a157m-{args.internal_width}"
    elif args.gs_viewmodel_full_capture:
        build_profile = f"{args.video}-gs-a156f-{args.internal_width}"
    elif args.gs_viewmodel_clipped_capture:
        build_profile = f"{args.video}-gs-a155c-{args.internal_width}"
    elif args.gs_viewmodel_visibility_mask:
        build_profile = f"{args.video}-gs-a154v-{args.internal_width}"
    elif args.gs_viewmodel_gs_color:
        build_profile = f"{args.video}-gs-a153v-{args.internal_width}"
    elif args.gs_alias_visibility_mask:
        build_profile = f"{args.video}-gs-a152m-{args.internal_width}"
    elif (args.gs_world_software_underlay and
            args.gs_world_near_span_fallback and
            args.gs_viewmodel_software_overlay):
        build_profile = f"{args.video}-gs-a151u-{args.internal_width}"
    elif (args.gs_world_near_span_fallback and
            args.gs_viewmodel_software_overlay):
        build_profile = f"{args.video}-gs-a150n-{args.internal_width}"
    elif (args.gs_viewmodel_software_overlay and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a149w-{args.internal_width}"
    elif (args.gs_alias_software_overlay and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a148o-{args.internal_width}"
    elif (args.gs_alias_subpixel_xy and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a147s-{args.internal_width}"
    elif (args.gs_world_dilated_depth_plane and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a146p-{args.internal_width}"
    elif (args.gs_native_world_z32 and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a145z-{args.internal_width}"
    elif (args.gs_native_world_no_software_z and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a144s-{args.internal_width}"
    elif (args.gs_native_world_depth and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a143z-{args.internal_width}"
    elif (args.gs_world_full_depth and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a142g-{args.internal_width}"
    elif (args.gs_world_full_polygons and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a141p-{args.internal_width}"
    elif (args.gs_world_coverage_dilate_full and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a140d-{args.internal_width}"
    elif (args.gs_world_coverage_dilate and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a139d-{args.internal_width}"
    elif (args.gs_world_software_underlay and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a138u-{args.internal_width}"
    elif (args.gs_world_subpixel_round and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a137r-{args.internal_width}"
    elif (args.gs_software_depth_view_height and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a136h-{args.internal_width}"
    elif (args.gs_software_depth_gs_present and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a135g-{args.internal_width}"
    elif (args.gs_software_depth_native_z16 and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a134n-{args.internal_width}"
    elif (args.gs_software_depth_zero_probe and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a1330-{args.internal_width}"
    elif (args.gs_software_depth_upload and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a132m-{args.internal_width}"
    elif (args.gs_alias_software_occlusion_fallback and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a131s-{args.internal_width}"
    elif (args.gs_alias_world_xyoffset and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a130x-{args.internal_width}"
    elif (args.gs_brush_occlusion_prefill and
            args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a129d-{args.internal_width}"
    elif (args.gs_brush_depth_bias and args.gs_viewmodel_overlay_sparse):
        build_profile = f"{args.video}-gs-a128o-{args.internal_width}"
    elif args.gs_viewmodel_overlay_sparse:
        build_profile = f"{args.video}-gs-a127v-{args.internal_width}"
    elif args.gs_entity_overlay_sparse:
        build_profile = f"{args.video}-gs-a126e-{args.internal_width}"
    elif args.gs_sprite_overlay_atomic_fix:
        build_profile = f"{args.video}-gs-a125s-{args.internal_width}"
    elif args.gs_particle_direct_frame_fix:
        build_profile = f"{args.video}-gs-a124p-{args.internal_width}"
    elif args.gs_turbulent_software_fallback:
        build_profile = f"{args.video}-gs-a123s-{args.internal_width}"
    elif args.gs_turbulent_rgba_texture:
        build_profile = f"{args.video}-gs-a122h-{args.internal_width}"
    elif args.gs_turbulent_packet_fix:
        build_profile = f"{args.video}-gs-a121g-{args.internal_width}"
    elif args.gs_turbulent_st_rebase:
        build_profile = f"{args.video}-gs-a120r-{args.internal_width}"
    elif args.gs_turbulent_depth_fix:
        build_profile = f"{args.video}-gs-a119t-{args.internal_width}"
    elif args.gs_alias_clipped_hybrid_fix:
        build_profile = f"{args.video}-gs-a118c-{args.internal_width}"
    elif args.gs_viewmodel_hybrid_fix:
        build_profile = f"{args.video}-gs-a117v-{args.internal_width}"
    elif args.gs_alias_write_mask_fix:
        build_profile = f"{args.video}-gs-a116m-{args.internal_width}"
    elif args.gs_alias_atomic_ownership:
        build_profile = f"{args.video}-gs-a115a-{args.internal_width}"
    elif args.gs_alias_lighting_fix:
        build_profile = f"{args.video}-gs-a114l-{args.internal_width}"
    elif args.gs_world_atlas_region_clamp:
        build_profile = f"{args.video}-gs-a113f-{args.internal_width}"
    elif args.gs_world_cache_highcolor:
        build_profile = f"{args.video}-gs-a111r-{args.internal_width}"
    elif args.gs_world_cache_flatlight:
        build_profile = f"{args.video}-gs-a107l-{args.internal_width}"
    elif args.gs_world_cache_fullbright:
        build_profile = f"{args.video}-gs-a106u-{args.internal_width}"
    elif args.gs_world_flat_shade:
        build_profile = f"{args.video}-gs-a105f-{args.internal_width}"
    elif args.gs_world_packet_expanded:
        build_profile = f"{args.video}-gs-a104p-{args.internal_width}"
    elif args.gs_world_affine_st:
        build_profile = f"{args.video}-gs-a103a-{args.internal_width}"
    elif args.gs_brush_depth_bias:
        build_profile = f"{args.video}-gs-a102b-{args.internal_width}"
    elif args.gs_world_gequal:
        build_profile = f"{args.video}-gs-a101e-{args.internal_width}"
    elif args.gs_world_z32:
        build_profile = f"{args.video}-gs-a100z-{args.internal_width}"
    elif args.gs_surface_truecolor_atlas:
        build_profile = f"{args.video}-gs-a99c-{args.internal_width}"
    elif args.gs_surface_light_dither:
        build_profile = f"{args.video}-gs-a98d-{args.internal_width}"
    elif args.gs_direct_disable_dlights:
        build_profile = f"{args.video}-gs-a97n-{args.internal_width}"
    elif args.gs_direct_dynamic_lights:
        build_profile = f"{args.video}-gs-a96d-{args.internal_width}"
    elif args.gs_direct_effects_fix:
        build_profile = f"{args.video}-gs-a95s-{args.internal_width}"
    elif args.gs_direct_poly_world and args.gs_viewmodel_direct:
        build_profile = f"{args.video}-gs-a94e-{args.internal_width}"
    elif args.gs_direct_poly_world:
        build_profile = f"{args.video}-gs-a93p-{args.internal_width}"
    elif args.gs_span_color_ownership:
        build_profile = f"{args.video}-gs-a92o-{args.internal_width}"
    elif args.gs_near_color_guard and not args.gs_software_color_defer:
        build_profile = f"{args.video}-gs-a91w-{args.internal_width}"
    elif args.gs_near_color_guard:
        build_profile = f"{args.video}-gs-a89d-{args.internal_width}"
    elif args.gs_software_color_defer:
        # The full diagnostic option set exceeds legacy Windows MAX_PATH.
        build_profile = f"{args.video}-gs-a76c-{args.internal_width}"
    if args.water_queue_64 or args.scene_bench:
        if args.water_queue_64:
            scene_profile = "a306w" if args.a306w else "a304w" if args.gs_warp_native else "a303w" if args.gs_warp_gameplay else "a297w"
        elif args.demo_warp_gs_ab:
            scene_profile = "a299u"
        elif args.demo_warp_profile:
            scene_profile = "a298u"
        elif args.demo_gate_profile:
            scene_profile = "a297g"
        elif args.water_queue_ab:
            scene_profile = "a296q" if args.water_queue_ab == 64 else "a295q"
        else:
            scene_profile = "a294w" if args.demo1_benchmark else "a291v"
        build_profile = f"{args.video}-gs-{scene_profile}-{args.internal_width}"
    if args.demo1_benchmark:
        build_profile += "-demo1-bench"
        if args.benchmark_demo != 1:
            build_profile += f"-d{args.benchmark_demo}"
    if args.benchmark_no_vsync:
        build_profile += "-no-vsync"
    if args.surface_cache_local_draw:
        build_profile += "-cache-local"
    if args.surface_cache_unroll4:
        build_profile += "-unroll4"
    if args.ent_profile:
        build_profile += "-ent-profile"
    if args.ent_profile_detail:
        build_profile += "-detail"
    if args.frame_profile:
        build_profile += "-frame-profile"
    if args.gs_profile:
        build_profile += "-gs-detail"
        if args.native_gs_profile:
            build_profile += "-sync" if args.gs_sync_profile else "-passes"
    if args.scan_profile:
        build_profile += "-scan-detail"
    if args.color_profile:
        build_profile += "-colour"
    if args.lazy_reject_profile:
        build_profile += "-eligibility"
    if args.visual_test:
        build_profile += "-visual"
    if args.demo2_throughput:
        if not args.visual_test:
            raise ValueError("--demo2-throughput requires --visual-test")
        build_profile += "-demo2"
    if args.a306w and not (args.gs_warp_native and args.gs_water_near_fallback):
        raise ValueError("--a306w requires native warp and water safety checks")
    if args.demo2_checkpoints:
        if not args.demo2_throughput or args.a305p:
            raise ValueError("Checkpoints require a separate unprofiled DEMO2 replay")
        build_profile += "-checkpoints"
    if args.lift_test:
        if not (args.visual_test and args.bsp_float) or args.demo2_throughput:
            raise ValueError("--lift-test requires --visual-test --bsp-float without throughput")
        build_profile += "-lift"
    if args.ramp_test:
        if not args.lift_test: raise ValueError("--ramp-test needs --lift-test")
        build_profile += "-ramp"
    if args.bsp_float:
        if not args.a306w:
            raise ValueError("--bsp-float requires A306W")
        build_profile += "-bspfloat"
    if args.lift_depth:
        if not (args.bsp_float and args.native_brush_polygons and args.gs_glquake_polygon_planes):
            raise ValueError("--lift-depth requires BSP float and native brush/world planes")
        build_profile += "-liftdepth"
    if args.hud_options:
        if not (args.lift_depth and args.metrics):
            raise ValueError("--hud-options requires --lift-depth and --metrics")
        build_profile += "-hud"
    if args.a307p:
        if not (args.a306w and args.demo2_throughput) or args.demo2_checkpoints or args.a305p:
            raise ValueError("--a307p requires a separate A306W DEMO2 throughput run")
        build_profile += "-a307p"
    if args.a311p:
        if not (args.hud_options and args.demo2_throughput) or args.a305p:
            raise ValueError("--a311p requires A310H throughput, optionally with --a307p")
        build_profile += "-a311p"
    if args.a312c:
        if not (args.hud_options and args.gs_world_clip_reuse):
            raise ValueError("--a312c requires A310H and world clip reuse")
        build_profile += "-a312c"
    if args.a313b:
        if not (args.a312c and args.gs_npot_shift_resample and args.surface_cache_local_draw):
            raise ValueError("--a313b requires A312C, shift resampling and local surface drawing")
        build_profile += "-a313b"
    if args.a314p:
        if not (args.a313b and args.particle_defer_raster):
            raise ValueError("--a314p requires A313B and deferred particles")
        build_profile += "-a314p"
    if args.a315b:
        if not args.a314p:
            raise ValueError("--a315b requires A314P")
        build_profile += "-a315b"
    if args.a316l:
        if not (args.a315b and args.gs_lightmap_pages):
            raise ValueError("--a316l requires A315B and lightmap pages")
        build_profile += "-a316l"
    if args.a317w:
        if not (args.a316l and args.gs_world_pair_geometry_reuse and args.gs_world_packet_direct and args.world_single_pass):
            raise ValueError("--a317w requires A316L with single-pass direct paired packets")
        build_profile += "-a317w"
    if args.a318b:
        if not (args.a317w and args.gs_world_clip_reuse):
            raise ValueError("--a318b requires A317W with world clip reuse")
        build_profile += "-a318b"
    if args.a319b:
        if not (args.a318b and args.native_brush_polygons):
            raise ValueError("--a319b requires A318B with native brush polygons")
        build_profile += "-a319b"
    if args.a320g:
        if not (args.a319b and args.gs_lightmap_pages_fast) or args.gs_world_dilated_depth_plane:
            raise ValueError("--a320g requires A319B fast pages without separate dilated depth")
        build_profile += "-a320g"
    if args.a321r:
        if not (args.a320g and args.gs_world_surface_defer and args.gs_lightmap_upload_once and args.gs_wide_texture_slot):
            raise ValueError("--a321r requires A320G with deferred base textures and streamed lightmaps")
        build_profile += "-a321r"
    if args.a305p:
        if not (args.demo2_throughput and args.gs_warp_native):
            raise ValueError("--a305p requires native warp DEMO2 throughput")
        build_profile += "-a305p"
    build_dir = ROOT / "build" / build_profile
    object_dir = build_dir / "obj"
    generated_dir = build_dir / "generated"
    if args.clean and build_dir.exists():
        shutil.rmtree(build_dir)
    object_dir.mkdir(parents=True, exist_ok=True)
    generated_dir.mkdir(parents=True, exist_ok=True)

    generated_sources: list[Path] = []
    irx_dir = ps2sdk / "iop" / "irx"
    for label, filename in IRX_MODULES.items():
        output = generated_dir / f"{label}.c"
        run([str(bin2c), str(irx_dir / filename), str(output), label], env)
        generated_sources.append(output)

    sources = [SOURCE_DIR / item for item in BASE_SOURCES]
    if args.visual_test:
        sources.append(SOURCE_DIR / "ps2_visual_test.c")
    if args.renderer == "gs":
        sources.append(SOURCE_DIR / "ps2_gs_mesh.c")
    if args.sound:
        sources.extend(SOURCE_DIR / item for item in SOUND_SOURCES)
    else:
        sources.append(SOURCE_DIR / "snd_null.c")
    sources.extend(generated_sources)

    common_flags = [
        "-std=gnu17",
        "-D_EE",
        "-DNEWLIB_PORT_AWARE",
        f"-D{VIDEO_DEFINES[args.video]}",
        f"-DPS2_INTERNAL_WIDTH={args.internal_width}",
        f"-DPS2_SPAN_BLOCK={args.span_block}",
        "-D_IOPRESET",
        "-Dstricmp=strcasecmp",
        "-G0",
        "-O2",
        "-fcommon",
        "-gdwarf-2",
        "-Wall",
        "-Wno-unused-but-set-variable",
        "-Wno-unused-variable",
        "-Wno-unused-function",
        f"-I{SOURCE_DIR}",
        f"-I{ps2sdk / 'ee' / 'include'}",
        f"-I{ps2sdk / 'common' / 'include'}",
    ]
    if args.sound:
        common_flags.extend(
            [
                "-D_SOUND",
                "-DSDL",
                f"-I{ps2sdk / 'ports' / 'include' / 'SDL'}",
            ]
        )
    if args.metrics:
        common_flags.append("-DPS2_DIAGNOSTIC_METRICS")
    if args.renderer == "gs":
        common_flags.append("-DPS2_EXPERIMENTAL_GS")
    if args.gs_texture_probe:
        if args.renderer != "gs":
            raise ValueError("--gs-texture-probe requires --renderer gs")
        common_flags.append("-DPS2_GS_TEXTURE_PROBE")
    if args.gs_world_probe:
        if args.renderer != "gs":
            raise ValueError("--gs-world-probe requires --renderer gs")
        common_flags.append("-DPS2_GS_WORLD_PROBE")
    if args.gs_world_batch:
        if args.renderer != "gs":
            raise ValueError("--gs-world-batch requires --renderer gs")
        if args.gs_world_probe:
            raise ValueError("--gs-world-batch cannot be combined with --gs-world-probe")
        common_flags.append("-DPS2_GS_WORLD_BATCH")
    if args.gs_world_color_compare and args.gs_world_color:
        raise ValueError(
            "--gs-world-color-compare and --gs-world-color are separate "
            "audit/promotion profiles"
        )
    if args.gs_world_color_compare or args.gs_world_color:
        world_color_option = (
            "--gs-world-color" if args.gs_world_color
            else "--gs-world-color-compare"
        )
        if not args.gs_world_batch:
            raise ValueError(f"{world_color_option} requires --gs-world-batch")
        if not args.gs_lightmap_cache:
            raise ValueError(f"{world_color_option} requires --gs-lightmap-cache")
        common_flags.append("-DPS2_GS_WORLD_COLOR_COMPARE")
        if args.gs_world_color:
            common_flags.append("-DPS2_GS_WORLD_COLOR_VALIDATED")
    if args.gs_brush_diagnostics:
        if not args.gs_world_color:
            raise ValueError("--gs-brush-diagnostics requires --gs-world-color")
        common_flags.append("-DPS2_GS_BRUSH_DIAGNOSTICS")
    if args.gs_brush_capture:
        if not args.gs_brush_diagnostics:
            raise ValueError(
                "--gs-brush-capture requires --gs-brush-diagnostics"
            )
        common_flags.append("-DPS2_GS_BRUSH_CAPTURE")
    if args.gs_brush_color_compare:
        if not args.gs_brush_capture:
            raise ValueError(
                "--gs-brush-color-compare requires --gs-brush-capture"
            )
        if not args.gs_world_color:
            raise ValueError(
                "--gs-brush-color-compare requires --gs-world-color"
            )
        common_flags.append("-DPS2_GS_BRUSH_COLOR_COMPARE")
    if args.gs_npot_resample:
        if not args.gs_brush_color_compare:
            raise ValueError(
                "--gs-npot-resample requires --gs-brush-color-compare"
            )
        common_flags.append("-DPS2_GS_NPOT_RESAMPLE")
    if args.gs_brush_span_guard:
        if not args.gs_brush_color_compare:
            raise ValueError(
                "--gs-brush-span-guard requires --gs-brush-color-compare"
            )
        common_flags.append("-DPS2_GS_BRUSH_SPAN_GUARD")
    if args.gs_brush_span_clip:
        if not args.gs_brush_span_guard:
            raise ValueError(
                "--gs-brush-span-clip requires --gs-brush-span-guard"
            )
        common_flags.append("-DPS2_GS_BRUSH_SPAN_CLIP")
    if args.gs_brush_software_stq:
        if not args.gs_brush_span_clip:
            raise ValueError(
                "--gs-brush-software-stq requires --gs-brush-span-clip"
            )
        common_flags.append("-DPS2_GS_BRUSH_SOFTWARE_STQ")
    if args.gs_brush_all_spans:
        if not args.gs_brush_software_stq:
            raise ValueError(
                "--gs-brush-all-spans requires --gs-brush-software-stq"
            )
        common_flags.append("-DPS2_GS_BRUSH_ALL_SPANS")
    if args.gs_brush_occlusion_prefill:
        if not args.gs_brush_all_spans:
            raise ValueError(
                "--gs-brush-occlusion-prefill requires --gs-brush-all-spans"
            )
        if not args.gs_world_gequal:
            raise ValueError(
                "--gs-brush-occlusion-prefill requires --gs-world-gequal"
            )
        common_flags.append("-DPS2_GS_BRUSH_OCCLUSION_PREFILL")
    if args.gs_brush_base_only:
        if not args.gs_brush_all_spans:
            raise ValueError(
                "--gs-brush-base-only requires --gs-brush-all-spans"
            )
        common_flags.append("-DPS2_GS_BRUSH_BASE_ONLY")
    if args.gs_brush_affine_st:
        if not args.gs_brush_base_only:
            raise ValueError(
                "--gs-brush-affine-st requires --gs-brush-base-only"
            )
        common_flags.append("-DPS2_GS_BRUSH_AFFINE_ST")
    if args.gs_brush_surface_cache:
        if not args.gs_brush_base_only:
            raise ValueError(
                "--gs-brush-surface-cache requires --gs-brush-base-only"
            )
        if args.gs_brush_affine_st:
            raise ValueError(
                "--gs-brush-surface-cache and --gs-brush-affine-st are "
                "separate comparison profiles"
            )
        common_flags.append("-DPS2_GS_BRUSH_SURFACE_CACHE")
    if args.gs_brush_stable_cache_key:
        if not args.gs_brush_surface_cache:
            raise ValueError(
                "--gs-brush-stable-cache-key requires "
                "--gs-brush-surface-cache"
            )
        if not args.gs_npot_resample:
            raise ValueError(
                "--gs-brush-stable-cache-key requires --gs-npot-resample"
            )
        common_flags.append("-DPS2_GS_BRUSH_STABLE_CACHE_KEY")
    if args.gs_world_base_only:
        if not args.gs_world_color:
            raise ValueError(
                "--gs-world-base-only requires --gs-world-color"
            )
        common_flags.append("-DPS2_GS_WORLD_BASE_ONLY")
    if args.gs_world_surface_cache:
        if not args.gs_world_base_only:
            raise ValueError(
                "--gs-world-surface-cache requires --gs-world-base-only"
            )
        if not args.gs_brush_stable_cache_key:
            raise ValueError(
                "--gs-world-surface-cache requires "
                "--gs-brush-stable-cache-key"
            )
        common_flags.append("-DPS2_GS_WORLD_SURFACE_CACHE")
    if args.gs_world_surface_defer:
        if not args.gs_world_surface_cache:
            raise ValueError(
                "--gs-world-surface-defer requires --gs-world-surface-cache"
            )
        common_flags.append("-DPS2_GS_WORLD_SURFACE_DEFER")
    if args.gs_world_surface_atlas:
        if not args.gs_world_surface_defer:
            raise ValueError(
                "--gs-world-surface-atlas requires --gs-world-surface-defer"
            )
        common_flags.append("-DPS2_GS_WORLD_SURFACE_ATLAS")
    if args.gs_software_color_defer:
        if not args.gs_world_surface_atlas:
            raise ValueError(
                "--gs-software-color-defer requires "
                "--gs-world-surface-atlas"
            )
        common_flags.append("-DPS2_GS_SOFTWARE_COLOR_DEFER")
    if args.gs_near_color_guard:
        common_flags.append("-DPS2_GS_NEAR_COLOR_GUARD")
    if args.gs_span_color_ownership:
        if not args.gs_near_color_guard:
            raise ValueError(
                "--gs-span-color-ownership requires --gs-near-color-guard"
            )
        if not args.gs_brush_span_clip:
            raise ValueError(
                "--gs-span-color-ownership requires --gs-brush-span-clip"
            )
        if args.gs_software_color_defer:
            raise ValueError(
                "--gs-span-color-ownership cannot use Software colour defer"
            )
        common_flags.append("-DPS2_GS_SPAN_COLOR_OWNERSHIP")
    if args.gs_direct_poly_world:
        if not args.gs_span_color_ownership:
            raise ValueError(
                "--gs-direct-poly-world requires --gs-span-color-ownership"
            )
        common_flags.append("-DPS2_GS_DIRECT_POLY_WORLD")
    if args.gs_direct_effects_fix:
        if not args.gs_direct_poly_world:
            raise ValueError(
                "--gs-direct-effects-fix requires --gs-direct-poly-world"
            )
        if not args.gs_sprite_direct:
            raise ValueError(
                "--gs-direct-effects-fix requires --gs-sprite-direct"
            )
        if not args.gs_world_surface_atlas:
            raise ValueError(
                "--gs-direct-effects-fix requires --gs-world-surface-atlas"
            )
        common_flags.append("-DPS2_GS_DIRECT_EFFECTS_FIX")
    if args.gs_direct_dynamic_lights:
        if not args.gs_direct_effects_fix:
            raise ValueError(
                "--gs-direct-dynamic-lights requires --gs-direct-effects-fix"
            )
        if not args.gs_dynamic_lightmaps:
            raise ValueError(
                "--gs-direct-dynamic-lights requires --gs-dynamic-lightmaps"
            )
        common_flags.append("-DPS2_GS_DIRECT_DYNAMIC_LIGHTS")
    if args.gs_direct_disable_dlights:
        if not args.gs_direct_effects_fix:
            raise ValueError(
                "--gs-direct-disable-dlights requires --gs-direct-effects-fix"
            )
        if args.gs_direct_dynamic_lights:
            raise ValueError(
                "--gs-direct-disable-dlights cannot use "
                "--gs-direct-dynamic-lights"
            )
        common_flags.append("-DPS2_GS_DIRECT_DISABLE_DLIGHTS")
    if args.gs_surface_light_dither:
        if not args.gs_direct_disable_dlights:
            raise ValueError(
                "--gs-surface-light-dither requires "
                "--gs-direct-disable-dlights"
            )
        if not args.gs_world_surface_cache:
            raise ValueError(
                "--gs-surface-light-dither requires --gs-world-surface-cache"
            )
        common_flags.append("-DPS2_GS_SURFACE_LIGHT_DITHER")
    if args.gs_surface_truecolor_atlas:
        if not args.gs_direct_disable_dlights:
            raise ValueError(
                "--gs-surface-truecolor-atlas requires "
                "--gs-direct-disable-dlights"
            )
        if not args.gs_world_surface_atlas:
            raise ValueError(
                "--gs-surface-truecolor-atlas requires "
                "--gs-world-surface-atlas"
            )
        if args.gs_surface_light_dither:
            raise ValueError(
                "--gs-surface-truecolor-atlas cannot use "
                "--gs-surface-light-dither"
            )
        common_flags.append("-DPS2_GS_SURFACE_TRUECOLOR_ATLAS")
    if args.gs_world_z32:
        if not args.gs_direct_disable_dlights:
            raise ValueError(
                "--gs-world-z32 requires --gs-direct-disable-dlights"
            )
        if args.gs_surface_light_dither or args.gs_surface_truecolor_atlas:
            raise ValueError(
                "--gs-world-z32 must use the sharp A97N surface atlas"
            )
        common_flags.append("-DPS2_GS_WORLD_Z32")
    if args.gs_world_gequal:
        if not args.gs_world_z32:
            raise ValueError("--gs-world-gequal requires --gs-world-z32")
        common_flags.append("-DPS2_GS_WORLD_GEQUAL")
    if args.gs_brush_depth_bias:
        if not args.gs_world_gequal:
            raise ValueError(
                "--gs-brush-depth-bias requires --gs-world-gequal"
            )
        common_flags.append("-DPS2_GS_BRUSH_DEPTH_BIAS")
    if args.gs_world_affine_st:
        if not args.gs_world_surface_atlas:
            raise ValueError(
                "--gs-world-affine-st requires --gs-world-surface-atlas"
            )
        if not args.gs_world_z32:
            raise ValueError("--gs-world-affine-st requires --gs-world-z32")
        common_flags.append("-DPS2_GS_WORLD_AFFINE_ST")
    if args.gs_world_packet_expanded:
        if not args.gs_direct_poly_world:
            raise ValueError(
                "--gs-world-packet-expanded requires --gs-direct-poly-world"
            )
        common_flags.append("-DPS2_GS_WORLD_PACKET_EXPANDED")
    if args.gs_world_flat_shade:
        if not args.gs_world_packet_expanded:
            raise ValueError(
                "--gs-world-flat-shade requires --gs-world-packet-expanded"
            )
        common_flags.append("-DPS2_GS_WORLD_FLAT_SHADE")
    if args.gs_world_cache_fullbright:
        if not args.gs_world_packet_expanded:
            raise ValueError(
                "--gs-world-cache-fullbright requires "
                "--gs-world-packet-expanded"
            )
        if args.gs_world_flat_shade:
            raise ValueError(
                "--gs-world-cache-fullbright cannot use --gs-world-flat-shade"
            )
        common_flags.append("-DPS2_GS_WORLD_CACHE_FULLBRIGHT")
    if args.gs_world_cache_flatlight:
        if not args.gs_world_packet_expanded:
            raise ValueError(
                "--gs-world-cache-flatlight requires "
                "--gs-world-packet-expanded"
            )
        if args.gs_world_flat_shade or args.gs_world_cache_fullbright:
            raise ValueError(
                "--gs-world-cache-flatlight cannot use flat-shade or "
                "cache-fullbright"
            )
        common_flags.append("-DPS2_GS_WORLD_CACHE_FLATLIGHT")
    if args.gs_world_cache_highcolor:
        if not args.gs_world_packet_expanded or not args.gs_world_surface_atlas:
            raise ValueError(
                "--gs-world-cache-highcolor requires packet-expanded and "
                "world-surface-atlas"
            )
        if (args.gs_world_flat_shade or args.gs_world_cache_fullbright or
                args.gs_world_cache_flatlight or
                args.gs_surface_truecolor_atlas):
            raise ValueError(
                "--gs-world-cache-highcolor conflicts with other cache "
                "diagnostic formats"
            )
        common_flags.append("-DPS2_GS_WORLD_CACHE_HIGHCOLOR")
    if args.gs_world_atlas_region_clamp:
        if not args.gs_world_surface_atlas:
            raise ValueError(
                "--gs-world-atlas-region-clamp requires "
                "--gs-world-surface-atlas"
            )
        common_flags.append("-DPS2_GS_WORLD_ATLAS_REGION_CLAMP")
    if args.gs_lightmap_aligned_stage:
        if not args.gs_world_color:
            raise ValueError(
                "--gs-lightmap-aligned-stage requires --gs-world-color"
            )
        if not args.gs_lightmap_cache:
            raise ValueError(
                "--gs-lightmap-aligned-stage requires --gs-lightmap-cache"
            )
        if args.gs_world_base_only and not args.gs_world_surface_cache:
            raise ValueError(
                "--gs-lightmap-aligned-stage cannot be tested with "
                "--gs-world-base-only unless world surface-cache payloads "
                "replace the final lightmap draw"
            )
        common_flags.append("-DPS2_GS_LIGHTMAP_ALIGNED_STAGE")
    if args.gs_lightmap_draw_stream:
        if not args.gs_lightmap_aligned_stage:
            raise ValueError(
                "--gs-lightmap-draw-stream requires "
                "--gs-lightmap-aligned-stage"
            )
        common_flags.append("-DPS2_GS_LIGHTMAP_DRAW_STREAM")
    if args.gs_lightmap_linear:
        if not args.gs_lightmap_aligned_stage:
            raise ValueError(
                "--gs-lightmap-linear requires --gs-lightmap-aligned-stage"
            )
        if args.gs_lightmap_draw_stream:
            raise ValueError(
                "--gs-lightmap-linear and --gs-lightmap-draw-stream are "
                "separate comparison profiles"
            )
        common_flags.append("-DPS2_GS_LIGHTMAP_LINEAR")
    if args.gs_lightmap_probe:
        if not args.gs_world_batch:
            raise ValueError("--gs-lightmap-probe requires --gs-world-batch")
        common_flags.append("-DPS2_GS_LIGHTMAP_PROBE")
    if args.gs_lightmap_batch:
        if not args.gs_world_batch:
            raise ValueError("--gs-lightmap-batch requires --gs-world-batch")
        if args.gs_lightmap_probe:
            raise ValueError(
                "--gs-lightmap-batch cannot be combined with --gs-lightmap-probe"
            )
        common_flags.append("-DPS2_GS_LIGHTMAP_BATCH")
    if args.gs_lightmap_cache:
        if not args.gs_world_batch:
            raise ValueError("--gs-lightmap-cache requires --gs-world-batch")
        if args.gs_lightmap_probe or args.gs_lightmap_batch:
            raise ValueError(
                "--gs-lightmap-cache cannot be combined with another lightmap profile"
            )
        common_flags.append("-DPS2_GS_LIGHTMAP_CACHE")
    if args.gs_dynamic_lightmaps:
        if not args.gs_lightmap_cache:
            raise ValueError("--gs-dynamic-lightmaps requires --gs-lightmap-cache")
        common_flags.append("-DPS2_GS_DYNAMIC_LIGHTMAPS")
    if args.gs_alias_probe:
        if args.renderer != "gs":
            raise ValueError("--gs-alias-probe requires --renderer gs")
        common_flags.append("-DPS2_GS_ALIAS_PROBE")
    if args.gs_alias_direct:
        if args.renderer != "gs":
            raise ValueError("--gs-alias-direct requires --renderer gs")
        if not args.gs_world_batch:
            raise ValueError("--gs-alias-direct requires --gs-world-batch")
        common_flags.append("-DPS2_GS_ALIAS_PROBE")
        common_flags.append("-DPS2_GS_ALIAS_DIRECT")
    if args.gs_alias_world_xyoffset:
        if not args.gs_alias_direct:
            raise ValueError(
                "--gs-alias-world-xyoffset requires --gs-alias-direct"
            )
        common_flags.append("-DPS2_GS_ALIAS_WORLD_XYOFFSET")
    if args.gs_alias_software_occlusion_fallback:
        if not args.gs_alias_direct:
            raise ValueError(
                "--gs-alias-software-occlusion-fallback requires "
                "--gs-alias-direct"
            )
        common_flags.append("-DPS2_GS_ALIAS_SOFTWARE_OCCLUSION_FALLBACK")
    if args.gs_software_depth_upload:
        if not args.gs_alias_software_occlusion_fallback:
            raise ValueError(
                "--gs-software-depth-upload requires "
                "--gs-alias-software-occlusion-fallback"
            )
        if not args.gs_world_z32 and not args.gs_software_depth_native_z16:
            raise ValueError(
                "--gs-software-depth-upload requires --gs-world-z32 or "
                "--gs-software-depth-native-z16"
            )
        common_flags.append("-DPS2_GS_SOFTWARE_DEPTH_UPLOAD")
    if args.gs_software_depth_zero_probe:
        if not args.gs_software_depth_upload:
            raise ValueError(
                "--gs-software-depth-zero-probe requires "
                "--gs-software-depth-upload"
            )
        common_flags.append("-DPS2_GS_SOFTWARE_DEPTH_ZERO_PROBE")
    if args.gs_software_depth_native_z16:
        if not args.gs_software_depth_upload:
            raise ValueError(
                "--gs-software-depth-native-z16 requires "
                "--gs-software-depth-upload"
            )
        if args.gs_world_z32:
            raise ValueError(
                "--gs-software-depth-native-z16 is incompatible with "
                "--gs-world-z32"
            )
        if args.gs_software_depth_zero_probe:
            raise ValueError(
                "--gs-software-depth-native-z16 is incompatible with "
                "--gs-software-depth-zero-probe"
            )
        common_flags.append("-DPS2_GS_SOFTWARE_DEPTH_NATIVE_Z16")
    if args.gs_software_depth_gs_present:
        if not args.gs_software_depth_native_z16:
            raise ValueError(
                "--gs-software-depth-gs-present requires "
                "--gs-software-depth-native-z16"
            )
        common_flags.append("-DPS2_GS_SOFTWARE_DEPTH_GS_PRESENT")
    if args.gs_software_depth_view_height:
        if not args.gs_software_depth_gs_present:
            raise ValueError(
                "--gs-software-depth-view-height requires "
                "--gs-software-depth-gs-present"
            )
        common_flags.append("-DPS2_GS_SOFTWARE_DEPTH_VIEW_HEIGHT")
    if args.gs_world_subpixel_round:
        if not args.gs_direct_poly_world:
            raise ValueError(
                "--gs-world-subpixel-round requires --gs-direct-poly-world"
            )
        common_flags.append("-DPS2_GS_WORLD_SUBPIXEL_ROUND")
    if args.gs_world_software_underlay:
        if not args.gs_software_depth_gs_present:
            raise ValueError(
                "--gs-world-software-underlay requires "
                "--gs-software-depth-gs-present"
            )
        common_flags.append("-DPS2_GS_WORLD_SOFTWARE_UNDERLAY")
    if args.gs_world_coverage_dilate:
        if not args.gs_world_subpixel_round:
            raise ValueError(
                "--gs-world-coverage-dilate requires "
                "--gs-world-subpixel-round"
            )
        if (args.gs_world_software_underlay and
                not args.gs_world_near_span_fallback):
            raise ValueError(
                "--gs-world-coverage-dilate is an underlay-free validation "
                "profile unless exact near-span fallback is active"
            )
        common_flags.append("-DPS2_GS_WORLD_COVERAGE_DILATE")
    if args.gs_world_coverage_dilate_full:
        if not args.gs_world_coverage_dilate:
            raise ValueError(
                "--gs-world-coverage-dilate-full requires "
                "--gs-world-coverage-dilate"
            )
        common_flags.append("-DPS2_GS_WORLD_COVERAGE_DILATE_FULL")
    if args.gs_world_full_polygons:
        if not args.gs_world_coverage_dilate_full:
            raise ValueError(
                "--gs-world-full-polygons requires "
                "--gs-world-coverage-dilate-full"
            )
        common_flags.append("-DPS2_GS_WORLD_FULL_POLYGONS")
    if args.gs_world_near_span_fallback:
        if not args.gs_world_full_polygons:
            raise ValueError(
                "--gs-world-near-span-fallback requires "
                "--gs-world-full-polygons"
            )
        if not args.gs_brush_span_clip:
            raise ValueError(
                "--gs-world-near-span-fallback requires --gs-brush-span-clip"
            )
        if not args.gs_viewmodel_software_overlay:
            raise ValueError(
                "--gs-world-near-span-fallback requires the A149W exact "
                "Software alias/viewmodel overlay"
            )
        common_flags.append("-DPS2_GS_WORLD_NEAR_SPAN_FALLBACK")
    if args.gs_world_full_depth:
        if not args.gs_world_full_polygons:
            raise ValueError(
                "--gs-world-full-depth requires --gs-world-full-polygons"
            )
        common_flags.append("-DPS2_GS_WORLD_FULL_DEPTH")
    if args.gs_native_world_depth:
        if not args.gs_world_full_depth:
            raise ValueError(
                "--gs-native-world-depth requires --gs-world-full-depth"
            )
        if not args.gs_software_depth_native_z16:
            raise ValueError(
                "--gs-native-world-depth requires "
                "--gs-software-depth-native-z16"
            )
        common_flags.append("-DPS2_GS_NATIVE_WORLD_DEPTH")
    if args.gs_native_world_no_software_z:
        if not args.gs_native_world_depth:
            raise ValueError(
                "--gs-native-world-no-software-z requires "
                "--gs-native-world-depth"
            )
        common_flags.append("-DPS2_GS_NATIVE_WORLD_NO_SOFTWARE_Z")
    if args.gs_native_world_z32:
        if not args.gs_native_world_no_software_z:
            raise ValueError(
                "--gs-native-world-z32 requires "
                "--gs-native-world-no-software-z"
            )
        common_flags.append("-DPS2_GS_NATIVE_WORLD_Z32")
    if args.gs_world_dilated_depth_plane:
        if not args.gs_native_world_z32:
            raise ValueError(
                "--gs-world-dilated-depth-plane requires "
                "--gs-native-world-z32"
            )
        if not args.gs_world_coverage_dilate:
            raise ValueError(
                "--gs-world-dilated-depth-plane requires "
                "--gs-world-coverage-dilate"
            )
        common_flags.append("-DPS2_GS_WORLD_DILATED_DEPTH_PLANE")
    if args.gs_alias_subpixel_xy:
        if not args.gs_native_world_z32:
            raise ValueError(
                "--gs-alias-subpixel-xy requires --gs-native-world-z32"
            )
        if not args.gs_alias_direct:
            raise ValueError(
                "--gs-alias-subpixel-xy requires --gs-alias-direct"
            )
        common_flags.append("-DPS2_GS_ALIAS_SUBPIXEL_XY")
    if args.gs_alias_software_overlay:
        if not args.gs_native_world_z32:
            raise ValueError(
                "--gs-alias-software-overlay requires --gs-native-world-z32"
            )
        if not args.gs_entity_overlay_sparse:
            raise ValueError(
                "--gs-alias-software-overlay requires "
                "--gs-entity-overlay-sparse"
            )
        if args.gs_alias_subpixel_xy:
            raise ValueError(
                "--gs-alias-software-overlay excludes --gs-alias-subpixel-xy"
            )
        common_flags.append("-DPS2_GS_ALIAS_SOFTWARE_OVERLAY")
    if args.gs_viewmodel_software_overlay:
        if not args.gs_alias_software_overlay:
            raise ValueError(
                "--gs-viewmodel-software-overlay requires "
                "--gs-alias-software-overlay"
            )
        if not args.gs_viewmodel_overlay_sparse:
            raise ValueError(
                "--gs-viewmodel-software-overlay requires "
                "--gs-viewmodel-overlay-sparse"
            )
        common_flags.append("-DPS2_GS_VIEWMODEL_SOFTWARE_OVERLAY")
    if args.gs_alias_visibility_mask:
        if not args.gs_alias_software_overlay:
            raise ValueError(
                "--gs-alias-visibility-mask requires "
                "--gs-alias-software-overlay"
            )
        if not args.gs_viewmodel_software_overlay:
            raise ValueError(
                "--gs-alias-visibility-mask requires the Software viewmodel"
            )
        if not args.gs_world_software_underlay:
            raise ValueError(
                "--gs-alias-visibility-mask requires "
                "--gs-world-software-underlay"
            )
        if not args.gs_alias_direct:
            raise ValueError(
                "--gs-alias-visibility-mask requires --gs-alias-direct"
            )
        common_flags.append("-DPS2_GS_ALIAS_VISIBILITY_MASK")
    if args.gs_viewmodel_gs_color:
        if not args.gs_alias_visibility_mask:
            raise ValueError(
                "--gs-viewmodel-gs-color requires "
                "--gs-alias-visibility-mask"
            )
        if not args.gs_viewmodel_direct:
            raise ValueError(
                "--gs-viewmodel-gs-color requires --gs-viewmodel-direct"
            )
        if not args.gs_viewmodel_software_overlay:
            raise ValueError(
                "--gs-viewmodel-gs-color retains the validated Software "
                "viewmodel fallback"
            )
        common_flags.append("-DPS2_GS_VIEWMODEL_GS_COLOR")
    if args.gs_alias_span_mask_bounds:
        if not (args.gs_alias_packet_batch and args.gs_entity_overlay_sparse):
            raise ValueError("--gs-alias-span-mask-bounds requires --gs-alias-packet-batch and --gs-entity-overlay-sparse")
        common_flags.append("-DPS2_GS_ALIAS_SPAN_MASK_BOUNDS")
    if args.demo1_benchmark:
        if not args.gs_alias_span_mask_bounds:
            raise ValueError("--demo1-benchmark requires the A162S/A163L profile")
        common_flags.append("-DPS2_DEMO1_BENCHMARK")
        if args.scene_bench:
            common_flags.append(f"-DPS2_BENCHMARK_DEMO={args.benchmark_demo}")
        if args.water_queue_ab:
            common_flags.append(f"-DPS2_WATER_QUEUE_AB={args.water_queue_ab}")
        if args.demo_gate_profile:
            common_flags.append("-DPS2_DEMO_GATE_PROFILE")
        if args.demo_warp_profile:
            common_flags.append("-DPS2_DEMO_WARP_PROFILE")
        if args.demo_warp_gs_ab:
            common_flags.append("-DPS2_DEMO_WARP_GS_AB")
    if args.demo_warp_gs_ab or args.gs_warp_gameplay:
        common_flags.append("-DPS2_GS_WARP")
    if args.gs_warp_native:
        common_flags.append("-DPS2_GS_WARP_NATIVE")
    if args.visual_test:
        common_flags.append("-DPS2_VISUAL_TEST")
        if args.lift_test:
            common_flags.append("-DPS2_LIFT_TEST")
    if args.ramp_test:
        common_flags.append("-DPS2_RAMP_TEST")
    if args.demo2_throughput:
        if args.demo2_checkpoints:
            common_flags.append("-DPS2_DEMO2_CHECKPOINTS")
        common_flags.extend(["-DPS2_DEMO2_THROUGHPUT", "-DPS2_BENCHMARK_NO_VSYNC"])
    if args.bsp_float:
        common_flags.append("-DPS2_BSP_FLOAT")
    if args.lift_depth:
        common_flags.append("-DPS2_GS_LIFT_DEPTH")
    if args.hud_options:
        common_flags.append("-DPS2_HUD_OPTIONS")
    if args.a307p:
        common_flags.append("-DPS2_A307P")
    if args.a311p:
        common_flags.append("-DPS2_A311P")
    if args.a312c:
        common_flags.append("-DPS2_A312C")
    if args.a313b:
        common_flags.append("-DPS2_A313B")
    if args.a314p:
        common_flags.append("-DPS2_A314P")
    if args.a315b:
        common_flags.append("-DPS2_A315B")
    if args.a316l:
        common_flags.append("-DPS2_A316L")
    if args.a317w:
        common_flags.extend(["-DPS2_A317W", "-DPS2_GS_WORLD_GROUP_INDEX"])
    if args.a318b:
        common_flags.append("-DPS2_A318B")
    if args.a319b:
        common_flags.append("-DPS2_A319B")
    if args.a320g:
        common_flags.append("-DPS2_A320G")
    if args.a321r:
        common_flags.append("-DPS2_A321R")
    if args.a305p or args.a307p:
        common_flags.append("-DPS2_A305P")
    if args.benchmark_no_vsync:
        if not args.demo1_benchmark:
            raise ValueError("--benchmark-no-vsync requires --demo1-benchmark")
        common_flags.append("-DPS2_BENCHMARK_NO_VSYNC")
    if args.surface_cache_local_draw:
        if args.gs_surface_light_dither or args.gs_world_cache_highcolor:
            raise ValueError("--surface-cache-local-draw requires the ordinary paletted cache")
        common_flags.append("-DPS2_SURFACE_CACHE_LOCAL_DRAW")
    if args.surface_cache_unroll4:
        if not args.surface_cache_local_draw:
            raise ValueError("--surface-cache-unroll4 requires --surface-cache-local-draw")
        common_flags.append("-DPS2_SURFACE_CACHE_UNROLL4")
    if args.gs_alias_reuse_cull:
        if not (args.gs_alias_local_steps and args.gs_alias_visibility_mask and args.gs_exclusive_ownership):
            raise ValueError("--gs-alias-reuse-cull requires local steps, alias visibility mask and exclusive ownership")
        common_flags.append("-DPS2_GS_ALIAS_REUSE_CULL")
    if args.gs_alias_fused_walk:
        if not (args.gs_alias_reuse_cull and args.gs_alias_atomic_ownership):
            raise ValueError("--gs-alias-fused-walk requires reuse cull and alias atomic ownership")
        common_flags.append("-DPS2_GS_ALIAS_FUSED_WALK")
    if args.frame_profile:
        if not (args.demo1_benchmark and args.gs_alias_fused_walk) or args.ent_profile:
            raise ValueError("--frame-profile requires A165F demo1 and no ENT profiler")
        if "-DPS2_DIAGNOSTIC_METRICS" not in common_flags:
            raise ValueError("--frame-profile requires diagnostic metrics")
        common_flags.append("-DPS2_FRAME_PROFILE")
    if args.color_profile:
        if not args.scan_profile:
            raise ValueError("--color-profile requires --scan-profile")
        common_flags.append("-DPS2_COLOR_PROFILE")
    if args.scan_profile:
        if not (args.frame_profile and args.gs_turbulent_reuse) or args.gs_profile:
            raise ValueError("--scan-profile requires A169C frame profile without GS detail")
        common_flags.append("-DPS2_SCAN_PROFILE")
    if args.gs_profile:
        if not (args.frame_profile and args.gs_turbulent_batch):
            raise ValueError("--gs-profile requires frame profile and turbulent batch")
        common_flags.append("-DPS2_GS_PROFILE")
    if args.ent_profile:
        if not (args.demo1_benchmark and args.gs_alias_local_steps):
            raise ValueError("--ent-profile requires --demo1-benchmark and --gs-alias-local-steps")
        common_flags.append("-DPS2_ENT_PROFILE")
    if args.ent_profile_detail:
        if not args.ent_profile:
            raise ValueError("--ent-profile-detail requires --ent-profile")
        common_flags.append("-DPS2_ENT_PROFILE_DETAIL")
    if args.gs_alias_local_steps:
        if not args.gs_alias_span_mask_bounds:
            raise ValueError("--gs-alias-local-steps requires --gs-alias-span-mask-bounds")
        common_flags.append("-DPS2_GS_ALIAS_LOCAL_STEPS")
    if args.gs_alias_packet_batch:
        if not args.gs_viewmodel_packet_batch:
            raise ValueError("--gs-alias-packet-batch requires --gs-viewmodel-packet-batch")
        common_flags.append("-DPS2_GS_ALIAS_PACKET_BATCH")
    if args.gs_viewmodel_packet_batch:
        if not args.gs_viewmodel_preflight:
            raise ValueError("--gs-viewmodel-packet-batch requires --gs-viewmodel-preflight")
        common_flags.append("-DPS2_GS_VIEWMODEL_PACKET_BATCH")
    if args.gs_viewmodel_preflight:
        if not args.gs_viewmodel_single_color:
            raise ValueError("--gs-viewmodel-preflight requires --gs-viewmodel-single-color")
        common_flags.append("-DPS2_GS_VIEWMODEL_PREFLIGHT")
    if args.gs_viewmodel_single_color:
        if not args.gs_viewmodel_memory_budget:
            raise ValueError("--gs-viewmodel-single-color requires --gs-viewmodel-memory-budget")
        if args.gs_software_color_defer:
            raise ValueError("--gs-viewmodel-single-color needs world finalization before UI composition")
        common_flags.append("-DPS2_GS_VIEWMODEL_SINGLE_COLOR")
    if args.gs_viewmodel_memory_budget:
        if not args.gs_viewmodel_full_capture:
            raise ValueError(
                "--gs-viewmodel-memory-budget requires --gs-viewmodel-full-capture"
            )
        # Sparse capture stores one index byte, one mask byte and RGBA (6 B/px).
        # Include the new 128-KiB tile staging area; round up to whole MiB.
        capture_height = {"ntsc": 224, "pal": 265, "vesa": 480}[args.video]
        old_pixels = (args.internal_width * 2 // 5) * 128
        extra_bytes = 6 * (args.internal_width * capture_height - old_pixels) + 128 * 1024
        if args.gs_viewmodel_single_color and not args.gs_viewmodel_preflight:
            extra_bytes += args.internal_width * capture_height  # before-weapon snapshot
        reserve = ((extra_bytes + (1 << 20) - 1) // (1 << 20)) * (1 << 20)
        common_flags.append(f"-DPS2_GS_VIEWMODEL_HEAP_RESERVE={reserve}")
    if args.gs_viewmodel_full_capture:
        if not (args.gs_viewmodel_clipped_capture and args.gs_viewmodel_overlay_sparse):
            raise ValueError(
                "--gs-viewmodel-full-capture requires "
                "--gs-viewmodel-clipped-capture and --gs-viewmodel-overlay-sparse"
            )
        common_flags.append("-DPS2_GS_VIEWMODEL_FULL_CAPTURE")
    if args.gs_viewmodel_clipped_capture:
        if not args.gs_viewmodel_visibility_mask:
            raise ValueError(
                "--gs-viewmodel-clipped-capture requires "
                "--gs-viewmodel-visibility-mask"
            )
        common_flags.append("-DPS2_GS_VIEWMODEL_CLIPPED_CAPTURE")
    if args.gs_viewmodel_visibility_mask:
        if not args.gs_viewmodel_gs_color:
            raise ValueError(
                "--gs-viewmodel-visibility-mask requires "
                "--gs-viewmodel-gs-color"
            )
        if not args.gs_alias_visibility_mask:
            raise ValueError(
                "--gs-viewmodel-visibility-mask requires "
                "--gs-alias-visibility-mask"
            )
        common_flags.append("-DPS2_GS_VIEWMODEL_VISIBILITY_MASK")
    if args.gs_alias_lighting_fix:
        if not args.gs_alias_direct:
            raise ValueError("--gs-alias-lighting-fix requires --gs-alias-direct")
        common_flags.append("-DPS2_GS_ALIAS_LIGHTING_FIX")
    if args.gs_alias_atomic_ownership:
        if not args.gs_alias_lighting_fix:
            raise ValueError(
                "--gs-alias-atomic-ownership requires --gs-alias-lighting-fix"
            )
        if not args.gs_exclusive_ownership:
            raise ValueError(
                "--gs-alias-atomic-ownership requires --gs-exclusive-ownership"
            )
        common_flags.append("-DPS2_GS_ALIAS_ATOMIC_OWNERSHIP")
    if args.gs_alias_write_mask_fix:
        if not args.gs_alias_atomic_ownership:
            raise ValueError(
                "--gs-alias-write-mask-fix requires --gs-alias-atomic-ownership"
            )
        common_flags.append("-DPS2_GS_ALIAS_WRITE_MASK")
    if args.gs_viewmodel_hybrid_fix:
        if not args.gs_alias_write_mask_fix or not args.gs_viewmodel_direct:
            raise ValueError(
                "--gs-viewmodel-hybrid-fix requires "
                "--gs-alias-write-mask-fix and --gs-viewmodel-direct"
            )
        common_flags.append("-DPS2_GS_VIEWMODEL_HYBRID_FIX")
    if args.gs_viewmodel_overlay_sparse:
        if not (args.gs_viewmodel_hybrid_fix and
                args.gs_entity_overlay_sparse):
            raise ValueError(
                "--gs-viewmodel-overlay-sparse requires "
                "--gs-viewmodel-hybrid-fix and --gs-entity-overlay-sparse"
            )
        common_flags.append("-DPS2_GS_VIEWMODEL_OVERLAY_SPARSE")
    if args.gs_alias_clipped_hybrid_fix:
        if not args.gs_viewmodel_hybrid_fix:
            raise ValueError(
                "--gs-alias-clipped-hybrid-fix requires "
                "--gs-viewmodel-hybrid-fix"
            )
        common_flags.append("-DPS2_GS_ALIAS_CLIPPED_HYBRID_FIX")
    if args.gs_entity_overlay_sparse:
        if not (args.gs_alias_clipped_hybrid_fix and
                args.gs_sprite_overlay_atomic_fix and
                args.gs_alias_write_mask_fix):
            raise ValueError(
                "--gs-entity-overlay-sparse requires "
                "--gs-alias-clipped-hybrid-fix, "
                "--gs-sprite-overlay-atomic-fix and --gs-alias-write-mask-fix"
            )
        common_flags.append("-DPS2_GS_ENTITY_OVERLAY_SPARSE")
    if args.gs_sprite_direct:
        if not args.gs_alias_direct:
            raise ValueError("--gs-sprite-direct requires --gs-alias-direct")
        common_flags.append("-DPS2_GS_SPRITE_DIRECT")
    if args.gs_sprite_overlay_atomic_fix:
        if not (args.gs_sprite_direct and args.gs_particle_direct_frame_fix and
                args.gs_alias_clipped_hybrid_fix and
                args.gs_exclusive_ownership):
            raise ValueError(
                "--gs-sprite-overlay-atomic-fix requires --gs-sprite-direct, "
                "--gs-particle-direct-frame-fix, --gs-alias-clipped-hybrid-fix "
                "and --gs-exclusive-ownership"
            )
        common_flags.append("-DPS2_GS_SPRITE_OVERLAY_ATOMIC_FIX")
    if args.gs_particle_direct:
        if not args.gs_alias_direct:
            raise ValueError("--gs-particle-direct requires --gs-alias-direct")
        common_flags.append("-DPS2_GS_PARTICLE_DIRECT")
    if args.gs_particle_direct_frame_fix:
        if not (args.gs_particle_direct and args.gs_direct_poly_world and
                args.gs_exclusive_ownership):
            raise ValueError(
                "--gs-particle-direct-frame-fix requires --gs-particle-direct, "
                "--gs-direct-poly-world and --gs-exclusive-ownership"
            )
        common_flags.append("-DPS2_GS_PARTICLE_DIRECT_FRAME_FIX")
    if args.gs_viewmodel_direct:
        if not args.gs_alias_direct:
            raise ValueError("--gs-viewmodel-direct requires --gs-alias-direct")
        common_flags.append("-DPS2_GS_VIEWMODEL_DIRECT")
    if args.gs_turbulent_direct:
        if not args.gs_alias_direct:
            raise ValueError("--gs-turbulent-direct requires --gs-alias-direct")
        common_flags.append("-DPS2_GS_TURBULENT_DIRECT")
    if args.gs_turbulent_depth_fix:
        if not args.gs_turbulent_direct or not args.gs_direct_poly_world:
            raise ValueError(
                "--gs-turbulent-depth-fix requires --gs-turbulent-direct "
                "and --gs-direct-poly-world"
            )
        common_flags.append("-DPS2_GS_TURBULENT_DEPTH_FIX")
    if args.gs_turbulent_st_rebase:
        if not args.gs_turbulent_depth_fix:
            raise ValueError(
                "--gs-turbulent-st-rebase requires --gs-turbulent-depth-fix"
            )
        common_flags.append("-DPS2_GS_TURBULENT_ST_REBASE")
    if args.gs_turbulent_packet_fix:
        if not args.gs_turbulent_st_rebase:
            raise ValueError(
                "--gs-turbulent-packet-fix requires --gs-turbulent-st-rebase"
            )
        common_flags.append("-DPS2_GS_TURBULENT_PACKET_FIX")
    if args.gs_world_lazy_color:
        if not (args.gs_turbulent_reuse and args.gs_world_software_underlay and args.gs_alias_span_mask_bounds) or args.gs_software_color_defer:
            raise ValueError("--gs-world-lazy-color requires A169C underlay/masks and no old colour defer")
        if args.span_block != 16:
            raise ValueError("--gs-world-lazy-color requires --span-block 16")
        common_flags.append("-DPS2_GS_WORLD_LAZY_COLOR")
    if args.gs_lazy_row_index:
        if not args.gs_world_lazy_color:
            raise ValueError("--gs-lazy-row-index requires --gs-world-lazy-color")
        common_flags.append("-DPS2_GS_LAZY_ROW_INDEX")
    if args.gs_lazy_mask_fill:
        if not args.gs_lazy_row_index:
            raise ValueError("--gs-lazy-mask-fill requires --gs-lazy-row-index")
        common_flags.append("-DPS2_GS_LAZY_MASK_FILL")
    if args.gs_lazy_skip_project:
        if not args.gs_lazy_mask_fill:
            raise ValueError("--gs-lazy-skip-project requires --gs-lazy-mask-fill")
        common_flags.append("-DPS2_GS_LAZY_SKIP_PROJECT")
    if args.gs_lazy_block16:
        if not args.gs_lazy_skip_project:
            raise ValueError("--gs-lazy-block16 requires --gs-lazy-skip-project")
        common_flags.append("-DPS2_GS_LAZY_BLOCK16")
    if args.gs_lazy_edge4:
        if not args.gs_lazy_block16:
            raise ValueError("--gs-lazy-edge4 requires --gs-lazy-block16")
        common_flags.append("-DPS2_GS_LAZY_EDGE4")
    if args.gs_lazy_value_filter:
        if not args.gs_lazy_edge4:
            raise ValueError("--gs-lazy-value-filter requires --gs-lazy-edge4")
        common_flags.append("-DPS2_GS_LAZY_VALUE_FILTER")
    if args.gs_lazy_full_only:
        if not args.gs_lazy_edge4:
            raise ValueError("--gs-lazy-full-only requires --gs-lazy-edge4")
        common_flags.append("-DPS2_GS_LAZY_FULL_ONLY")
    if args.gs_lazy_value_tune:
        if not (args.gs_lazy_value_filter and args.gs_lazy_full_only):
            raise ValueError("--gs-lazy-value-tune requires the value filter and full-only mode")
        common_flags.append("-DPS2_GS_LAZY_VALUE_TUNE")
    if args.frame_summary:
        if not (args.gs_lazy_block16 and args.frame_profile and args.demo1_benchmark) or \
                args.lazy_profile or args.gs_lazy_edge4 or args.gs_lazy_value_filter or \
                args.gs_lazy_full_only or args.gs_lazy_value_tune:
            raise ValueError("--frame-summary requires A174B frame-profile benchmark without lazy-profile")
        common_flags.append("-DPS2_FRAME_SUMMARY")
    if args.other_summary:
        if not (args.frame_summary and args.surface_cache_unroll4 and args.benchmark_no_vsync) or args.scan_profile or args.color_profile or args.cache_summary:
            raise ValueError("--other-summary requires the A186F uncapped frame-summary profile without scan/colour/cache detail")
        common_flags.append("-DPS2_OTHER_PROFILE")
    if args.render_rest_summary:
        if not args.other_summary:
            raise ValueError("--render-rest-summary requires --other-summary")
        common_flags.append("-DPS2_RENDER_REST_PROFILE")
    if args.gs_atlas_skip_lightmaps:
        if not (args.gs_world_surface_atlas and args.gs_world_surface_cache and args.gs_world_base_only and args.gs_brush_base_only and args.render_rest_summary):
            raise ValueError("--gs-atlas-skip-lightmaps requires the lit base-only atlas with render-rest-summary")
        common_flags.append("-DPS2_GS_ATLAS_SKIP_LIGHTMAPS")
    if args.atlas_summary:
        if not args.gs_atlas_skip_lightmaps:
            raise ValueError("--atlas-summary requires --gs-atlas-skip-lightmaps")
        common_flags.append("-DPS2_ATLAS_PROFILE")
    if args.scan_summary:
        if not (args.gs_lazy_block16 and args.frame_profile and args.demo1_benchmark and
                args.scan_profile and args.color_profile) or args.lazy_profile or \
                args.frame_summary or args.gs_lazy_edge4 or args.gs_lazy_value_filter or \
                args.gs_lazy_full_only or args.gs_lazy_value_tune:
            raise ValueError("--scan-summary requires A174B scan/colour benchmark without lazy-profile")
        common_flags.append("-DPS2_SCAN_SUMMARY")
    if args.cache_summary:
        if not (args.gs_lazy_block16 and args.frame_profile and args.demo1_benchmark and
                args.scan_profile and args.color_profile) or args.lazy_profile or \
                args.frame_summary or args.scan_summary or args.gs_lazy_edge4 or \
                args.gs_lazy_value_filter or args.gs_lazy_full_only or args.gs_lazy_value_tune:
            raise ValueError("--cache-summary requires A174B scan/colour benchmark without lazy-profile")
        common_flags.append("-DPS2_CACHE_PROFILE")
    if args.lazy_profile:
        if not (args.gs_world_lazy_color and args.frame_profile and args.demo1_benchmark):
            raise ValueError("--lazy-profile requires lazy colour, frame profile and demo1 benchmark")
        common_flags.append("-DPS2_LAZY_PROFILE")
    if args.lazy_reject_profile:
        if args.gs_lazy_edge4:
            raise ValueError("A175E uses LAZY DETAIL; eligibility counters are the A174B baseline")
        if not (args.lazy_profile and args.gs_lazy_block16):
            raise ValueError("--lazy-reject-profile requires A174B and --lazy-profile")
        common_flags.append("-DPS2_LAZY_REJECT_PROFILE")
    if args.gs_turbulent_reuse:
        if not args.gs_turbulent_batch:
            raise ValueError("--gs-turbulent-reuse requires --gs-turbulent-batch")
        common_flags.append("-DPS2_GS_TURBULENT_REUSE")
    if args.gs_turbulent_batch:
        if not args.gs_turbulent_spans:
            raise ValueError("--gs-turbulent-batch requires --gs-turbulent-spans")
        common_flags.append("-DPS2_GS_TURBULENT_BATCH")
    if args.gs_turbulent_spans and not args.gs_turbulent_rgba_texture:
        raise ValueError("--gs-turbulent-spans requires --gs-turbulent-rgba-texture")
    if args.gs_turbulent_rgba_texture:
        if args.gs_turbulent_spans:
            common_flags.append("-DPS2_GS_TURBULENT_SPANS")
        if not args.gs_turbulent_packet_fix:
            raise ValueError(
                "--gs-turbulent-rgba-texture requires "
                "--gs-turbulent-packet-fix"
            )
        common_flags.append("-DPS2_GS_TURBULENT_RGBA_TEXTURE")
    if args.gs_turbulent_software_fallback:
        if args.gs_turbulent_spans:
            raise ValueError("--gs-turbulent-spans cannot use whole-frame water fallback")
        if args.renderer != "gs" or not args.gs_direct_poly_world:
            raise ValueError(
                "--gs-turbulent-software-fallback requires GS renderer and "
                "--gs-direct-poly-world"
            )
        if args.gs_turbulent_direct:
            raise ValueError(
                "--gs-turbulent-software-fallback is mutually exclusive "
                "with --gs-turbulent-direct"
            )
        common_flags.append("-DPS2_GS_TURBULENT_SOFTWARE_FALLBACK")
    if args.gs_exclusive_ownership:
        if args.renderer != "gs":
            raise ValueError("--gs-exclusive-ownership requires --renderer gs")
        if not (args.gs_sprite_direct or args.gs_particle_direct):
            raise ValueError(
                "--gs-exclusive-ownership requires a direct sprite or particle pass"
            )
        if args.gs_viewmodel_direct and not args.gs_direct_poly_world:
            raise ValueError(
                "exclusive direct view-model ownership requires GS near-plane clipping"
            )
        common_flags.append("-DPS2_GS_EXCLUSIVE_OWNERSHIP")

    if args.gs_glquake_world:
        if not (args.renderer == "gs" and args.gs_world_surface_atlas and
                args.gs_world_surface_cache and args.gs_world_surface_defer and
                args.gs_brush_surface_cache and args.gs_brush_base_only and
                args.gs_lightmap_cache and args.gs_dynamic_lightmaps and
                args.gs_turbulent_spans):
            raise ValueError("--gs-glquake-world requires the inherited staged world/brush caches, turbulent spans and dynamic GS lightmaps")
        if args.other_summary or args.render_rest_summary or args.gs_atlas_skip_lightmaps or args.atlas_summary:
            raise ValueError("--gs-glquake-world cannot use atlas/render-rest summaries")
        # This is an explicit renderer profile override. Keep staging, brush
        # cache capture and atomic/depth guards; replace only ordinary BSP's
        # lit atlas and disabled lightmap pass.
        replaced = {"-DPS2_GS_WORLD_SURFACE_ATLAS", "-DPS2_GS_WORLD_BASE_ONLY",
                    "-DPS2_GS_WORLD_ATLAS_REGION_CLAMP"}
        common_flags = [flag for flag in common_flags if flag not in replaced]
        common_flags.extend(["-DPS2_GS_GLQUAKE_WORLD", "-DPS2_GS_LIGHTMAP_LINEAR"])

    if args.gs_glquake_shared_geometry:
        if not args.gs_glquake_world:
            raise ValueError("--gs-glquake-shared-geometry requires --gs-glquake-world")
        common_flags.append("-DPS2_GS_GLQUAKE_GEOMETRY_FIX")
    if args.gs_glquake_paired_passes:
        if not args.gs_glquake_shared_geometry:
            raise ValueError("--gs-glquake-paired-passes requires --gs-glquake-shared-geometry")
        common_flags.append("-DPS2_GS_GLQUAKE_PAIRED_PASSES")
    if args.gs_glquake_exact_coverage:
        if not (args.gs_glquake_paired_passes and args.gs_world_full_polygons and args.gs_world_software_underlay):
            raise ValueError("--gs-glquake-exact-coverage requires paired passes, full BSP polygons and Software underlay")
        common_flags.append("-DPS2_GS_GLQUAKE_EXACT_COVERAGE")

    if args.gs_glquake_coverage_planes:
        if not (args.gs_glquake_paired_passes and args.gs_world_coverage_dilate):
            raise ValueError("--gs-glquake-coverage-planes requires paired passes and coverage dilation")
        if args.gs_glquake_exact_coverage or args.gs_world_dilated_depth_plane:
            raise ValueError("--gs-glquake-coverage-planes replaces exact coverage and the legacy depth-only correction")
        common_flags.append("-DPS2_GS_GLQUAKE_COVERAGE_PLANES")

    if args.gs_glquake_debug:
        if not args.gs_glquake_coverage_planes:
            raise ValueError("--gs-glquake-debug requires --gs-glquake-coverage-planes")
        common_flags.append("-DPS2_GS_GLQUAKE_DEBUG")

    if args.gs_glquake_lighting:
        if not (args.gs_glquake_debug and args.gs_lightmap_draw_stream):
            raise ValueError("--gs-glquake-lighting requires debug comparison and per-draw lightmap uploads")
        common_flags.append("-DPS2_GS_GLQUAKE_LIGHTING")

    if args.gs_glquake_span_planes:
        if not (args.gs_glquake_lighting and args.gs_brush_software_stq):
            raise ValueError("--gs-glquake-span-planes requires GLQuake lighting and Software STQ")
        common_flags.append("-DPS2_GS_GLQUAKE_SPAN_PLANES")

    if args.gs_glquake_polygon_planes:
        if not (args.gs_glquake_span_planes and args.gs_world_full_polygons and args.gs_world_software_underlay):
            raise ValueError("--gs-glquake-polygon-planes requires span planes, full polygons and Software underlay")
        common_flags.extend(["-DPS2_GS_GLQUAKE_POLYGON_PLANES", "-DPS2_GS_GLQUAKE_EXACT_COVERAGE"])

    if args.gs_texture_transfer_tail:
        if not args.gs_glquake_polygon_planes:
            raise ValueError("--gs-texture-transfer-tail requires --gs-glquake-polygon-planes in this profile")
        common_flags.append("-DPS2_GS_TEXTURE_TRANSFER_TAIL")

    if args.gs_world_tjunction_mesh:
        if not args.gs_texture_transfer_tail:
            raise ValueError("--gs-world-tjunction-mesh requires --gs-texture-transfer-tail")
        common_flags.append("-DPS2_GS_WORLD_TJUNCTION_MESH")

    if args.gs_world_near_polygons:
        if not args.gs_world_tjunction_mesh or not args.gs_world_full_polygons:
            raise ValueError("--gs-world-near-polygons requires --gs-world-tjunction-mesh and --gs-world-full-polygons")
        common_flags.append("-DPS2_GS_WORLD_NEAR_POLYGONS")

    if args.gs_world_subpixel_guard:
        if not (args.gs_world_near_polygons and args.gs_world_coverage_dilate and args.gs_glquake_coverage_planes):
            raise ValueError("--gs-world-subpixel-guard requires near polygons, coverage dilation and coverage planes")
        common_flags.append("-DPS2_GS_WORLD_SUBPIXEL_GUARD")

    if args.gs_turbulent_full_polygons:
        if not (args.gs_world_near_polygons and args.gs_turbulent_spans and args.gs_turbulent_depth_fix):
            raise ValueError("--gs-turbulent-full-polygons requires near world polygons, turbulent spans/planes and depth fix")
        common_flags.append("-DPS2_GS_TURBULENT_FULL_POLYGONS")
        if args.water_queue_64:
            common_flags.append("-DPS2_GS_TURBULENT_SURFACE_LIMIT=64")

    if args.gs_lightmap_coverage_probe:
        if not (args.gs_turbulent_full_polygons and args.gs_glquake_debug):
            raise ValueError("--gs-lightmap-coverage-probe requires full water polygons and GLQuake debug")
        common_flags.append("-DPS2_GS_LIGHTMAP_COVERAGE_PROBE")

    if args.gs_world_zero_span_faces:
        if not (args.gs_lightmap_coverage_probe and args.gs_world_full_depth):
            raise ValueError("--gs-world-zero-span-faces requires coverage probe/full water profile and full world depth")
        common_flags.append("-DPS2_GS_WORLD_ZERO_SPAN_FACES")

    if args.gs_alias_texel_center:
        if not args.gs_alias_direct:
            raise ValueError("--gs-alias-texel-center requires direct GS alias rendering")
        common_flags.append("-DPS2_GS_ALIAS_TEXEL_CENTER")

    if args.gs_overlay_origin_fix:
        common_flags.append("-DPS2_GS_OVERLAY_ORIGIN_FIX")

    if args.gs_world_packet_batch:
        if not (args.gs_glquake_paired_passes and args.gs_world_packet_expanded):
            raise ValueError("--gs-world-packet-batch requires paired passes and expanded packets")
        common_flags.append("-DPS2_GS_WORLD_PACKET_BATCH")

    if args.gs_world_full_color_defer:
        if not (args.gs_glquake_world and args.gs_world_lazy_color and args.gs_lazy_mask_fill and args.gs_world_near_polygons):
            raise ValueError("--gs-world-full-color-defer requires raw GS world, lazy journal/mask fill and near polygons")
        if args.gs_lazy_edge4 or args.gs_lazy_value_filter or args.lazy_profile:
            raise ValueError("--gs-world-full-color-defer uses complete spans, not interior eligibility/profiling")
        common_flags.append("-DPS2_GS_WORLD_FULL_COLOR_DEFER")

    if args.world_defer_profile:
        if not (args.gs_world_full_color_defer and args.scan_summary and args.metrics):
            raise ValueError("--world-defer-profile requires full colour deferral, scan summary and metrics")
        common_flags.append("-DPS2_WORLD_DEFER_PROFILE")

    if args.gs_world_large_journal:
        if not args.gs_world_full_color_defer:
            raise ValueError("--gs-world-large-journal requires full colour deferral")
        common_flags.extend(["-DPS2_GS_WORLD_LARGE_JOURNAL", "-DPS2_LAZY_SPAN_CAPACITY=8192"])

    if args.span_fast_walk:
        if not args.gs_world_large_journal:
            raise ValueError("--span-fast-walk requires --gs-world-large-journal")
        common_flags.append("-DPS2_SPAN_FAST_WALK")

    if args.alias_integer_edges:
        if not args.span_fast_walk:
            raise ValueError("--alias-integer-edges requires --span-fast-walk")
        common_flags.append("-DPS2_ALIAS_INTEGER_EDGES")

    if args.entity_work_profile:
        if not (args.alias_integer_edges and args.ent_profile and args.ent_profile_detail and args.metrics):
            raise ValueError("--entity-work-profile requires integer alias edges, entity detail profile and metrics")
        if args.frame_profile:
            raise ValueError("--entity-work-profile requires its own summary without --frame-profile")
        common_flags.append("-DPS2_ENTITY_WORK_PROFILE")

    if args.alias_mask_batch:
        if not (args.alias_integer_edges and args.gs_world_full_color_defer and args.gs_alias_local_steps):
            raise ValueError("--alias-mask-batch requires integer alias edges, full colour deferral and local alias steps")
        common_flags.append("-DPS2_ALIAS_MASK_BATCH")

    if args.entity_mask_word_scan:
        if not (args.alias_integer_edges and args.gs_entity_overlay_sparse):
            raise ValueError("--entity-mask-word-scan requires integer alias edges and sparse entity overlays")
        if args.alias_mask_batch:
            raise ValueError("--entity-mask-word-scan uses A220D without experimental alias mask batching")
        common_flags.append("-DPS2_ENTITY_MASK_WORD_SCAN")

    if args.world_surface_profile:
        if not args.world_force_profile:
            raise ValueError("--world-surface-profile requires --world-force-profile")
        common_flags.append("-DPS2_WORLD_SURFACE_PROFILE")
    if args.world_force_profile:
        if not args.world_cost_profile:
            raise ValueError("--world-force-profile requires --world-cost-profile")
        common_flags.append("-DPS2_WORLD_FORCE_PROFILE")
    if args.world_cost_profile:
        if not (args.native_brush_polygons and args.frame_profile and args.frame_summary and args.demo1_benchmark):
            raise ValueError("--world-cost-profile requires A236B coarse benchmark")
        if args.ent_profile or args.gs_profile or args.scan_profile or args.other_summary:
            raise ValueError("--world-cost-profile uses its own frame outcome summary")
        common_flags.append("-DPS2_WORLD_COST_PROFILE")

    if args.native_gs_profile:
        if not (args.world_single_pass and args.gs_profile and args.frame_summary and args.demo1_benchmark and args.benchmark_no_vsync):
            raise ValueError("--native-gs-profile requires the A241S uncapped GS/frame benchmark")
        if any((args.native_stage_profile, args.world_cost_profile, args.world_force_profile,
                args.world_surface_profile, args.ent_profile, args.scan_profile, args.other_summary,
                args.alias_defer_detail, args.world_depth_profile, args.world_defer_profile)):
            raise ValueError("--native-gs-profile excludes other diagnostic screens")
        common_flags.append("-DPS2_NATIVE_GS_PROFILE")
    if args.native_stage_profile:
        if not (args.world_single_pass and args.demo1_benchmark and args.frame_profile and args.frame_summary):
            raise ValueError("--native-stage-profile requires the A241S coarse benchmark")
        if any((args.world_cost_profile, args.world_force_profile, args.world_surface_profile,
                args.ent_profile, args.gs_profile, args.scan_profile, args.other_summary,
                args.alias_defer_detail, args.world_depth_profile, args.world_defer_profile)):
            raise ValueError("--native-stage-profile uses the coarse stage screen without nested diagnostics")
        common_flags.append("-DPS2_NATIVE_STAGE_PROFILE")
    if args.gs_unsupported_face_cull:
        if not args.gs_world_packet_direct:
            raise ValueError("--gs-unsupported-face-cull requires the A246P native path")
        common_flags.append("-DPS2_GS_UNSUPPORTED_FACE_CULL")
    if args.scene_bench:
        if not (args.gs_refresh_upload_once and args.metrics and args.video == "ntsc") or args.gs_world_cache_protect or args.pacing_audit:
            raise ValueError("--scene-bench requires NTSC A272F with metrics")
        common_flags.append("-DPS2_SCENE_BENCH")
    if args.gs_world_cache_protect:
        if not (args.gs_refresh_upload_once and args.gs_world_surface_defer and args.gs_glquake_paired_passes and args.gs_wide_texture_slot and args.gs_glquake_world) or "-DPS2_GS_WORLD_SURFACE_ATLAS" in common_flags:
            raise ValueError("--gs-world-cache-protect requires normal A272F deferred paired world with wide slots")
        common_flags.append("-DPS2_GS_WORLD_CACHE_PROTECT")
    if args.gs_refresh_upload_once:
        if not args.gs_npot_shift_resample or args.gs_npot_row_resample:
            raise ValueError("--gs-refresh-upload-once requires normal A270S without experimental row resampling")
        common_flags.append("-DPS2_GS_REFRESH_UPLOAD_ONCE")
    if args.gs_npot_row_resample:
        if not args.gs_npot_shift_resample:
            raise ValueError("--gs-npot-row-resample requires normal A270S shift resampling")
        common_flags.append("-DPS2_GS_NPOT_ROW_RESAMPLE")
    if args.gs_npot_shift_resample:
        if not (args.gs_lightmap_page_residency and args.gs_npot_resample) or args.gs_page_audit or args.gs_upload_audit or args.world_stage_audit or args.gs_profile or args.gs_sync_profile:
            raise ValueError("--gs-npot-shift-resample requires normal A265R without nested timing")
        common_flags.append("-DPS2_GS_NPOT_SHIFT_RESAMPLE")
    if args.gs_cache_prep_audit:
        if not (args.gs_page_audit and args.gs_lightmap_page_residency and args.gs_npot_resample) or args.gs_world_rest_audit or args.gs_world_material_audit:
            raise ValueError("--gs-cache-prep-audit requires A266D with NPOT resampling, without per-surface audits")
        common_flags.append("-DPS2_GS_CACHE_PREP_AUDIT")
    if args.gs_world_material_audit:
        if not args.gs_world_rest_audit:
            raise ValueError("--gs-world-material-audit requires A267D world residual audit")
        common_flags.append("-DPS2_GS_WORLD_MATERIAL_AUDIT")
    if args.gs_world_rest_audit:
        if not (args.gs_page_audit and args.gs_lightmap_page_residency):
            raise ValueError("--gs-world-rest-audit requires A266D resident-page timing")
        common_flags.append("-DPS2_GS_WORLD_REST_AUDIT")
    if args.gs_lightmap_page_residency:
        if not (args.gs_lightmap_pages_fast and args.gs_wide_texture_slot):
            raise ValueError("--gs-lightmap-page-residency requires A264F with known wide texture slot allocations")
        common_flags.append("-DPS2_GS_LIGHTMAP_PAGE_RESIDENCY")
    if args.gs_lightmap_pages_fast:
        if not args.gs_lightmap_pages:
            raise ValueError("--gs-lightmap-pages-fast requires A262P pages")
        common_flags.append("-DPS2_GS_LIGHTMAP_PAGES_FAST")
    if args.gs_page_audit:
        if not args.gs_lightmap_pages or args.gs_profile or args.gs_sync_profile or args.world_stage_audit or args.pacing_audit or args.gs_upload_audit or args.gs_lightmap_content_audit or args.benchmark_no_vsync:
            raise ValueError("--gs-page-audit requires page VSync gameplay without nested timing audits")
        common_flags.append("-DPS2_GS_PAGE_AUDIT")
    if args.gs_lightmap_pages:
        if not (args.gs_lightmap_stream_reuse and args.gs_glquake_paired_passes and args.gs_world_pair_geometry_reuse and args.gs_brush_span_clip) or args.gs_lightmap_content_audit:
            raise ValueError("--gs-lightmap-pages requires normal A260L paired geometry reuse without content audit")
        common_flags.append("-DPS2_GS_LIGHTMAP_PAGES")
    if args.gs_lightmap_content_audit:
        if not args.gs_lightmap_stream_reuse:
            raise ValueError("--gs-lightmap-content-audit requires A260L")
        common_flags.append("-DPS2_GS_LIGHTMAP_CONTENT_AUDIT")
    if args.gs_lightmap_stream_reuse:
        if not (args.gs_water_near_fallback and args.gs_lightmap_draw_stream):
            raise ValueError("--gs-lightmap-stream-reuse requires A259N draw-stream gameplay")
        common_flags.append("-DPS2_GS_LIGHTMAP_STREAM_REUSE")
    if args.a306w:
        common_flags.append("-DPS2_A306W")
    if args.gs_water_near_fallback:
        if not (args.gs_world_upload_chain and args.gs_turbulent_full_polygons and args.gs_unsupported_face_cull):
            raise ValueError("--gs-water-near-fallback requires A258C native water/frustum clipping")
        common_flags.append("-DPS2_GS_WATER_NEAR_FALLBACK")
    if args.gs_world_upload_chain:
        if not (args.gs_world_batch_packets and args.gs_texture_transfer_tail) or args.pacing_audit or args.world_stage_audit or args.gs_upload_audit:
            raise ValueError("--gs-world-upload-chain requires normal A256B with transfer tail")
        common_flags.append("-DPS2_GS_WORLD_UPLOAD_CHAIN")
    if args.pacing_audit:
        if not args.gs_world_batch_packets or args.world_stage_audit or args.gs_upload_audit or args.gs_sync_profile or args.gs_profile:
            raise ValueError("--pacing-audit requires normal A256B gameplay without nested GS timers")
        common_flags.append("-DPS2_PACING_AUDIT")
    if args.gs_world_batch_packets:
        if not (args.gs_world_clip_reuse and args.gs_world_packet_direct and args.gs_glquake_paired_passes):
            raise ValueError("--gs-world-batch-packets requires A255C paired native gameplay")
        common_flags.append("-DPS2_GS_WORLD_BATCH_PACKETS")
    if args.gs_world_clip_reuse:
        if not args.gs_lightmap_upload_once:
            raise ValueError("--gs-world-clip-reuse requires A253L native gameplay")
        common_flags.append("-DPS2_GS_WORLD_CLIP_REUSE")
    if args.world_stage_audit:
        if not (args.gs_lightmap_upload_once and args.gs_upload_audit) or args.gs_sync_profile or args.gs_profile:
            raise ValueError("--world-stage-audit requires A253A gameplay and excludes GS profiling")
        common_flags.append("-DPS2_WORLD_STAGE_AUDIT")
    if args.gs_lightmap_upload_once:
        if not (args.gs_wide_texture_slot and args.gs_lightmap_draw_stream and args.gs_lightmap_aligned_stage):
            raise ValueError("--gs-lightmap-upload-once requires A251W aligned lightmap draw stream")
        common_flags.append("-DPS2_GS_LIGHTMAP_UPLOAD_ONCE")
    if args.gs_upload_audit:
        if not args.gs_wide_texture_slot or not args.metrics or args.demo1_benchmark:
            raise ValueError("--gs-upload-audit requires A251W gameplay with metrics")
        common_flags.append("-DPS2_GS_UPLOAD_AUDIT")
    if args.gs_wide_texture_slot:
        if not args.hall_resource_audit or not args.gs_npot_resample:
            raise ValueError("--gs-wide-texture-slot requires A250R gameplay with NPOT resampling")
        common_flags.append("-DPS2_GS_WIDE_TEXTURE_SLOT")
    if args.hall_resource_audit:
        if not args.gs_native_sky:
            raise ValueError("--hall-resource-audit requires A249S gameplay")
        common_flags.append("-DPS2_HALL_RESOURCE_AUDIT")
    if args.gs_native_sky:
        if not args.gs_unsupported_face_cull or not args.start_hall_audit or (args.demo1_benchmark and not args.scene_bench):
            raise ValueError("--gs-native-sky requires A248C gameplay with hall audit")
        common_flags.append("-DPS2_GS_NATIVE_SKY")


    if args.start_hall_audit:
        if not (args.gs_world_packet_direct and args.metrics) or (args.demo1_benchmark and not args.scene_bench):
            raise ValueError("--start-hall-audit requires A246P metrics and --scene-bench for demo1")
        common_flags.extend(("-DPS2_START_HALL_AUDIT", "-DPS2_WORLD_FORCE_PROFILE",
                             "-DPS2_WORLD_SURFACE_PROFILE"))

    if args.gs_world_packet_direct:
        if not args.gs_world_pair_geometry_reuse:
            raise ValueError("--gs-world-packet-direct requires --gs-world-pair-geometry-reuse")
        common_flags.append("-DPS2_GS_WORLD_PACKET_DIRECT")

    if args.gs_world_pair_geometry_reuse:
        if not (args.world_single_pass and args.gs_glquake_shared_geometry and
                args.gs_glquake_paired_passes and args.gs_world_packet_batch and
                args.gs_glquake_coverage_planes and args.gs_world_tjunction_mesh):
            raise ValueError("--gs-world-pair-geometry-reuse requires the A241S shared paired geometry path")
        if args.gs_world_group_index:
            raise ValueError("A245R isolates geometry reuse from experimental grouping")
        common_flags.append("-DPS2_GS_WORLD_PAIR_GEOMETRY_REUSE")
    if args.gs_world_group_index:
        if not args.world_single_pass:
            raise ValueError("--gs-world-group-index requires --world-single-pass")
        common_flags.append("-DPS2_GS_WORLD_GROUP_INDEX")
    if args.world_single_pass:
        if not args.native_world_vertex_limit:
            raise ValueError("--world-single-pass requires --native-world-vertex-limit")
        common_flags.append("-DPS2_WORLD_SINGLE_PASS")
    if args.native_world_vertex_limit:
        if not args.native_brush_polygons:
            raise ValueError("--native-world-vertex-limit requires --native-brush-polygons")
        common_flags.append("-DPS2_NATIVE_WORLD_VERTEX_LIMIT")
    if args.native_brush_polygons:
        if not (args.world_scan_bypass and args.gs_brush_capture and args.gs_brush_color_compare and args.gs_brush_surface_cache and args.gs_world_surface_defer):
            raise ValueError("--native-brush-polygons requires scan bypass with staged lit brush cache and atomic brush accounting")
        common_flags.append("-DPS2_NATIVE_BRUSH_POLYGONS")

    if args.world_scan_bypass:
        if not (args.world_depth_defer and args.gs_glquake_world and args.gs_glquake_polygon_planes and args.gs_world_full_polygons and args.gs_world_full_depth and args.gs_world_near_polygons and args.gs_turbulent_full_polygons and args.metrics):
            raise ValueError("--world-scan-bypass requires A234Z, full native polygons/planes/water and metrics")
        if args.scan_work_profile or args.edge_work_profile or args.lazy_profile or args.world_depth_profile:
            raise ValueError("--world-scan-bypass uses coarse frame timing")
        common_flags.append("-DPS2_WORLD_SCAN_BYPASS")

    if args.world_depth_defer:
        if not (args.sprite_defer_raster and args.gs_turbulent_spans and args.gs_native_world_depth):
            raise ValueError("--world-depth-defer requires complete A232S native consumers and span world path")
        # A243G only adds GS timers/counters to the complete A241S path;
        # keep older/incompatible diagnostic combinations excluded.
        if args.world_depth_profile or args.scan_profile or (args.gs_profile and not args.native_gs_profile) or args.ent_profile or args.gs_software_color_defer:
            raise ValueError("--world-depth-defer uses the A232S coarse baseline and original frame finalization")
        common_flags.append("-DPS2_WORLD_DEPTH_DEFER")

    if args.world_depth_profile:
        if not (args.sprite_defer_raster and args.scan_work_profile and args.frame_profile and args.metrics):
            raise ValueError("--world-depth-profile requires A232S with scan work benchmark and metrics")
        if args.edge_work_profile or args.cache_summary or args.lazy_profile or args.alias_defer_detail:
            raise ValueError("--world-depth-profile uses its own scan summary")
        common_flags.append("-DPS2_WORLD_DEPTH_PROFILE")

    if args.sprite_defer_raster:
        if not (args.particle_defer_raster and args.gs_sprite_direct and args.gs_sprite_overlay_atomic_fix):
            raise ValueError("--sprite-defer-raster requires A231P and atomic native sprites")
        common_flags.append("-DPS2_GS_SPRITE_DEFER_RASTER")

    if args.particle_defer_raster:
        if not (args.alias_defer_raster and args.gs_particle_direct and args.gs_particle_direct_frame_fix and args.gs_direct_poly_world
                and args.gs_exclusive_ownership and args.gs_native_world_z32):
            raise ValueError("--particle-defer-raster requires A229H, atomic direct particles and native Z32")
        if args.alias_defer_detail:
            raise ValueError("--particle-defer-raster uses the coarse A229H summary, not A230B blockers")
        common_flags.append("-DPS2_GS_PARTICLE_DEFER_RASTER")

    if args.alias_defer_detail:
        if not (args.alias_defer_raster and args.frame_profile and args.frame_summary):
            raise ValueError("--alias-defer-detail requires A229H and coarse frame summary")
        common_flags.append("-DPS2_GS_ALIAS_DEFER_DETAIL")

    if args.alias_defer_raster:
        if not (args.alias_native_depth_audit and args.gs_viewmodel_preflight
                and args.gs_world_lazy_color and args.gs_entity_overlay_sparse and args.gs_turbulent_spans):
            raise ValueError("--alias-defer-raster requires A228N, weapon preflight, lazy colour and sparse entity recovery")
        if args.gs_software_color_defer:
            raise ValueError("--alias-defer-raster requires the original post-entity frame finalization")
        common_flags.append("-DPS2_GS_ALIAS_DEFER_RASTER")

    if args.alias_native_depth_audit:
        if not (args.alias_model_reuse and args.gs_alias_visibility_mask and args.gs_native_world_z32
                and args.gs_native_world_depth and args.gs_lightmap_coverage_probe and args.gs_software_depth_upload):
            raise ValueError("--alias-native-depth-audit requires A225R, alias stencil baseline, native world Z32/depth, coverage background and software fallback")
        if args.alias_z_prefix_skip or args.alias_span_unroll4 or (args.gs_profile and not args.native_gs_profile) or args.ent_profile:
            raise ValueError("--alias-native-depth-audit excludes A226U/A227Z and detailed timers")
        common_flags.append("-DPS2_GS_ALIAS_NATIVE_DEPTH_AUDIT")

    if args.alias_z_prefix_skip:
        if not (args.alias_model_reuse and args.gs_alias_local_steps):
            raise ValueError("--alias-z-prefix-skip requires A225R with alias local steps")
        if args.alias_span_unroll4:
            raise ValueError("--alias-z-prefix-skip excludes the A226U unroll experiment")
        common_flags.append("-DPS2_ALIAS_Z_PREFIX_SKIP")

    if args.alias_span_unroll4:
        if not args.alias_model_reuse:
            raise ValueError("--alias-span-unroll4 requires --alias-model-reuse (A225R)")
        common_flags.append("-DPS2_ALIAS_SPAN_UNROLL4")

    if args.alias_model_reuse:
        if not (args.alias_integer_edges and args.gs_alias_packet_batch):
            raise ValueError("--alias-model-reuse requires A220D with alias packet batching")
        if args.alias_mask_batch or args.entity_mask_word_scan or (args.gs_sync_profile and not args.native_gs_profile) or args.entity_work_profile:
            raise ValueError("--alias-model-reuse uses the A220D baseline without experimental masks or detailed timers")
        common_flags.append("-DPS2_GS_ALIAS_MODEL_REUSE")

    if args.gs_sync_profile:
        if not (args.alias_integer_edges and args.gs_profile and args.benchmark_no_vsync):
            raise ValueError("--gs-sync-profile requires A220D GS profile and uncapped benchmark")
        if args.alias_mask_batch or args.entity_mask_word_scan:
            raise ValueError("--gs-sync-profile excludes A222M/A223S")
        common_flags.append("-DPS2_GS_SYNC_PROFILE")

    if args.scan_work_profile:
        if not (args.gs_world_large_journal and args.scan_profile and args.frame_profile and args.demo1_benchmark and args.metrics):
            raise ValueError("--scan-work-profile requires large journal, scan/frame benchmark and metrics")
        if args.color_profile or args.world_defer_profile or args.frame_summary or args.gs_profile:
            raise ValueError("--scan-work-profile uses its own ten-row scan summary")
        common_flags.append("-DPS2_SCAN_WORK_PROFILE")

    if args.edge_work_profile:
        if not args.scan_work_profile:
            raise ValueError("--edge-work-profile requires --scan-work-profile")
        common_flags.append("-DPS2_EDGE_WORK_PROFILE")

    compile_jobs: list[tuple[Path, Path]] = []
    for index, source in enumerate(sources):
        relative = source.relative_to(ROOT) if source.is_relative_to(ROOT) else source
        safe_name = "_".join(relative.parts).replace(".c", "")
        target = object_dir / f"{index:03d}_{safe_name}.o"
        compile_jobs.append((source, target))

    def compile_one(job: tuple[Path, Path]) -> None:
        source, target = job
        run(
            [
                str(compiler),
                *common_flags,
                "-c",
                str(source),
                "-o",
                str(target),
            ],
            env,
        )

    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as executor:
        futures = [executor.submit(compile_one, job) for job in compile_jobs]
        for future in concurrent.futures.as_completed(futures):
            future.result()

    unpacked_elf = build_dir / "quake.elf"
    link_command = [
        str(compiler),
        f"-T{ps2sdk / 'ee' / 'startup' / 'linkfile'}",
        "-O2",
        "-o",
        str(unpacked_elf),
        *(str(target) for _, target in compile_jobs),
        f"-L{ps2sdk / 'ee' / 'lib'}",
        f"-L{ps2sdk / 'ports' / 'lib'}",
        "-Wl,-zmax-page-size=128",
        "-lmouse",
        "-lkbd",
        "-lpad",
        "-lfileXio",
        "-lpatches",
        "-ldebug",
        "-ldraw",
        "-lgraph",
        "-ldma",
        "-lm",
        "-lc",
    ]
    if args.sound:
        link_command.extend(["-lsdl", "-lsdlmain"])
    run(link_command, env)

    if args.gs_viewmodel_memory_budget:
        arena_bytes = 24 * 1024 * 1024 - reserve
        if "-DPS2_GS_SOFTWARE_COLOR_DEFER" in common_flags:
            arena_bytes -= 512 * 1024
        check_ee_memory_budget(unpacked_elf, arena_bytes)

    packed_elf = build_dir / "quake-packed.elf"
    run([str(packer), str(unpacked_elf), str(packed_elf)], env)

    print(f"Built: {unpacked_elf.relative_to(ROOT)}")
    print(f"Built: {packed_elf.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (FileNotFoundError, subprocess.CalledProcessError) as error:
        print(f"error: {error}", file=sys.stderr)
        raise SystemExit(1)
