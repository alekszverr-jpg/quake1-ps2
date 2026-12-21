"""Actual unsupported capture, clipping and conservative failure guards."""
from pathlib import Path
import os,subprocess
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1];s=(R/'source/d_edge.c').read_text()
c=r'''
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <float.h>
typedef float vec3_t[3];
#define VectorSubtract(a,b,c) do{for(int v=0;v<3;v++)c[v]=a[v]-b[v];}while(0)
#define DotProduct(a,b) ((a)[0]*(b)[0]+(a)[1]*(b)[1]+(a)[2]*(b)[2])
#define PS2_GS_WORLD_PROBE_MAX_VERTS 24
#define SURF_DRAWSKY 1
#define SURF_DRAWBACKGROUND 2
#define SURF_DRAWTURB 4
#define PS2_START_HALL_AUDIT
static struct{int skipped;}ps2_hall_audit;
enum{WFR_UNKNOWN,WFR_BATCH,WFR_STAGE,WFR_SKY,WFR_BACKGROUND,WFR_MESH,WFR_CLIP,WFR_PLANE,WFR_SURFACE};
static int forced,reason,ordinary,water,gradients;
#define PS2_WORLD_FORCE(n) do{forced++;reason=n;}while(0)
typedef struct{vec3_t normal;float dist;}plane_t;
static plane_t view_clipplanes[4];
typedef struct{int width,height,offsets[4];}texture_t;
typedef struct{texture_t *texture;}texinfo_t;
typedef struct{vec3_t position;}vertex_t;
typedef struct{int numverts;vertex_t verts[25];}ps2_gs_poly_t;
typedef struct{ps2_gs_poly_t *ps2_gs_poly;int flags;plane_t *plane;texinfo_t *texinfo;}msurface_t;
typedef struct{void *data;}surf_t;
typedef struct{float x,y,z,view_z,s,t,lightmap_s,lightmap_t;}ps2_gs_world_clip_vertex_t;
static vec3_t r_origin,modelorg,transformed_modelorg;
static float d_zistepu,d_zistepv,d_ziorigin,d_sdivzorigin,d_sdivzstepu,d_sdivzstepv,d_tdivzorigin,d_tdivzstepu,d_tdivzstepv;
static float xscaleinv=.01f,yscaleinv=.02f,xcenter=320,ycenter=112;
static int miplevel,sadjust,tadjust;
static void TransformVector(const vec3_t a,vec3_t b){memcpy(b,a,sizeof(vec3_t));}
static void D_CalcGradients(msurface_t*f){gradients++;}
static texture_t *R_TextureAnimation(texture_t*t){return t;}
static int PS2_GS_ConsiderWorldSurface(surf_t*d,msurface_t*f,texture_t*t,int slot,int brush,const vec3_t org,const void*k,int w,int h,const unsigned char*p){ordinary++;return 1;}
static int PS2_GS_QueueWaterPolygon(msurface_t*f,const unsigned char*p,const float*planes){water++;return 1;}
'''
for name in ('static float PS2_GS_WorldClipDistance(', 'static ps2_gs_world_clip_vertex_t PS2_GS_WorldClipLerp(', 'static int PS2_GS_WorldClipNear(', 'static int PS2_GS_WorldClipPlane(', 'static int PS2_GS_ZeroSpanPolygonVisible(', 'static int PS2_GS_UnsupportedPolygonVisible(', 'void D_PS2_CaptureWorldFace('):c+='\n'+function(s,name)
c+=r'''
static void polygon(ps2_gs_poly_t*p,int n){
 memset(p,0,sizeof(*p));p->numverts=n;memset(r_origin,0,sizeof(r_origin));
 for(int i=0;i<n;i++){float a=6.2831853f*i/n;p->verts[i].position[0]=.5f*cosf(a);p->verts[i].position[1]=.5f*sinf(a);p->verts[i].position[2]=10;}
 memset(view_clipplanes,0,sizeof(view_clipplanes));
 view_clipplanes[0].normal[0]=1;view_clipplanes[1].normal[0]=-1;
 view_clipplanes[2].normal[1]=1;view_clipplanes[3].normal[1]=-1;
 for(int i=0;i<4;i++)view_clipplanes[i].normal[2]=1;
}
static void check(msurface_t*f,int absent){
 forced=reason=ordinary=water=gradients=ps2_hall_audit.skipped=0;
 D_PS2_CaptureWorldFace(f);
#ifdef PS2_GS_UNSUPPORTED_FACE_CULL
 assert(forced==!absent&&ps2_hall_audit.skipped==absent);
#else
 assert(forced==1&&ps2_hall_audit.skipped==0);
#endif
 if(forced)assert(reason==((f->flags&SURF_DRAWSKY)?WFR_SKY:WFR_BACKGROUND));
 assert(!ordinary&&!water&&!gradients);
}
int main(void){
 ps2_gs_poly_t p;plane_t plane={{0,0,1},20};texture_t tex={32,32,{0}};texinfo_t ti={&tex};msurface_t f={&p,0,&plane,&ti};
 for(int flags=1;flags<=2;flags++)for(int n=3;n<=24;n++)for(int winding=0;winding<2;winding++){
  polygon(&p,n);f.flags=flags;if(winding)for(int i=0;i<n;i++)p.verts[i].position[1]*=-1;
  check(&f,0); /* Visible sky/background stays Software. */
  for(int axis=0;axis<2;axis++)for(int side=-1;side<=1;side+=2){
   polygon(&p,n);for(int i=0;i<n;i++)p.verts[i].position[axis]+=side*30;check(&f,1);
  }
  polygon(&p,n);for(int i=0;i<n;i++)p.verts[i].position[2]=-1;check(&f,1);
  polygon(&p,n);p.verts[0].position[2]=4;check(&f,0);
  polygon(&p,n);for(int i=0;i<n;i++){p.verts[i].position[0]*=.001f;p.verts[i].position[1]*=.001f;p.verts[i].position[2]=.001f;}check(&f,0); /* closer than native near=5 remains supported by Software */ /* Crosses near, remains visible. */
  polygon(&p,n);for(int i=0;i<n;i++)p.verts[i].position[0]+=10;check(&f,0);
  polygon(&p,n);for(int i=0;i<n;i++)p.verts[i].position[0]=-10;check(&f,0); /* Boundary: retain conservative fallback. */
  polygon(&p,n);p.verts[0].position[0]=NAN;check(&f,0);
  polygon(&p,n);p.verts[0].position[2]=INFINITY;check(&f,0);
  polygon(&p,n);r_origin[0]=NAN;check(&f,0);
  polygon(&p,n);view_clipplanes[0].normal[0]=NAN;check(&f,0);
 }
 f.flags=SURF_DRAWSKY;f.ps2_gs_poly=NULL;check(&f,0);f.ps2_gs_poly=&p;
 polygon(&p,2);check(&f,0);polygon(&p,25);check(&f,0);
 /* Near and frustum capacity overflow cannot be interpreted as absence. */
 polygon(&p,24);p.verts[0].position[2]=0;assert(PS2_GS_UnsupportedPolygonVisible(&f)==-1);check(&f,0);
 polygon(&p,24);for(int i=0;i<24;i++)p.verts[i].position[0]*=2;view_clipplanes[0].normal[2]=0;view_clipplanes[0].dist=-.999f;
 assert(PS2_GS_UnsupportedPolygonVisible(&f)==-1);check(&f,0);
 /* Finite inputs with interpolation arithmetic overflow remain uncertain. */
 polygon(&p,4);p.verts[0].position[0]=FLT_MAX;p.verts[1].position[0]=-FLT_MAX;
 assert(PS2_GS_UnsupportedPolygonVisible(&f)==-1);check(&f,0);
 polygon(&p,4);f.flags=0;forced=ordinary=gradients=0;D_PS2_CaptureWorldFace(&f);assert(!forced&&ordinary==1&&gradients==1);
 puts("PASS: actual frustum clipping and capture; Software-visible near faces preserved; proven absent sky/background skipped only with flag; visible/partial/boundary/invalid/nonfinite/overflow cases force Software; ordinary capture unchanged");
}
'''
out=R/'build/test-unsupported-cull';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
cc=Path('C:/msys64/mingw64/bin/gcc.exe');env=os.environ.copy();env['PATH']=str(cc.parent)+os.pathsep+env['PATH']
for mode in ('legacy','cull'):
 exe=out/f'{mode}.exe';args=[str(cc),'-std=c99','-O2',str(src),'-lm','-o',str(exe)]
 if mode=='cull':args.append('-DPS2_GS_UNSUPPORTED_FACE_CULL')
 subprocess.run(args,env=env,check=True);subprocess.run([str(exe)],env=env,check=True)
