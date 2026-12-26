"""Reproduce the A321R NTSC 640x224 gameplay release."""
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FLAGS = """
--video ntsc --renderer gs --internal-width
640 --metrics --gs-world-batch --gs-lightmap-cache --gs-lightmap-aligned-stage
--gs-dynamic-lightmaps --gs-world-color --gs-brush-diagnostics --gs-brush-capture --gs-brush-color-compare
--gs-npot-resample --gs-brush-span-guard --gs-brush-span-clip --gs-brush-software-stq --gs-brush-all-spans
--gs-brush-base-only --gs-brush-surface-cache --gs-brush-stable-cache-key --gs-world-base-only --gs-world-surface-cache
--gs-world-surface-defer --gs-world-surface-atlas --gs-near-color-guard --gs-span-color-ownership --gs-direct-poly-world
--gs-sprite-direct --gs-direct-effects-fix --gs-direct-disable-dlights --gs-world-packet-expanded --gs-world-atlas-region-clamp
--gs-alias-direct --gs-alias-lighting-fix --gs-alias-atomic-ownership --gs-alias-write-mask-fix --gs-viewmodel-direct
--gs-viewmodel-hybrid-fix --gs-viewmodel-overlay-sparse --gs-alias-clipped-hybrid-fix --gs-entity-overlay-sparse --gs-particle-direct
--gs-particle-direct-frame-fix --gs-sprite-overlay-atomic-fix --gs-exclusive-ownership --gs-alias-software-occlusion-fallback --gs-software-depth-upload
--gs-software-depth-native-z16 --gs-software-depth-gs-present --gs-software-depth-view-height --gs-world-subpixel-round --gs-world-coverage-dilate
--gs-world-coverage-dilate-full --gs-world-full-polygons --gs-world-near-span-fallback --gs-world-full-depth --gs-native-world-depth
--gs-native-world-no-software-z --gs-native-world-z32 --gs-alias-software-overlay --gs-viewmodel-software-overlay --gs-world-software-underlay
--gs-alias-visibility-mask --gs-viewmodel-gs-color --gs-viewmodel-visibility-mask --gs-viewmodel-clipped-capture --gs-viewmodel-full-capture
--gs-viewmodel-memory-budget --gs-viewmodel-single-color --gs-viewmodel-preflight --gs-viewmodel-packet-batch --gs-alias-packet-batch
--gs-alias-span-mask-bounds --gs-alias-local-steps --gs-alias-reuse-cull --gs-alias-fused-walk --gs-turbulent-direct
--gs-turbulent-depth-fix --gs-turbulent-st-rebase --gs-turbulent-packet-fix --gs-turbulent-rgba-texture --gs-turbulent-spans
--gs-turbulent-batch --gs-turbulent-reuse --gs-world-lazy-color --gs-lazy-row-index --gs-lazy-mask-fill
--gs-lazy-skip-project --gs-lazy-block16 --surface-cache-local-draw --surface-cache-unroll4 --gs-glquake-world
--gs-glquake-shared-geometry --gs-glquake-paired-passes --gs-lightmap-draw-stream --gs-glquake-coverage-planes --gs-glquake-debug
--gs-glquake-lighting --gs-glquake-span-planes --gs-glquake-polygon-planes --gs-texture-transfer-tail --gs-world-tjunction-mesh
--gs-world-near-polygons --gs-turbulent-full-polygons --gs-lightmap-coverage-probe --gs-alias-texel-center --gs-overlay-origin-fix
--gs-world-packet-batch --gs-world-full-color-defer --gs-world-large-journal --span-fast-walk --alias-integer-edges
--alias-model-reuse --alias-native-depth-audit --alias-defer-raster --particle-defer-raster --sprite-defer-raster
--world-depth-defer --world-scan-bypass --native-brush-polygons --native-world-vertex-limit --world-single-pass
--gs-world-pair-geometry-reuse --gs-world-packet-direct --start-hall-audit --gs-unsupported-face-cull --gs-native-sky
--hall-resource-audit --gs-wide-texture-slot --gs-lightmap-upload-once --gs-world-clip-reuse --gs-world-batch-packets
--gs-world-upload-chain --gs-water-near-fallback --gs-lightmap-stream-reuse --gs-lightmap-pages --gs-lightmap-pages-fast
--gs-lightmap-page-residency --gs-npot-shift-resample --gs-refresh-upload-once --gs-world-cache-protect --water-queue-64
--gs-warp-gameplay --gs-warp-native --a306w --bsp-float --lift-depth
--hud-options --a312c --a313b --a314p --a315b
--a316l --a317w --a318b --a319b --a320g --a321r
""".split()

if __name__ == "__main__":
    subprocess.run([sys.executable, "tools/build.py", *FLAGS, *sys.argv[1:]], cwd=ROOT, check=True)
