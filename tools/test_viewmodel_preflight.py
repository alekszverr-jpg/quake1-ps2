"""Exercise actual A159P phase ordering and raster guard with host stubs."""
import argparse
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
HARNESS = r'''
#include <assert.h>
#include <stdio.h>
#define PS2_GS_VIEWMODEL_PREFLIGHT
#define PS2_GS_VIEWMODEL_SINGLE_COLOR
#define PS2_GS_WORLD_BATCH
#define R_COLLECT_DETAILED_TIMINGS() 1
#define CACHE_SIZE 16
#define DPS_MAXSPANS 16
typedef struct { int unused; } spanpackage_t;
static spanpackage_t *a_spans;
static struct { int drawtype; } r_affinetridesc;
static struct { int viewent; } cl;
static int *currententity = &cl.viewent;
static int r_viewmodel_capture_only, r_viewmodel_software_only, r_viewmodel_software_draws;
static int key_game = 1, key_dest, r_dowarp, viewmodel_overlay_active;
static int capture_good, frame_good, owner, complete, calls, writes, captures, begins, ends;
static int model_present, simulated_failure_at, finalized;
static float dv_time2;
static float Sys_FloatTime(void) { static float t; return t += 0.01f; }
static void D_DrawSubdiv(void) { ++writes; }
static void D_DrawNonSubdiv(void) { ++writes; }
/* RASTER */
static void VID_PS2_ViewModelCaptureBegin(void) {
    assert(!r_viewmodel_capture_only); ++begins; viewmodel_overlay_active = 0;
}
static void VID_PS2_ViewModelCaptureEnd(void) {
    ++ends; viewmodel_overlay_active = writes != 0;
}
static void VID_PS2_ViewModelCaptureDeferred(void) { viewmodel_overlay_active = 0; }
static int PS2_GS_ViewModelResolveOwner(int eligible) {
    assert(finalized); owner = eligible && complete && frame_good; return owner;
}
static int PS2_GS_ViewModelGSColourOwner(void) { return owner; }
/* RESOLVE */
static void R_DrawViewModel(void) {
    int i; ++calls;
    if (!model_present) return;
    for (i = 0; i < 7; ++i) {
        if (!r_viewmodel_software_only) {
            ++captures;
            if (i == simulated_failure_at) capture_good = 0;
        } else assert(finalized);
        D_PolysetDraw();
    }
    complete = capture_good && !r_viewmodel_software_only;
}
static void run(int game, int warp, int world, int failure, int present) {
    int viewmodel_deferred;
    key_dest = game; r_dowarp = warp; frame_good = world;
    simulated_failure_at = failure; model_present = present;
    capture_good = 1; complete = owner = calls = writes = captures = begins = ends = finalized = 0;
    r_viewmodel_capture_only = r_viewmodel_software_only = r_viewmodel_software_draws = 0;
    viewmodel_overlay_active = 1; /* stale previous overlay */
    /* FIRST_PHASE */
    assert(!r_viewmodel_capture_only);
    if (game && !warp) assert(writes == 0);
    finalized = 1;
    /* FINAL_PHASE */
    int deferred = game && !warp;
    int accepted = deferred && world && failure < 0 && present;
    assert(owner == accepted);
    assert(writes == (present && !accepted ? 7 : 0));
    assert(r_viewmodel_software_draws == writes);
    assert(captures == (present ? 7 : 0)); /* fallback never captures twice */
    assert(calls == (deferred && !accepted ? 2 : 1));
    assert(!r_viewmodel_software_only && !r_viewmodel_capture_only);
    if (accepted) assert(begins == 0 && ends == 0 && !viewmodel_overlay_active);
    else if (!warp) assert(begins == 1 && ends == 1);
}
int main(void) {
    int game, warp, world, failure, present, count = 0;
    for (game=0;game<2;++game) for (warp=0;warp<2;++warp)
    for (world=0;world<2;++world) for (failure=-1;failure<7;++failure)
    for (present=0;present<2;++present) {
        run(game,warp,world,failure,present); ++count;
    }
    printf("PASS: %i phase/fallback cases; no accepted Software writes; full fallback replay\n",count);
    return 0;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', default='gcc')
    args = parser.parse_args()
    main_c = (ROOT / 'source/r_main.c').read_text()
    start = main_c.index('\t#ifdef PS2_GS_VIEWMODEL_PREFLIGHT\n\tviewmodel_deferred =')
    end = main_c.index('\n\tif (R_COLLECT_DETAILED_TIMINGS())', start)
    first = main_c[start:end]
    resolve = main_c.index('\tVID_PS2_ViewModelResolveColour (');
    start = main_c.rfind('\t#ifdef PS2_GS_VIEWMODEL_SINGLE_COLOR', 0, resolve)
    end = main_c.index('\n\tV_SetContentsColor', start)
    final = main_c[start:end]
    vid = (ROOT / 'source/vid_ps2.c').read_text()
    poly = (ROOT / 'source/d_polyse.c').read_text()
    source = HARNESS.replace('/* FIRST_PHASE */', first).replace('/* FINAL_PHASE */', final)
    source = source.replace('/* RESOLVE */', function(vid, 'void VID_PS2_ViewModelResolveColour(void)'))
    source = source.replace('/* RASTER */', function(poly, 'void D_PolysetDraw (void)'))
    out = ROOT / 'build/test-viewmodel-preflight'
    out.mkdir(parents=True, exist_ok=True)
    c = out / 'test.c'
    c.write_text(source)
    exe = out / ('test.exe' if os.name == 'nt' else 'test')
    env = os.environ.copy()
    env['PATH'] = str(Path(args.cc).resolve().parent) + os.pathsep + env['PATH']
    subprocess.run([args.cc, '-std=c99', '-O2', str(c), '-o', str(exe)], check=True, env=env)
    subprocess.run([str(exe)], check=True, env=env)


if __name__ == '__main__':
    main()
