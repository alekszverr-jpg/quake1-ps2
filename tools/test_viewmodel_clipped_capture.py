"""Run the actual r_aclip.c fan path with host-side renderer stubs.

Requires a native C compiler. Builds both A154V and A155C configurations;
the former must reproduce missing clipped weapon captures. No game assets.
"""
import argparse
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
HARNESS = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define PS2_GS_ALIAS_PROBE
#define PS2_GS_ALIAS_DIRECT
#define PS2_GS_SOFTWARE_DEPTH_UPLOAD
#define PS2_GS_ALIAS_VISIBILITY_MASK
#define ALIAS_LEFT_CLIP 1
#define ALIAS_TOP_CLIP 2
#define ALIAS_RIGHT_CLIP 4
#define ALIAS_BOTTOM_CLIP 8
#define ALIAS_Z_CLIP 16
#define ALIAS_ONSEAM 32
#define ALIAS_Z_CLIP_PLANE 5
typedef struct { int v[6]; int flags; } finalvert_t;
typedef struct { float fv[3]; } auxvert_t;
typedef struct { int facesfront; int vertindex[3]; } mtriangle_t;
typedef struct { int unused; } entity_t;
static struct { entity_t viewent; } cl;
static entity_t world, *currententity;
static struct {
    struct { int x, y; } aliasvrect;
    int aliasvrectright, aliasvrectbottom;
} r_refdef = {{0, 0}, 639, 175};
static struct {
    int seamfixupX16;
    mtriangle_t *ptriangles;
    finalvert_t *pfinalverts;
} r_affinetridesc;
static finalvert_t input[3], captured[3];
static auxvert_t auxiliary[3];
static finalvert_t *pfinalverts = input;
static auxvert_t *pauxverts = auxiliary;
static int r_drawpolys, sw_count, gs_count, expect_capture;
static void D_PolysetDraw(void) {
    int i;
    ++sw_count;
    if (!expect_capture) return;
    assert(sw_count == gs_count);
    for (i = 0; i < 3; ++i) {
        finalvert_t *v = &r_affinetridesc.pfinalverts[
            r_affinetridesc.ptriangles->vertindex[i]];
        /* Compare XY, fixed16 UV, lighting and inverse-Z of every fan corner. */
        assert(memcmp(v->v, captured[i].v, sizeof(v->v)) == 0);
        assert(v->v[0] >= 0 && v->v[0] <= 639);
        assert(v->v[1] >= 0 && v->v[1] <= 175);
        assert(v->v[5] > 0);
    }
}
static int R_AliasProbeClippedTriangle(finalvert_t *v, mtriangle_t *t) {
    int i;
    ++gs_count;
    for (i = 0; i < 3; ++i) captured[i] = v[t->vertindex[i]];
    return 1;
}
void R_AliasProjectFinalVert(finalvert_t *v, auxvert_t *a) {
    v->v[0] = 320 + a->fv[0] * 100 / a->fv[2];
    v->v[1] = 88 + a->fv[1] * 100 / a->fv[2];
    v->v[5] = (2147483648.0f * 3.0f) / a->fv[2];
}
/* ACTUAL_CLIP_SOURCE */
static void run_case(int which, int weapon, int direct) {
    int i;
    mtriangle_t tri = {0, {0, 1, 2}};
    sw_count = gs_count = 0;
    currententity = weapon ? &cl.viewent : &world;
    r_drawpolys = direct;
    expect_capture = !weapon || direct;
#ifdef PS2_GS_VIEWMODEL_CLIPPED_CAPTURE
    expect_capture = 1;
#endif
    memset(input, 0, sizeof(input));
    for (i = 0; i < 3; ++i) {
        input[i].v[0] = (i == 1) ? 360 : 280;
        input[i].v[1] = (i == 2) ? 140 : 60;
        input[i].v[2] = (8 + i * 8) << 16;
        input[i].v[3] = (16 + i * 4) << 16;
        input[i].v[4] = 12 << 8;
        input[i].v[5] = 300000000 + i * 20000000;
        input[i].flags = ALIAS_ONSEAM;
        auxiliary[i].fv[0] = (i == 1) ? 4 : -4;
        auxiliary[i].fv[1] = (i == 2) ? 5 : -3;
        auxiliary[i].fv[2] = 20;
    }
    if (which == 0) { input[2].v[1] = 220; input[2].flags |= ALIAS_BOTTOM_CLIP; }
    if (which == 1) { input[0].v[0] = -40; input[0].flags |= ALIAS_LEFT_CLIP; }
    if (which == 2) { input[1].v[0] = 680; input[1].flags |= ALIAS_RIGHT_CLIP; }
    if (which == 3) { input[0].v[1] = -40; input[0].flags |= ALIAS_TOP_CLIP; }
    if (which == 4) { auxiliary[2].fv[2] = 2; input[2].flags |= ALIAS_Z_CLIP; }
    if (which == 5) {
        auxiliary[2].fv[2] = 2; input[2].flags |= ALIAS_Z_CLIP;
        input[0].v[0] = -40; input[0].flags |= ALIAS_LEFT_CLIP;
    }
    r_affinetridesc.seamfixupX16 = 128 << 16;
    R_AliasClipTriangle(&tri);
    assert(sw_count > 0);
    assert(gs_count == (expect_capture ? sw_count : 0));
    if (expect_capture) {
        /* Back-side seam correction must survive clipping exactly once. */
        for (i = 0; i < 3; ++i)
            assert(captured[i].v[2] >= (128 << 16) && captured[i].v[2] < (160 << 16));
    }
}
int main(void) {
    int i, weapon, direct;
    for (i = 0; i < 6; ++i)
        for (weapon = 0; weapon < 2; ++weapon)
            for (direct = 0; direct < 2; ++direct)
                run_case(i, weapon, direct);
    puts("PASS: 24 clipping/owner cases, fan attributes and seam correction");
    return 0;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', default='gcc')
    args = parser.parse_args()
    out = ROOT / 'build' / 'test-viewmodel-clipped-capture'
    out.mkdir(parents=True, exist_ok=True)
    clip = (ROOT / 'source' / 'r_aclip.c').read_text()
    clip = '\n'.join(line for line in clip.splitlines()
                     if not line.startswith('#include "'))
    source = out / 'clip_test.c'
    source.write_text(HARNESS.replace('/* ACTUAL_CLIP_SOURCE */', clip))
    env = os.environ.copy()
    env['PATH'] = str(Path(args.cc).resolve().parent) + os.pathsep + env['PATH']
    for label, defines in [('A154V-reproduction', []),
                           ('A155C-fix', ['-DPS2_GS_VIEWMODEL_CLIPPED_CAPTURE'])]:
        exe = out / (label + ('.exe' if os.name == 'nt' else ''))
        subprocess.run([args.cc, '-std=c99', '-O2', *defines,
                        str(source), '-o', str(exe)], check=True, env=env)
        print(label, flush=True)
        subprocess.run([str(exe)], check=True, env=env)


if __name__ == '__main__':
    main()
