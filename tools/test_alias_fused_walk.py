"""Actual alias preparation and both Software triangle loops, with sink stubs."""
import argparse
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
HARNESS = r'''
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <stddef.h>
typedef unsigned char byte;
typedef struct {int v[6],flags;float gs_x,gs_y;} finalvert_t;
typedef struct {int facesfront,vertindex[3];} mtriangle_t;
typedef struct {int dummy;} stvert_t;
typedef struct {float x,y,s,t;int light,inverse_z;} ps2_gs_alias_probe_vertex_t;
#define PS2_GS_ALIAS_PROBE
#define PS2_GS_ALIAS_DIRECT
#define PS2_GS_EXCLUSIVE_OWNERSHIP
#define PS2_GS_ALIAS_VISIBILITY_MASK
#define PS2_GS_ALIAS_ATOMIC_OWNERSHIP
#define PS2_GS_SOFTWARE_DEPTH_UPLOAD
#define PS2_GS_VIEWMODEL_DIRECT
#define PS2_GS_VIEWMODEL_CLIPPED_CAPTURE
#define PS2_GS_ALIAS_REUSE_CULL
#define PS2_GS_ALIAS_SUBPIXEL_XY
#define ALIAS_GS_OWNED 1
#define ALIAS_GS_NOT_OWNED 0
#define ALIAS_GS_CULLED 2
#define ALIAS_ONSEAM 32
static struct {int stverts,triangles;stvert_t st[9];mtriangle_t tris[64];} model;
#define paliashdr (&model)
static struct {int numverts,numtris;} mdl,*pmdl=&mdl;
static finalvert_t verts[9], *pfinalverts=verts;
static int r_anumverts,r_drawpolys,r_dowarp,key_dest,key_game=1;
static struct {int viewent;} cl;
static int world,*currententity;
static struct {int drawtype,seamfixupX16,numtriangles;finalvert_t *pfinalverts;mtriangle_t *ptriangles;} r_affinetridesc;
static byte colormap[65536],*acolormap=colormap,*d_pcolormap;
static int d_xdenom,r_p0[6],r_p1[6],r_p2[6];
static int r_alias_probe_model_ready,r_alias_inline_capture,r_alias_inline_ok;
static int attempts,fail_at,queue_count,commits,aborts,inline_calls;
static uint64_t sw_hash,gs_hash;
static unsigned long long digest=1469598103934665603ULL;
static void hash(uint64_t *h,const void *p,size_t n) {
 const byte *b=p;while(n--) {*h^=*b++;*h*=1099511628211ULL;}
}
static int PS2_GS_AliasProbeTriangle(const ps2_gs_alias_probe_vertex_t *v,int weapon) {
 (void)weapon;attempts++;inline_calls+=r_alias_inline_capture;
 if(fail_at>=0 && attempts>fail_at) return 0;
 hash(&gs_hash,v,3*sizeof(*v));queue_count++;return 1;
}
static void PS2_GS_AliasProbeAbortModel(void) {aborts++;queue_count=0;}
static void PS2_GS_AliasProbeCommitModel(void) {commits++;}
static void R_AliasTransformAndProjectFinalVerts(finalvert_t *fv,stvert_t *st) {(void)fv;(void)st;}
static void D_PolysetDrawFinalVerts(finalvert_t *fv,int n) {hash(&sw_hash,fv,n*sizeof(*fv));}
static void D_PolysetRecursiveTriangle(int *a,int *b,int *c) {
 hash(&sw_hash,a,6*sizeof(int));hash(&sw_hash,b,6*sizeof(int));hash(&sw_hash,c,6*sizeof(int));
}
static void D_PolysetSetEdgeTable(void) {}
static void D_RasterizeAliasPolySmooth(void) {
 hash(&sw_hash,r_p0,sizeof r_p0);hash(&sw_hash,r_p1,sizeof r_p1);hash(&sw_hash,r_p2,sizeof r_p2);
 hash(&sw_hash,&d_xdenom,sizeof d_xdenom);
}
/* FINAL */
/* CAPTURE */
/* TRIANGLE */
/* SUBDIV */
/* NONSUBDIV */
static void D_PolysetDraw(void) {
 if(currententity==&cl.viewent && !r_dowarp) return; /* capture-only weapon */
 if(r_affinetridesc.drawtype) D_DrawSubdiv();else D_DrawNonSubdiv();
}
/* PREP */
int main(void) {
 int test,i;
 for(test=0;test<4096;test++) {
  sw_hash=gs_hash=1469598103934665603ULL;attempts=queue_count=commits=aborts=0;
  r_alias_inline_capture=0;r_alias_probe_model_ready=(test&1)!=0;
  currententity=(test&2)?&cl.viewent:&world;
  r_dowarp=(test&4)!=0;key_dest=(test&8)?0:1;r_drawpolys=(test&16)!=0;
  fail_at=(test&32)?(test/64)%6:-1;
  r_affinetridesc.drawtype=(test&64)!=0;r_affinetridesc.seamfixupX16=32<<16;
  mdl.numverts=9;mdl.numtris=(test/128)%32;
  model.stverts=offsetof(__typeof__(model),st);model.triangles=offsetof(__typeof__(model),tris);
  memset(verts,0,sizeof verts);
  for(i=0;i<9;i++) {
   verts[i].v[0]=20+(i%3)*20;verts[i].v[1]=20+(i/3)*20;
   verts[i].v[2]=(i+1)<<16;verts[i].v[3]=(9-i)<<16;
   verts[i].v[4]=100+i;verts[i].v[5]=3000000+i*65536;
   verts[i].flags=(i%2)?ALIAS_ONSEAM:0;
   verts[i].gs_x=verts[i].v[0]+0.25f;verts[i].gs_y=verts[i].v[1]+0.5f;
  }
  for(i=0;i<mdl.numtris;i++) {
   model.tris[i]=(mtriangle_t){i%2,{0,(i%3==0)?3:1,(i%3==0)?1:(i%3==1)?3:1}};
  }
  R_AliasPrepareUnclippedPoints();
  assert(r_alias_inline_capture==0);
  /* Recursive seam correction must be restored before the next face. */
  for(i=0;i<9;i++) assert(verts[i].v[2]==(i+1)<<16);
  hash(&digest,&sw_hash,sizeof sw_hash);hash(&digest,&gs_hash,sizeof gs_hash);
  hash(&digest,&attempts,sizeof attempts);hash(&digest,&queue_count,sizeof queue_count);
  hash(&digest,&commits,sizeof commits);hash(&digest,&aborts,sizeof aborts);
 }
#ifdef PS2_GS_ALIAS_FUSED_WALK
 assert(inline_calls>0);
#else
 assert(inline_calls==0);
#endif
 printf("%llu\n",digest);return 0;
}
'''


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--cc', default='gcc')
    args = parser.parse_args()
    alias = (ROOT / 'source/r_alias.c').read_text()
    poly = (ROOT / 'source/d_polyse.c').read_text()
    start = alias.index('static int R_AliasProbeFinalTriangle(finalvert_t *source[3],\n\tint facesfront, int seam_already_fixed)\n{\n\tps2_gs_alias_probe_vertex_t')
    code = HARNESS.replace('/* FINAL */', function(alias[start:], 'static int R_AliasProbeFinalTriangle('))
    for marker, source, sig in [
        ('CAPTURE', alias, 'void R_AliasCaptureRasterTriangle('),
        ('TRIANGLE', alias, 'static int R_AliasProbeTriangle(mtriangle_t *triangle)'),
        ('PREP', alias, 'void R_AliasPrepareUnclippedPoints (void)\n{'),
        ('SUBDIV', poly, 'void D_DrawSubdiv (void)\n{'),
        ('NONSUBDIV', poly, 'void D_DrawNonSubdiv (void)\n{'),
    ]:
        code = code.replace(f'/* {marker} */', function(source, sig))
    out = ROOT / 'build/test-alias-fused-walk'
    out.mkdir(parents=True, exist_ok=True)
    src = out / 'test.c'
    src.write_text(code)
    env = os.environ.copy()
    env['PATH'] = str(Path(args.cc).resolve().parent) + os.pathsep + env['PATH']
    results = []
    for enabled in (False, True):
        exe = out / ('fused.exe' if enabled else 'baseline.exe')
        flags = ['-DPS2_GS_ALIAS_FUSED_WALK'] if enabled else []
        subprocess.run([args.cc, '-std=gnu99', '-O2', *flags, str(src), '-o', str(exe)], check=True, env=env)
        results.append(subprocess.check_output([str(exe)], text=True, env=env))
    assert results[0] == results[1], results
    print('PASS: 4096 cases, both raster loops; identical SW/GS streams, queue outcomes and seam restoration')


if __name__ == '__main__':
    main()
