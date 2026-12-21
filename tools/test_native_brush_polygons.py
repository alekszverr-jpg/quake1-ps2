"""Exercise actual lit brush polygon capture and the native routing gates."""
import os, subprocess
from pathlib import Path
from test_viewmodel_full_capture import function
ROOT=Path(__file__).resolve().parents[1]
edge=(ROOT/'source/d_edge.c').read_text()
main=(ROOT/'source/r_main.c').read_text()
out=ROOT/'build/test-native-brush';out.mkdir(exist_ok=True)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
code=r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#define PS2_GS_DIRECT_POLY_WORLD
#define PS2_GS_GLQUAKE_WORLD
#define PS2_GS_TURBULENT_DEPTH_FIX
#define PS2_GS_TURBULENT_ST_REBASE
#define PS2_GS_TURBULENT_FULL_POLYGONS
#define PS2_GS_DIRECT_DISABLE_DLIGHTS
#define PS2_NATIVE_BRUSH_POLYGONS
#define PS2_GS_BRUSH_DIAGNOSTICS
#define PS2_GS_WORLD_PROBE_MAX_VERTS 32
#define MAXLIGHTMAPS 4
#define SURF_DRAWTURB 1
#define SURF_DRAWSKY 2
#define NEAR_CLIP 5.0f
#define PS2_GS_WORLD_COORD(v) ((unsigned short)(floorf((v)*16+.5f)+32768))
#define DotProduct(a,b) ((a)[0]*(b)[0]+(a)[1]*(b)[1]+(a)[2]*(b)[2])
#define VectorSubtract(a,b,c) do{for(int _i=0;_i<3;_i++)(c)[_i]=(a)[_i]-(b)[_i];}while(0)
typedef float vec3_t[3];
typedef struct {vec3_t vecs[2];} dummy_t;
typedef struct {float vecs[2][4];float mipadjust;} texinfo_t;
typedef struct {int offsets[4];} texture_t;
typedef struct {int flags,texturemins[2],extents[2],dlightframe;texinfo_t *texinfo;
 texture_t *unused;unsigned char *samples,styles[4];void *cachespots[4];} msurface_t;
typedef struct {int width,height;unsigned char data[2048];} surfcache_t;
typedef struct {vec3_t position;float u,v,zi;} polyvert_t;
typedef struct {unsigned short x,y;float q,s,t,lightmap_s,lightmap_t;} ps2_gs_screen_vertex_t;
static struct {msurface_t *pcurrentface;int numverts;float nearzi;polyvert_t *pverts;} r_polydesc;
static struct {int id;} cl_entities[1],brush_entity,*currententity=&brush_entity;
static vec3_t modelorg;
static float rot[3][3],scale_for_mip=1;
#define vpn rot[2]
static int d_lightstylevalue[256],r_framecount=17,chosen_mip;
static struct {int ambientlight;} r_refdef={8};
static surfcache_t cache={64,32,{0}},*cache_result=&cache;
static int candidate,reject,ready,drawn,cache_calls,world_calls;
static int r_world_native_attempt=1;
static ps2_gs_screen_vertex_t captured[32];
static int captured_count,captured_mip;
static void TransformVector(const vec3_t a,vec3_t b){for(int i=0;i<3;i++)b[i]=DotProduct(a,rot[i]);}
static void PS2_GS_BrushSurfaceDrawn(void){drawn++;}
static void PS2_GS_BrushCaptureCandidate(void){candidate++;}
static void PS2_GS_BrushCaptureReject(void){reject++;}
static void PS2_GS_WorldBatchCandidate(void){world_calls++;}
static void PS2_GS_WorldBatchReject(void){world_calls++;}
static void PS2_GS_WorldBatchUVReject(void){world_calls++;}
static void PS2_GS_WorldBatchNearReject(void){world_calls++;}
static int D_MipLevelForScale(float f){return chosen_mip;}
static surfcache_t *D_CacheSurface(msurface_t *s,int mip){
 assert(mip==chosen_mip);assert(s->dlightframe==(r_world_native_attempt?17:-1));cache_calls++;return cache_result;
}
static int PS2_GS_TurbulentDirectPolygonCapture(const unsigned char *p,
 const ps2_gs_screen_vertex_t *v,int n){assert(0);return 0;}
static int PS2_GS_BrushBatchAdd(int slot,const void *key,int width,int height,const unsigned char *pixels,
 int lw,int lh,const unsigned char *samples,const unsigned char *styles,const int *scales,
 int ambient,int dynamic,msurface_t *surface,const ps2_gs_screen_vertex_t *v,int n,int clipped,int safe){
 assert(!slot && key==&surface->cachespots[chosen_mip]);assert(width==64 && height==32 && pixels==cache.data);
 assert(lw==5 && lh==3 && samples==surface->samples && ambient==8 && dynamic==1);
 assert(scales[0]==128 && scales[1]==256 && !scales[2] && !scales[3]);
 assert(clipped==1 && safe==1);ready++;captured_count=n;captured_mip=chosen_mip;
 memcpy(captured,v,n*sizeof(*v));return 1;
}
#define PS2_GS_WorldBatchAdd PS2_GS_BrushBatchAdd
'''
# The turbulent branch references texinfo->texture, even though brush water rejects early.
code=code.replace('float mipadjust;} texinfo_t;', 'float mipadjust;struct texture_s *texture;} texinfo_t;')
code=code.replace('typedef struct {int offsets[4];} texture_t;', 'typedef struct texture_s {int offsets[4];} texture_t;')
code+=function(edge,'void D_DrawPoly (void)')
code+=r'''
int main(void){
 texinfo_t info={{{1,.25f,0,12},{0,1,.5f,-8}},1,0};
 msurface_t surface={0,{16,32},{64,32},17,&info,0,0,{0,1,255,255},{0}};
 polyvert_t verts[4];r_polydesc.pcurrentface=&surface;r_polydesc.numverts=4;
 r_polydesc.pverts=verts;r_polydesc.nearzi=.1f;d_lightstylevalue[0]=128;d_lightstylevalue[1]=256;
 for(int test=0;test<4096;test++){
  float angle=(test%360)*.0174532925f,c=cosf(angle),s=sinf(angle);
  memset(rot,0,sizeof(rot));rot[0][0]=c;rot[0][1]=s;rot[1][0]=-s;rot[1][1]=c;rot[2][2]=1;
  modelorg[0]=(test%37)-18;modelorg[1]=(test%19)-9;modelorg[2]=(test%7)-3;
  chosen_mip=test%4;ready=reject=candidate=drawn=cache_calls=0;
  for(int i=0;i<4;i++){
   float x=(i==0 || i==3)?-2:2,y=i<2?-1:1,z=8+(test%121);
   verts[i].position[0]=modelorg[0]+c*x-s*y;verts[i].position[1]=modelorg[1]+s*x+c*y;
   verts[i].position[2]=modelorg[2]+z;
   verts[i].u=320+300*x/z;verts[i].v=112-150*y/z;verts[i].zi=1/z;
  }
  D_DrawPoly();assert(ready==1 && !reject && candidate==1 && drawn==1 && cache_calls==1);
  assert(surface.dlightframe==17 && captured_count==4 && captured_mip==chosen_mip);
  for(int i=0;i<4;i++){
   float rs=DotProduct(verts[i].position,info.vecs[0])+info.vecs[0][3];
   float rt=DotProduct(verts[i].position,info.vecs[1])+info.vecs[1][3];
   assert(captured[i].q==verts[i].zi);
   assert(fabsf(captured[i].s-(rs-16)/(1<<chosen_mip)/64*verts[i].zi)<1e-6f);
   assert(fabsf(captured[i].t-(rt-32)/(1<<chosen_mip)/32*verts[i].zi)<1e-6f);
   assert(captured[i].x==PS2_GS_WORLD_COORD(verts[i].u) && captured[i].y==PS2_GS_WORLD_COORD(verts[i].v));
  }
 }
 int flags[]={SURF_DRAWTURB,SURF_DRAWSKY};
 for(int i=0;i<2;i++){surface.flags=flags[i];reject=ready=cache_calls=0;D_DrawPoly();assert(reject==1 && !ready && !cache_calls);}
 surface.flags=0;r_polydesc.numverts=33;reject=ready=0;D_DrawPoly();assert(reject==1 && !ready);
 r_polydesc.numverts=4;r_world_native_attempt=0;D_DrawPoly();assert(surface.dlightframe==17);r_world_native_attempt=1;
 r_polydesc.numverts=4;cache_result=0;reject=ready=0;D_DrawPoly();assert(reject==1 && !ready && surface.dlightframe==17);
 cache_result=&cache;verts[0].position[2]=modelorg[2]+1;reject=ready=0;D_DrawPoly();assert(reject==1 && !ready);
 puts("PASS: 4096 actual brush cache/UV/depth captures under rotation/translation, mip selection, and unsupported/near/cache rejection");
}
'''
(out/'brush.c').write_text(code)
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2',str(out/'brush.c'),'-o',str(out/'brush.exe')],check=True,env=env)
subprocess.run([str(out/'brush.exe')],check=True,env=env)
subprocess.run(['gcc','-std=c99','-O2','-DPS2_A319B',str(out/'brush.c'),'-o',str(out/'a319b.exe')],check=True,env=env)
subprocess.run([str(out/'a319b.exe')],check=True,env=env)
# Test the current complete benchmark function under the A236B macro.
subprocess.run(['python',str(ROOT/'tools/test_world_scan_bypass.py')],check=True,env=env)
profile=(ROOT/'build/test-world-scan-bypass/profile.c').read_text()
profile=profile.replace('#define PS2_WORLD_SCAN_BYPASS','#define PS2_WORLD_SCAN_BYPASS\n#define PS2_NATIVE_BRUSH_POLYGONS')
profile=profile.replace('"A235B"','"A236B"')
(out/'profile.c').write_text(profile)
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2','-I',str(ROOT/'source'),str(out/'profile.c'),'-o',str(out/'profile.exe')],check=True,env=env)
subprocess.run([str(out/'profile.exe')],check=True,env=env)
edges=function(main,'void R_EdgeDrawing (void)')
assert edges.index('r_world_inventory_only = 1;') < edges.index('PS2_GS_WorldColourOwnershipUsed();')
assert edges.index('r_world_inventory_only = 0;') < edges.index('PS2_GS_WorldColourOwnershipUsed();')
brush=function(main,'void R_DrawBEntitiesOnList (void)')
assert '|| r_world_native_attempt' in brush and 'R_ZDrawSubmodelPolys (clmodel);' in brush
assert '#ifndef PS2_NATIVE_BRUSH_POLYGONS\n\t\t|| R_WorldHasBrush()' in edges
assert 'if (r_world_inventory_only) return;' in function((ROOT/'source/r_draw.c').read_text(),'void R_RenderFace (msurface_t *fa, int clipflags)')
print('PASS: native brush routing and PVS-only inventory precede capture; legacy brush blocker preserved without the flag')
