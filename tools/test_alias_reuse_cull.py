"""Compare actual clipped/in-bounds submission paths with reused face rejection."""
import argparse
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function
from test_viewmodel_clipped_capture import HARNESS

ROOT = Path(__file__).resolve().parents[1]
SUPPORT = r'''
#include <stdint.h>
#define PS2_GS_EXCLUSIVE_OWNERSHIP
#define PS2_GS_VIEWMODEL_CLIPPED_CAPTURE
#define ALIAS_GS_CULLED 2
#define ALIAS_GS_OWNED 1
#define ALIAS_GS_NOT_OWNED 0
typedef struct {float x,y,s,t;int light,inverse_z;} ps2_gs_alias_probe_vertex_t;
static int r_alias_probe_model_ready, fail_capture;
static unsigned calls, rejected, emitted;
static uint64_t sw_hash=1469598103934665603ULL,gs_hash=1469598103934665603ULL;
static void hash_bytes(uint64_t *h,const void *p,unsigned n) {
 const unsigned char *b=p;while(n--) {*h^=*b++;*h*=1099511628211ULL;}
}
static void PS2_GS_AliasProbeAbortModel(void) {r_alias_probe_model_ready=0;}
static int PS2_GS_AliasProbeTriangle(const ps2_gs_alias_probe_vertex_t *v,int weapon) {
 (void)weapon;if(fail_capture) return 0;
 hash_bytes(&gs_hash,v,3*sizeof(*v));return 1;
}
static void D_PolysetDraw(void) {
 finalvert_t *v=r_affinetridesc.pfinalverts;
 mtriangle_t *t=r_affinetridesc.ptriangles;
 finalvert_t *a=&v[t->vertindex[0]],*b=&v[t->vertindex[1]],*c=&v[t->vertindex[2]];
 int d=(a->v[1]-b->v[1])*(a->v[0]-c->v[0])-(a->v[0]-b->v[0])*(a->v[1]-c->v[1]);
 calls++;if(d>=0) {rejected++;return;}
 hash_bytes(&sw_hash,a->v,sizeof(a->v));hash_bytes(&sw_hash,b->v,sizeof(b->v));
 hash_bytes(&sw_hash,c->v,sizeof(c->v));emitted++;
}
/* FINAL */
/* TRIANGLE */
/* CLIPPED */
static void submit_inbounds(mtriangle_t *ptri) {
 int loop;for(loop=0;loop<1;loop++) {
 /* INBOUNDS */
 }
}
'''


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--cc', default='gcc')
    args = parser.parse_args()
    alias = (ROOT / 'source/r_alias.c').read_text()
    clip = (ROOT / 'source/r_aclip.c').read_text()
    clip = '\n'.join(line for line in clip.splitlines() if not line.startswith('#include "'))
    # The first matching signature may be a profiling wrapper; use the body with vertices.
    start = alias.index('static int R_AliasProbeFinalTriangle(finalvert_t *source[3],\n\tint facesfront, int seam_already_fixed)\n{\n\tps2_gs_alias_probe_vertex_t')
    support = SUPPORT.replace('/* FINAL */', function(alias[start:], 'static int R_AliasProbeFinalTriangle('))
    support = support.replace('/* TRIANGLE */', function(alias, 'static int R_AliasProbeTriangle(mtriangle_t *triangle)'))
    support = support.replace('/* CLIPPED */', function(alias, 'int R_AliasProbeClippedTriangle('))
    start = alias.index('{\t// totally unclipped', alias.index('void R_AliasPreparePoints (void)\n{'))
    end = alias.index('D_PolysetDraw ();', start) + len('D_PolysetDraw ();')
    support = support.replace('/* INBOUNDS */', alias[start + len('{\t// totally unclipped'):end])
    harness = HARNESS
    harness = harness.replace(function(harness, 'static void D_PolysetDraw(void)'), '')
    harness = harness.replace(function(harness, 'static int R_AliasProbeClippedTriangle('), '')
    harness = harness.replace('/* ACTUAL_CLIP_SOURCE */', support + '\n' + clip)
    harness = harness.replace('int weapon, int direct)', 'int weapon, int direct, int winding, int failure)')
    harness = harness.replace('r_drawpolys = direct;', 'r_drawpolys = direct; fail_capture=failure==1; r_alias_probe_model_ready=failure!=2;')
    begin = harness.index('    R_AliasClipTriangle(&tri);')
    end = harness.index('\n}\nint main', begin)
    harness = harness[:begin] + r'''
    if(winding==1) {tri.vertindex[1]=2;tri.vertindex[2]=1;}
    if(winding==2) tri.vertindex[2]=tri.vertindex[1];
    if(which==6) submit_inbounds(&tri);else R_AliasClipTriangle(&tri);
''' + harness[end:]
    begin = harness.index('int main(void)')
    harness = harness[:begin] + r'''
int main(void) {
 int i,w,d,reverse,fail;
 for(i=0;i<7;i++) for(w=0;w<2;w++) for(d=0;d<2;d++)
 for(reverse=0;reverse<3;reverse++) for(fail=0;fail<3;fail++)
 run_case(i,w,d,reverse,fail);
 printf("%llu %llu %u %u %u\n",(unsigned long long)sw_hash,
 (unsigned long long)gs_hash,emitted,calls,rejected);
 return 0;
}
'''
    out = ROOT / 'build/test-alias-reuse-cull'
    out.mkdir(parents=True, exist_ok=True)
    src = out / 'test.c'
    src.write_text(harness)
    env = os.environ.copy()
    env['PATH'] = str(Path(args.cc).resolve().parent) + os.pathsep + env['PATH']
    results = []
    for fix in (False, True):
        exe = out / ('new.exe' if fix else 'old.exe')
        flags = ['-DPS2_GS_ALIAS_REUSE_CULL'] if fix else []
        subprocess.run([args.cc, '-std=c99', '-O2', *flags, str(src), '-o', str(exe)], check=True, env=env)
        results.append(subprocess.check_output([str(exe)], env=env, text=True).split())
    assert results[0][:3] == results[1][:3], results
    assert int(results[1][3]) < int(results[0][3]), results
    assert int(results[1][4]) == 0, results
    print('PASS: 252 cases; identical visible SW/GS payloads, failure fallback and order')
    print('Software calls:', results[0][3], '->', results[1][3])


if __name__ == '__main__':
    main()
