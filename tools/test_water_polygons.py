"""Run actual water polygon clipping, canonical planes and frame rejection."""
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function
ROOT=Path(__file__).resolve().parents[1]
s=(ROOT/'source/d_edge.c').read_text()
sigs=['static float PS2_GS_WorldClipDistance','static ps2_gs_world_clip_vertex_t PS2_GS_WorldClipLerp','static int PS2_GS_WorldClipNear','static int PS2_GS_WorldClipPlane','static int PS2_GS_QueueWaterPolygon']
c=r'''
#include <assert.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#define PS2_GS_WORLD_PROBE_MAX_VERTS 24
#define PS2_WORLD_FORCE(reason) PS2_GS_WorldFrameForceSoftware()
#define PS2_SCENE_BENCH
#define PS2_DEMO1_BENCHMARK
#include "../../source/ps2_hall_audit.h"
unsigned ps2_demo_water_failure;
#define PS2_GS_WORLD_COORD(v) ((unsigned short)(((v)+2048.0f)*16.0f+.5f))
typedef float vec3_t[3];
typedef struct {vec3_t position;} ps2_gs_vertex_t;
typedef struct {int numverts;ps2_gs_vertex_t verts[24];} ps2_gs_poly_t;
typedef struct {ps2_gs_poly_t *ps2_gs_poly;} msurface_t;
typedef struct {unsigned short x,y;float s,t,q,lightmap_s,lightmap_t;} ps2_gs_screen_vertex_t;
typedef struct {float x,y,z,view_z,s,t,lightmap_s,lightmap_t;} ps2_gs_world_clip_vertex_t;
static struct {vec3_t normal;float dist;} view_clipplanes[4];
static vec3_t r_origin;
static float xcenter=320,ycenter=112,xscale=200,yscale=100;
static int candidates,rejects,failed,captured,available=1,n;
static ps2_gs_screen_vertex_t saved[24];
static void VectorSubtract(const vec3_t a,const vec3_t b,vec3_t out){for(int i=0;i<3;i++)out[i]=a[i]-b[i];}
static void TransformVector(const vec3_t a,vec3_t out){memcpy(out,a,sizeof(vec3_t));}
static void PS2_GS_WorldBatchCandidate(void){candidates++;}
static void PS2_GS_WorldBatchReject(void){rejects++;}
static void PS2_GS_WorldFrameForceSoftware(void){failed++;}
static int PS2_GS_TurbulentDirectPolygonCapture(const unsigned char *p,const ps2_gs_screen_vertex_t *v,int count){assert(p);if(!available)return 0;captured++;n=count;memcpy(saved,v,count*sizeof(*v));return 1;}
'''+''.join(function(s,sig) for sig in sigs)
c+=r'''
int main(void){
 for(int i=0;i<4;i++)view_clipplanes[i].dist=-10000;
 unsigned char pixels[1]={0};ps2_gs_poly_t poly={.numverts=4};msurface_t face={&poly};
 float p[9]={.42f,-.001f,0,.12f,.00001f,.00002f,-.07f,.00002f,-.00001f};
 for(int trial=0;trial<1000;trial++){
  for(int i=0;i<4;i++){float x=(i==1||i==2)?3:-3,y=i>=2?1:-1;
   poly.verts[i].position[0]=x;poly.verts[i].position[1]=y;poly.verts[i].position[2]=10+2*x;}
  assert(PS2_GS_QueueWaterPolygon(&face,pixels,p));assert(n==4);
  float previous_so=0,previous_to=0;
  for(int i=0;i<n;i++){
   float x=((int)saved[i].x-32768)/16.f,y=((int)saved[i].y-32768)/16.f;
   float q=p[0]+x*p[1]+y*p[2],s=p[3]+x*p[4]+y*p[5],t=p[6]+x*p[7]+y*p[8];
   assert(fabsf(saved[i].q-q)<1e-7f);
   float so=(s-saved[i].s)/q,to=(t-saved[i].t)/q;
   assert(fabsf(so-roundf(so))<1e-5f&&fabsf(to-roundf(to))<1e-5f);
   if(i){assert(fabsf(so-previous_so)<1e-5f&&fabsf(to-previous_to)<1e-5f);}
   previous_so=so;previous_to=to;
   assert(x>=220&&x<=358&&isfinite(saved[i].s)&&isfinite(saved[i].t));
  }
  p[3]+=.000001f;
 }
 assert(captured==1000&&candidates==1000&&!rejects&&!failed);
 available=0;assert(!PS2_GS_QueueWaterPolygon(&face,pixels,p)&&failed==1);
 assert(ps2_demo_water_failure==WATER_FAIL_INPUT);
 available=1;p[0]=NAN;assert(!PS2_GS_QueueWaterPolygon(&face,pixels,p)&&failed==2);
 assert(ps2_demo_water_failure==WATER_FAIL_INPUT);
 ps2_demo_water_failure=0;
 p[0]=.42f;p[4]=100;assert(!PS2_GS_QueueWaterPolygon(&face,pixels,p)&&failed==3);
 assert(ps2_demo_water_failure==WATER_FAIL_UV);
 puts("PASS: 1000 production near-clipped water polygons, shared 12.4 coordinates, canonical Q/STQ and repeat phase; invalid/residency/UV cases force frame fallback");
}
'''
out=ROOT/'build/test-water-polygons';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
cc=Path('C:/msys64/mingw64/bin/gcc.exe');env=os.environ.copy();env['PATH']=str(cc.parent)+os.pathsep+env['PATH'];exe=out/'test.exe'
subprocess.run([str(cc),'-std=c99','-O2',str(src),'-lm','-o',str(exe)],check=True,env=env);subprocess.run([str(exe)],check=True,env=env)

