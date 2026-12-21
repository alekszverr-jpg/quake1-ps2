"""Production capture-only dispatch, native-frame eligibility and full recovery."""
import os
from pathlib import Path
import subprocess
from test_alias_fused_walk import HARNESS
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
alias = (ROOT/'source/r_alias.c').read_text()
poly = (ROOT/'source/d_polyse.c').read_text()
main = (ROOT/'source/r_main.c').read_text()
vid = (ROOT/'source/vid_ps2.c').read_text()
env = os.environ.copy()
env['PATH'] = 'C:/msys64/mingw64/bin;' + env['PATH']
out = ROOT/'build/test-alias-defer-raster'
out.mkdir(exist_ok=True)

def run(name, code):
    (out/f'{name}.c').write_text(code)
    subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=gnu99','-O2','-Wall',str(out/f'{name}.c'),'-o',str(out/f'{name}.exe')],check=True,env=env)
    subprocess.run([str(out/f'{name}.exe')],check=True,env=env)

h = HARNESS.replace('#define PS2_GS_ALIAS_PROBE', '''#define PS2_GS_ALIAS_DEFER_RASTER
#define PS2_GS_VIEWMODEL_PREFLIGHT
#define PS2_GS_ALIAS_FUSED_WALK
static int r_alias_capture_only,r_viewmodel_capture_only,r_viewmodel_software_draws;
typedef struct {int dummy;} spanpackage_t;
#define CACHE_SIZE 16
#define DPS_MAXSPANS 1
static spanpackage_t *a_spans;
#define PS2_GS_ALIAS_PROBE''')
start = alias.index('static int R_AliasProbeFinalTriangle(finalvert_t *source[3],\n\tint facesfront, int seam_already_fixed)\n{\n\tps2_gs_alias_probe_vertex_t')
h = h.replace('/* FINAL */',function(alias[start:],'static int R_AliasProbeFinalTriangle('))
for marker,src,sig in (
    ('CAPTURE',alias,'void R_AliasCaptureRasterTriangle('),
    ('TRIANGLE',alias,'static int R_AliasProbeTriangle(mtriangle_t *triangle)'),
    ('SUBDIV',poly,'void D_DrawSubdiv (void)\n{'),
    ('NONSUBDIV',poly,'void D_DrawNonSubdiv (void)\n{'),
    ('PREP',alias,'void R_AliasPrepareUnclippedPoints (void)\n{')):
    h = h.replace(f'/* {marker} */',function(src,sig))
old_dispatch = function(h,'static void D_PolysetDraw(void) {')
h = h.replace(old_dispatch,function(poly,'void D_PolysetDraw (void)\n{'))
# Keep the production final-vertex early guards; replace the raster sink only.
guard = function(poly,'void D_PolysetDrawFinalVerts (finalvert_t *fv, int numverts)\n{').split('\n\t#ifdef PS2_ENT_PROFILE\n\tprofile_previous')[0]
h = h.replace('static void D_PolysetDrawFinalVerts(finalvert_t *fv,int n) {hash(&sw_hash,fv,n*sizeof(*fv));}',
    guard+'\n hash(&sw_hash,fv,numverts*sizeof(*fv));\n}')
h = h.replace('r_dowarp=(test&4)!=0;key_dest=(test&8)?0:1;r_drawpolys=(test&16)!=0;',
    'r_dowarp=0;key_dest=1;r_drawpolys=0;r_alias_capture_only=0;r_viewmodel_capture_only=(currententity==&cl.viewent);')
h = h.replace('R_AliasPrepareUnclippedPoints();\n  assert', '''R_AliasPrepareUnclippedPoints();
  uint64_t expected_gs=gs_hash;
  int expected_attempts=attempts,expected_queue=queue_count,expected_commits=commits,expected_aborts=aborts;
  sw_hash=gs_hash=1469598103934665603ULL;attempts=queue_count=commits=aborts=0;
  r_alias_capture_only=1;
  r_alias_probe_model_ready=(test&1)!=0;
  R_AliasPrepareUnclippedPoints();
  assert(sw_hash==1469598103934665603ULL);
  assert(gs_hash==expected_gs && attempts==expected_attempts && queue_count==expected_queue);
  assert(commits==expected_commits && aborts==expected_aborts);
  assert''')
h = h.replace('printf("%llu\\n",digest);return 0;',
    'puts("PASS: 4096 production capture-only/normal model comparisons; same GS vertices, queues and seams, no raster sink calls");return 0;')
run('capture',h)

# Exercise the actual clipped fan path with the production raster early guard.
# The sink compares every clipped vertex before the capture-only return.
from test_viewmodel_clipped_capture import HARNESS as CLIP_HARNESS
clip = (ROOT/'source/r_aclip.c').read_text()
clip = '\n'.join(line for line in clip.splitlines() if not line.startswith('#include "'))
clip_h = CLIP_HARNESS.replace('#define PS2_GS_ALIAS_PROBE',
    '#define PS2_GS_VIEWMODEL_CLIPPED_CAPTURE\nstatic int r_alias_capture_only, visits;\n#define PS2_GS_ALIAS_PROBE')
clip_h = clip_h.replace('++sw_count;', '++visits;')
clip_h = clip_h.replace('assert(sw_count == gs_count);', 'assert(visits == gs_count);')
early_guard = function(poly,'void D_PolysetDraw (void)\n{').split('#ifdef PS2_GS_ALIAS_DEFER_RASTER')[1].split('#endif')[0].strip()
clip_h = clip_h.replace('        assert(v->v[5] > 0);\n    }\n}',
    '        assert(v->v[5] > 0);\n    }\n'+early_guard+'\n    ++sw_count;\n}')
clip_h = clip_h.replace('sw_count = gs_count = 0;', 'sw_count = gs_count = visits = 0;')
clip_h = clip_h.replace('assert(sw_count > 0);', 'assert(visits > 0);\n    assert(sw_count == (r_alias_capture_only ? 0 : visits));')
clip_h = clip_h.replace('expect_capture ? sw_count : 0', 'expect_capture ? visits : 0')
clip_h = clip_h.replace('                run_case(i, weapon, direct);',
    '                for (r_alias_capture_only=0; r_alias_capture_only<2; r_alias_capture_only++)\n                    run_case(i, weapon, direct);')
clip_h = clip_h.replace('PASS: 24 clipping/owner cases, fan attributes and seam correction',
    'PASS: 48 clipped capture-only/normal fan cases, identical attributes and seam correction')
run('clipped',clip_h.replace('/* ACTUAL_CLIP_SOURCE */',clip))

prefix = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct {int type;} model_t;
typedef struct {model_t *model;} entity_t;
enum {mod_alias,mod_sprite,mod_brush};
static model_t alias_model={mod_alias},sprite_model={mod_sprite},brush_model={mod_brush};
static entity_t cl_entities[4],entities[4],*cl_visedicts[4];
static struct {int viewentity;} cl;
static int key_dest,key_game=1,r_dowarp,cl_numvisedicts,particles,mode,ready;
static struct {int value;} r_drawentities={1};
static int r_alias_software_only,r_alias_defer_status,r_amodels_drawn,r_alias_capture_only;
static int replay_calls,begin_calls,end_calls,timing,finalized;
static float de_time2;
static int R_HasActiveParticles(void){return particles;}
static int PS2_GS_WorldDebugMode(void){return mode;}
static int PS2_GS_WorldFrameColourReady(void){assert(finalized);return ready;}
#define R_COLLECT_DETAILED_TIMINGS() (timing)
static float Sys_FloatTime(void){static float clock;return clock+=0.01f;}
static void VID_PS2_EntityCaptureBegin(void){begin_calls++;assert(r_alias_software_only && !r_alias_capture_only);}
static void R_DrawEntitiesOnList(void){assert(finalized && r_alias_software_only);replay_calls++;r_amodels_drawn+=3;}
static void VID_PS2_EntityCaptureEnd(void){end_calls++;assert(r_alias_software_only);}
static unsigned char entity_overlay[64],*ps2_alias_write_mask;
static int entity_overlay_active,ps2_alias_write_bounds_active,entity_overlay_previous_min,entity_overlay_previous_max;
'''
code = prefix+function(main,'static int R_AliasCanDeferFrame(void)\n{')+'\n'+function(main,'static void R_AliasResolveDeferredEntities(int deferred, int models_before)\n{')+'\n'+function(vid,'void VID_PS2_EntityCaptureDeferred(void)\n{')+r'''
int main(void){
 for(int test=0;test<1024;test++){
  key_dest=test&1;r_dowarp=(test>>1)&1;r_drawentities.value=(test>>2)&1;
  particles=(test>>3)&1;mode=(test>>4)%5;cl_numvisedicts=3;
  entities[0].model=&alias_model;entities[1].model=(test&128)?&sprite_model:&brush_model;
  entities[2].model=(test&256)?NULL:&alias_model;
  cl_visedicts[0]=&entities[0];cl_visedicts[1]=&entities[1];cl_visedicts[2]=&entities[2];
  int expected=key_dest==key_game && !r_dowarp && r_drawentities.value && !particles && mode!=1 && !(test&384);
  assert(R_AliasCanDeferFrame()==expected);
  cl_visedicts[1]=&cl_entities[cl.viewentity];
  expected=key_dest==key_game && !r_dowarp && r_drawentities.value && !particles && mode!=1 && !(test&256);
  assert(R_AliasCanDeferFrame()==expected);
 }
 entity_overlay_previous_min=3;entity_overlay_previous_max=19;
 entity_overlay[3]=55;entity_overlay_active=1;ps2_alias_write_mask=entity_overlay;ps2_alias_write_bounds_active=1;
 VID_PS2_EntityCaptureDeferred();
 assert(!entity_overlay_active && !ps2_alias_write_mask && !ps2_alias_write_bounds_active);
 assert(entity_overlay_previous_min==3 && entity_overlay_previous_max==19 && entity_overlay[3]==55);
 for(int deferred=0;deferred<2;deferred++)for(ready=0;ready<2;ready++)for(timing=0;timing<2;timing++){
  finalized=1;replay_calls=begin_calls=end_calls=0;r_alias_software_only=r_alias_capture_only=0;
  r_amodels_drawn=14;de_time2=10;
  R_AliasResolveDeferredEntities(deferred,7);
  int replay=deferred && !ready;
  assert(replay_calls==replay && begin_calls==replay && end_calls==replay);
  assert(r_alias_defer_status==(!deferred?3:ready?1:2));
  assert(r_amodels_drawn==(replay?10:14));
  assert(!r_alias_software_only && !r_alias_capture_only);
  assert(timing && replay?de_time2>10:de_time2==10);
 }
 puts("PASS: 1024 production eligibility cases, atomic replay/timing/reset and stale overlay invalidation");
}
'''
run('lifecycle',code)
# Recovery must execute before lazy world colour and weapon software recovery.
render = function(main,'void R_RenderView_ (void)\n{')
assert render.index('R_AliasResolveDeferredEntities(alias_deferred') < render.index('D_PS2_LazyResolve()')
assert render.index('R_AliasResolveDeferredEntities(alias_deferred') < render.index('r_viewmodel_software_only = 1;')
assert render.count('R_DrawParticles ();')==1
print('PASS: production replay order and single particle simulation pass')
