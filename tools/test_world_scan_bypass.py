"""Production capture/recovery contracts for the opt-in static BSP path."""
import os, subprocess
from pathlib import Path
from test_viewmodel_full_capture import function
ROOT = Path(__file__).resolve().parents[1]
edge = (ROOT/'source/d_edge.c').read_text()
main = (ROOT/'source/r_main.c').read_text()
out = ROOT/'build/test-world-scan-bypass'; out.mkdir(exist_ok=True)
env = os.environ.copy(); env['PATH'] = 'C:/msys64/mingw64/bin;'+env['PATH']
code = r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
typedef float vec3_t[3];
#define DotProduct(a,b) ((a)[0]*(b)[0]+(a)[1]*(b)[1]+(a)[2]*(b)[2])
#define PS2_GS_WORLD_PROBE_MAX_VERTS 32
#define PS2_WORLD_FORCE(reason) PS2_GS_WorldFrameForceSoftware()
#define SURF_DRAWSKY 1
#define SURF_DRAWBACKGROUND 2
#define SURF_DRAWTURB 4
typedef struct {vec3_t normal;float dist;} plane_t;
typedef struct {int width,height,offsets[4];} texture_t;
typedef struct {texture_t *texture;} texinfo_t;
typedef struct {int numverts;} poly_t;
typedef struct {poly_t *ps2_gs_poly;plane_t *plane;int flags;texinfo_t *texinfo;} msurface_t;
typedef struct {void *data;} surf_t;
static vec3_t modelorg,r_origin,transformed_modelorg;
static float d_zistepu,d_zistepv,d_ziorigin,d_sdivzorigin,d_sdivzstepu,d_sdivzstepv;
static float d_tdivzorigin,d_tdivzstepu,d_tdivzstepv;
static float xscaleinv=.01f,yscaleinv=.02f,xcenter=320,ycenter=112;
static int miplevel,sadjust,tadjust,visible=1,owned=1,forced,ordinary,water,gradients;
static void TransformVector(const vec3_t a,vec3_t b){memcpy(b,a,sizeof(vec3_t));}
static void PS2_GS_WorldFrameForceSoftware(void){forced++;}
static int PS2_GS_ZeroSpanPolygonVisible(msurface_t *f){return visible;}
static void D_CalcGradients(msurface_t *f){gradients++;assert(miplevel==0);}
static texture_t *R_TextureAnimation(texture_t *t){return t;}
static int PS2_GS_ConsiderWorldSurface(surf_t *s,msurface_t *f,texture_t *t,int slot,int brush,
 const vec3_t origin,const void *key,int w,int h,const unsigned char *pixels){
 assert(s->data==f && !brush && !slot && t==key && w==t->width && h==t->height);
 ordinary++;return owned;
}
static int PS2_GS_QueueWaterPolygon(msurface_t *f,const unsigned char *pixels,const float *p){
 assert(p[0]==d_ziorigin && p[1]==d_zistepu && p[2]==d_zistepv);water++;return 1;
}
static int r_world_scan_recovery,r_world_scan_status,r_world_native_attempt;
static float rw_time1=1,rw_time2=2,db_time1=3,db_time2=4,se_time1=5,se_time2=6;
static int sequence,scan,simulation,entity_draw,cleared,lazy,depth;
static void PS2_GS_TextureCacheBeginFrame(void){assert(sequence==0);sequence=1;cleared++;}
static void D_PS2_LazyBegin(void){assert(sequence==1);sequence=2;lazy++;}
static void D_PS2_DepthBegin(int on){assert(!on && sequence==2);sequence=3;depth++;}
static void R_EdgeDrawing(void){
 assert(r_world_scan_recovery && sequence==3);sequence=4;scan++;
 r_world_native_attempt=0;rw_time1=rw_time2=db_time1=db_time2=se_time1=se_time2=100;
}
'''
code += function(edge, 'void D_PS2_CaptureWorldFace(msurface_t *face)')
code += '\n'+function(main, 'static void R_WorldRecoverScan(void)')
code += r'''
int main(void){
 plane_t plane={{.25f,-.5f,1},20};poly_t poly={4};texture_t texture={64,64,{0}};
 texinfo_t info={&texture};msurface_t face={&poly,&plane,0,&info};
 for(int n=0;n<4096;n++){
  forced=ordinary=water=gradients=0;visible=1;owned=1;
  modelorg[0]=(n%11)*.1f;modelorg[1]=(n%13)*.1f;modelorg[2]=(n%17)*.1f;
  D_PS2_CaptureWorldFace(&face);assert(ordinary==1 && !forced && gradients==1);
  float inv=1/(plane.dist-DotProduct(modelorg,plane.normal));
  float x=n%640,y=n%224;
  float expected=(plane.normal[2]+(x-xcenter)*plane.normal[0]*xscaleinv-
    (y-ycenter)*plane.normal[1]*yscaleinv)*inv;
  assert(fabsf(d_ziorigin+x*d_zistepu+y*d_zistepv-expected)<1e-6f);
 }
 ordinary=water=gradients=forced=0;visible=0;
 D_PS2_CaptureWorldFace(&face);assert(!ordinary && !gradients && !forced);
 visible=-1;D_PS2_CaptureWorldFace(&face);assert(forced==1);
 visible=1;face.flags=SURF_DRAWSKY;D_PS2_CaptureWorldFace(&face);assert(forced==2);
 face.flags=0;poly.numverts=33;D_PS2_CaptureWorldFace(&face);assert(forced==3);
 poly.numverts=4;face.flags=SURF_DRAWTURB;D_PS2_CaptureWorldFace(&face);assert(water==1);
 face.flags=0;owned=0;D_PS2_CaptureWorldFace(&face);assert(forced==4);
 plane.dist=DotProduct(modelorg,plane.normal);D_PS2_CaptureWorldFace(&face);assert(forced==5);
 forced=0;r_world_native_attempt=1;R_WorldRecoverScan();
 assert(forced==2 && scan==1 && cleared==1 && lazy==1 && depth==1);
 assert(!r_world_native_attempt && !r_world_scan_recovery && r_world_scan_status==3);
 assert(!simulation && !entity_draw && sequence==4);
 assert(rw_time1==1 && rw_time2==2 && db_time1==3 && db_time2==4 && se_time1==5 && se_time2==6);
 puts("PASS: 4096 production plane captures, clipped/unsupported/water/reject routing and world-only recovery");
}
'''
(out/'capture.c').write_text(code)
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2',str(out/'capture.c'),'-o',str(out/'capture.exe')],check=True,env=env)
subprocess.run([str(out/'capture.exe')],check=True,env=env)
# Actual profile and full benchmark screen, adapted from the A234Z harness.
if not (ROOT/'build/test-world-depth-defer/profile.c').exists():
 subprocess.run(['python', str(ROOT/'tools/test_world_depth_defer.py')], check=True, env=env)
profile = (ROOT/'build/test-world-depth-defer/profile.c').read_text()
profile = profile.replace('#define PS2_WORLD_DEPTH_DEFER', '#define PS2_WORLD_DEPTH_DEFER\n#define PS2_WORLD_SCAN_BYPASS')
profile = profile.replace('static double frame_profile_previous;', 'int r_world_scan_status; unsigned ps2_world_scan_counts[3];\nstatic unsigned bench_world_scan_counts[3]={2,1,1};\nstatic double frame_profile_previous;')
profile = profile.replace('"A234Z"', '"A235B"').replace('"Z SKIP 2 REPLAY 1 FULL 1"', '"WORLD DIRECT 2 EARLY 1 LATE 1"')
# Re-extract functions to include current production code, rather than stale generated bodies.
for signature, source in [('void PS2_FrameProfileReset(void)',(ROOT/'source/vid_ps2.c').read_text()),
 ('void PS2_FrameProfileRecord(double now, const double *stages, int eligible)',(ROOT/'source/vid_ps2.c').read_text()),
 ('qboolean CL_PS2_DrawBenchmarkResults(void)',(ROOT/'source/cl_demo.c').read_text().split('#else\nstatic int ps2_bench_run;', 1)[-1])]:
 profile = profile.replace(function(profile,signature), function(source,signature))
profile = profile.replace('ps2_depth_defer_status=status;PS2_FrameProfileRecord', 'r_world_scan_status=status-1;ps2_depth_defer_status=status;PS2_FrameProfileRecord')
profile = profile.replace('ps2_depth_defer_status=0;PS2_FrameProfileRecord', 'r_world_scan_status=0;for(int i=0;i<3;i++)assert(ps2_world_scan_counts[i]==1);ps2_depth_defer_status=0;PS2_FrameProfileRecord')
profile = profile.replace('puts("PASS: production sample/reset and actual A234Z screen routing, counters and bounds");', 'for(int i=0;i<3;i++)assert(!ps2_world_scan_counts[i]);puts("PASS: production A235B screen, outcome sampling/reset and bounds");')
(out/'profile.c').write_text(profile)
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2','-I',str(ROOT/'source'),str(out/'profile.c'),'-o',str(out/'profile.exe')],check=True,env=env)
subprocess.run([str(out/'profile.exe')],check=True,env=env)
render = function(main,'void R_RenderView_ (void)')
assert render.index('R_WorldRecoverScan();') < render.index('D_PS2_DepthResolve(alias_deferred') < render.index('R_AliasResolveDeferredEntities')
assert render.count('R_DrawParticles ();') == 1
recovery = function(main,'static void R_WorldRecoverScan(void)')
assert 'R_DrawEntities' not in recovery and 'R_DrawParticles' not in recovery
edges = function(main,'void R_EdgeDrawing (void)')
assert edges.index('R_WorldHasBrush()') < edges.index('R_DrawBEntitiesOnList ();')
assert '&& !r_world_native_attempt' in edges and 'goto ps2_world_restart;' in edges
print('PASS: early brush retry, late restore before CPU consumers, one particle simulation')
