"""A239S production surface guards, sampling/reset and screen."""
import os, subprocess, re
from pathlib import Path
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1];out=R/'build/test-world-surface';out.mkdir(exist_ok=True)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
subprocess.run(['python',str(R/'tools/test_world_force_profile.py')],check=True,env=env)
gs=(R/'source/ps2_gs.c').read_text();edge=(R/'source/d_edge.c').read_text()
h=(R/'source/ps2_gs_texture.h').read_text();enum=h[h.index('enum { WSR_UNKNOWN'):h.index('void PS2_GS_WorldSurfaceRejectReason')]
code=r"""
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#define PS2_GS_WORLD_PROBE_MAX_VERTS 32
#define MAXVERTS 32
#define MAXLIGHTMAPS 4
#define PS2_GS_WORLD_BATCH
#define PS2_GS_WORLD_FULL_DEPTH
#define PS2_GS_GLQUAKE_WORLD
#define PS2_GS_NEAR_COLOR_GUARD
#define PS2_GS_BRUSH_COLOR_COMPARE
#define PS2_GS_SOFTWARE_COLOR_DEFER
#define PS2_WORLD_SURFACE_REJECT(r,b) do {if(!(b)) PS2_GS_WorldSurfaceRejectReason(r);} while(0)
#define PS2_GS_WORLD_COORD(x) ((unsigned short)((x)*16))
typedef float vec3_t[3];
#define VectorSubtract(a,b,c) do {for(int k=0;k<3;k++)(c)[k]=(a)[k]-(b)[k];} while(0)
typedef struct {vec3_t position;float texcoord[2],lightmapcoord[2];} pv_t;
typedef struct {int numverts;pv_t verts[32];} ps2_gs_poly_t;
typedef struct {float x,y,z,view_z,s,t,lightmap_s,lightmap_t;} ps2_gs_world_clip_vertex_t;
typedef struct {unsigned short x,y;float q,s,t,lightmap_s,lightmap_t;} ps2_gs_screen_vertex_t;
typedef struct {ps2_gs_poly_t *ps2_gs_poly;int extents[2],texturemins[2],dlightframe;unsigned char styles[4];void *samples;} msurface_t;
typedef struct {void *spans;} surf_t;
typedef struct {int unused;} texture_t;
static struct {float fvrectx_adj,fvrectright_adj,fvrecty_adj,fvrectbottom_adj;int ambientlight;} r_refdef={0,640,0,224,0};
static float xcenter=320,ycenter=112,xscale=320,yscale=320;
static int d_lightstylevalue[256],r_framecount=1;
static int near_count=3,frustum_count=3,near_changed,accepted=1,batch_calls,old_reason,candidates,world_surface_failure;
static void TransformVector(const vec3_t a,vec3_t b){memcpy(b,a,sizeof(vec3_t));}
static void PS2_GS_SurfaceCandidate(int brush){candidates++;}
static void PS2_GS_SurfaceReject(int brush,int reason){old_reason=reason;}
static int PS2_GS_WorldClipNear(ps2_gs_world_clip_vertex_t *a,int n,ps2_gs_world_clip_vertex_t *b,int *changed,int capacity){
 memcpy(b,a,n*sizeof(*a));*changed=near_changed;return near_count;
}
static int PS2_GS_WorldClipPlane(ps2_gs_world_clip_vertex_t *a,int n,ps2_gs_world_clip_vertex_t *b,int p,int *changed,int capacity){
 memcpy(b,a,n*sizeof(*a));return frustum_count;
}
static int PS2_GS_WorldScissorVisibilitySafe(surf_t *s,float *x,float *y,int n){return 1;}
static int PS2_GS_WorldBatchAdd(int slot,...){batch_calls++;return accepted;}
static int PS2_GS_BrushBatchAdd(int slot,...){return accepted;}
"""+enum+function(gs,'void PS2_GS_WorldSurfaceRejectReason(int reason)')+'\n'+function(edge,'static int PS2_GS_ConsiderWorldSurface(')
code+=r"""
static int capture(msurface_t *face,int brush){
 surf_t draw={0};texture_t texture={0};vec3_t origin={0};unsigned char pixels[16]={0};
 return PS2_GS_ConsiderWorldSurface(&draw,face,&texture,0,brush,origin,&texture,4,4,pixels);
}
int main(void){
 ps2_gs_poly_t poly={3};msurface_t face={0};face.ps2_gs_poly=&poly;
 for(int i=0;i<3;i++){poly.verts[i].position[2]=10;poly.verts[i].texcoord[0]=i;}
 assert(capture(&face,0)==1 && world_surface_failure==0 && batch_calls==1);
 face.ps2_gs_poly=0;assert(!capture(&face,0) && world_surface_failure==WSR_MESH && old_reason==0);
 face.ps2_gs_poly=&poly;world_surface_failure=0;
 poly.verts[2].texcoord[0]=16;assert(!capture(&face,0) && world_surface_failure==WSR_UV && old_reason==1);
 near_count=-1;assert(!capture(&face,0) && world_surface_failure==WSR_UV);
 poly.verts[2].texcoord[0]=15.999f;world_surface_failure=0;
 assert(!capture(&face,0) && world_surface_failure==WSR_NEAR_CLIP && old_reason==2);
 near_count=2;world_surface_failure=0;assert(!capture(&face,0) && world_surface_failure==WSR_NEAR_CLIP);
 near_count=3;frustum_count=-1;world_surface_failure=0;
 assert(!capture(&face,0) && world_surface_failure==WSR_FRUSTUM_CLIP && old_reason==3);
 frustum_count=3;near_changed=1;world_surface_failure=0;
 #ifndef PS2_GS_WORLD_NEAR_POLYGONS
 assert(!capture(&face,0) && world_surface_failure==WSR_NEAR_GUARD);
 #else
 assert(capture(&face,0) && !world_surface_failure);
 #endif
 near_changed=0;poly.verts[0].position[2]=4.8f;world_surface_failure=0;
 assert(!capture(&face,0) && world_surface_failure==WSR_PROJECT_DEPTH);
 poly.verts[0].position[2]=10;poly.verts[0].position[0]=100;world_surface_failure=0;
 assert(!capture(&face,0) && world_surface_failure==WSR_PROJECT_XY);
 poly.verts[0].position[0]=0;accepted=0;world_surface_failure=0;
 assert(!capture(&face,0) && world_surface_failure==WSR_BATCH);
 accepted=1;poly.verts[2].texcoord[0]=16;world_surface_failure=0;
 assert(!capture(&face,1) && !world_surface_failure);
 poly.verts[2].texcoord[0]=15.999f;assert(capture(&face,0) && !world_surface_failure);
 puts("PASS: actual surface UV boundary, clip/near/projection/queue guards, first latch and brush exclusion");
}
"""
# Use real independent Software/GS limits so mismatches remain testable.
software_limit=int(re.search(r"#define\s+MAXVERTS\s+(\d+)", (R/'source/r_shared.h').read_text()).group(1))
gs_limit=int(re.search(r"#define\s+PS2_GS_WORLD_PROBE_MAX_VERTS\s+(\d+)", h).group(1))
code=code.replace('#define MAXVERTS 32',f'#define MAXVERTS {software_limit}').replace('#define PS2_GS_WORLD_PROBE_MAX_VERTS 32',f'#define PS2_GS_WORLD_PROBE_MAX_VERTS {gs_limit}')
(out/'surface.c').write_text(code)
for mode in ['', '-DPS2_GS_WORLD_NEAR_POLYGONS']:
 args=['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2',str(out/'surface.c'),'-lm','-o',str(out/'surface.exe')]
 if mode:args.append(mode)
 subprocess.run(args,check=True,env=env);subprocess.run([str(out/'surface.exe')],check=True,env=env)
code=(R/'build/test-world-force/profile.c').read_text().split('int main(void)')[0]
code=code.replace('#define PS2_WORLD_FORCE_PROFILE','#define PS2_WORLD_FORCE_PROFILE\n#define PS2_WORLD_SURFACE_PROFILE')
code=code.replace('static int world_failure_detail,world_failure_mask;', '''static int world_failure_detail,world_failure_mask,world_surface_failure;
int ps2_world_surface_detail;
unsigned ps2_world_surface_counts[12];
static unsigned bench_world_surface_counts[12];
'''+enum)
code=code.replace('assert(strstr(s,"A238F"))','assert(strstr(s,"A239S"))')
code=code.replace('if(y>=152)rows++;','if(y>=152){rows++;if(x==16 && y==176)assert(strstr(s,"UV range >=16: 630"));}')
code+='\n'+function(gs,'void PS2_GS_WorldSurfaceRejectReason(int reason)')+'\n'+function(gs,'int PS2_GS_WorldSurfaceFailure(void)')
code+=r"""
int main(void){
 double stages[FP_BUCKETS]={0};double now=1;PS2_FrameProfileReset();r_world_scan_status=3;
 ps2_world_force_detail=8;PS2_FrameProfileRecord(now,stages,1);
 for(int i=0;i<11;i++){ps2_world_surface_detail=i;PS2_FrameProfileRecord(++now,stages,1);}
 ps2_world_surface_detail=WSR_UV;ps2_world_force_detail=11;PS2_FrameProfileRecord(++now,stages,1);
 for(int i=0;i<12;i++)assert(ps2_world_surface_counts[i]==1);
 r_world_scan_status=1;PS2_FrameProfileRecord(++now,stages,1);
 for(int i=0;i<12;i++)assert(ps2_world_surface_counts[i]==1);
 PS2_FrameProfileReset();for(int i=0;i<12;i++)assert(!ps2_world_surface_counts[i]);
 bench_world_surface_counts[WSR_UV]=630;assert(CL_PS2_DrawBenchmarkResults());
 assert(title==1 && rows==12 && outcome_row==1 && reasons_a==1 && reasons_b==1);
 puts("PASS: actual subreason outcome/reset counts and A239S full screen bounds");
}
"""
(out/'profile.c').write_text(code)
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2','-I',str(R/'source'),str(out/'profile.c'),'-o',str(out/'profile.exe')],check=True,env=env)
subprocess.run([str(out/'profile.exe')],check=True,env=env)
recover=function((R/'source/r_main.c').read_text(),'static void R_WorldRecoverScan(void)')
assert recover.index('PS2_GS_WorldSurfaceFailure()')<recover.index('PS2_GS_TextureCacheBeginFrame()')
assert 'world_surface_failure = 0;' in function(gs,'void PS2_GS_TextureCacheBeginFrame(void)')
print('PASS: subreason captured before queue reset and reset at frame begin')
