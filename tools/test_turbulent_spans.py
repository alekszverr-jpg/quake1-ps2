"""Exercise actual GS span capture, capacity rejection and projected rectangles."""
from pathlib import Path
import os, subprocess
from test_viewmodel_full_capture import function
root = Path(__file__).resolve().parents[1]
gs = (root/'source/ps2_gs.c').read_text()
decl = gs[gs.index('#define GS_TURBULENT_MAX_SURFACES'):gs.index('/* R_GenTurbTile writes')]
c = r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#define PS2_GS_TURBULENT_SPANS
#define PS2_GS_TURBULENT_FULL_POLYGONS
enum { WATER_FAIL_SURFACES=1, WATER_FAIL_INPUT, WATER_FAIL_SPANS, WATER_FAIL_SPAN_BOUNDS,
       WATER_FAIL_SPAN_Q, WATER_FAIL_STQ, WATER_FAIL_TEXTURE };
static int water_failure;
#define PS2_WATER_FAILURE(reason) (water_failure = (reason))
#ifdef PS2_WATER_QUEUE_AB
#define PS2_DEMO1_BENCHMARK
#include "../../source/ps2_scene_bench.h"
static int water_limit=DEMO_WATER_BASE_LIMIT;
unsigned ps2_demo_water_peak;
int CL_PS2_DemoWaterLimit(void) {return water_limit;}
#endif
#define PS2_WORLD_FORCE(reason) PS2_GS_WorldFrameForceSoftware()
#define PS2_GS_WORLD_PROBE_MAX_VERTS 64
typedef struct {unsigned short x,y; float s,t,q,lightmap_s,lightmap_t;} ps2_gs_screen_vertex_t;
static int frame_width=640,max_y=223,turbulent_texture_ready=1,failed,candidates;
static struct {int turbulent_dropped,turbulent_surfaces,world_queued,world_depth_queued,turbulent_triangles,world_clipped;} texture_stats;
static void PS2_GS_WorldBatchCandidate(void) {candidates++;}
static void PS2_GS_WorldFrameForceSoftware(void) {failed++;}
''' + decl
for sig in ['int PS2_GS_TurbulentSpanBegin(', 'void PS2_GS_TurbulentSpanAdd(',
            'static void turbulent_span_vertices(', 'void PS2_GS_TurbulentCapture(',
            'int PS2_GS_TurbulentDirectPolygonCapture(']:
    c += function(gs, sig)
c += r'''
int main(void) {
 unsigned char pixel=1; ps2_gs_screen_vertex_t v[4];
 float p[9]={0.02f,0.00001f,0.00002f,1.2f,0.0004f,-0.0003f,-0.7f,0.0005f,0.0006f};
 assert(PS2_GS_TurbulentSpanBegin(&pixel,p));
 /* Disjoint visible runs model a portal occluded by a wall. */
 for(int y=0;y<224;y++) for(int x=0;x<640;x+=40) {
  int n=(y%31)+1;
  PS2_GS_TurbulentSpanAdd(x,y,n);
  turbulent_span_vertices(p,x,y,n,v);
  assert(v[0].x==x*16 && v[0].y==y*16);
  assert(v[2].x==(x+n)*16 && v[2].y==(y+1)*16);
  float so=floorf((p[3]+x*p[4]+y*p[5])/(p[0]+x*p[1]+y*p[2]));
  for(int k=0;k<4;k++) {
   float px=v[k].x/16.0f,py=v[k].y/16.0f;
   float expected=(p[3]+px*p[4]+py*p[5])/v[k].q;
   assert(fabsf(v[k].s/v[k].q+so-expected)<0.0001f);
  }
 }
 assert(!failed && candidates==1 && texture_stats.world_queued==1);
 assert(turbulent_span_count==224*16);
 int saved=turbulent_span_count;
 PS2_GS_TurbulentSpanAdd(639,0,2); assert(failed && turbulent_span_count==saved);
 failed=0;
 while(turbulent_span_count<GS_TURBULENT_MAX_SPANS) PS2_GS_TurbulentSpanAdd(0,0,1);
 PS2_GS_TurbulentSpanAdd(0,0,1); assert(failed && turbulent_span_count==GS_TURBULENT_MAX_SPANS);
 turbulent_span_count=0; failed=0; p[0]=0.01f; p[1]=-0.02f;
 assert(PS2_GS_TurbulentSpanBegin(&pixel,p));
 PS2_GS_TurbulentSpanAdd(0,0,1); assert(failed && !turbulent_span_count);
 failed=0; p[0]=NAN; assert(!PS2_GS_TurbulentSpanBegin(&pixel,p) && failed);
#ifdef PS2_A306W
 ps2_gs_screen_vertex_t quad[4]={{0,0,0,0,.1f},{100,0,1,0,.3f},{100,100,1,1,.3f},{0,100,0,1,.1f}};
 turbulent_surface_count=0;
 int queued=texture_stats.world_queued, prior=candidates;
 assert(PS2_GS_TurbulentDirectPolygonCapture(&pixel,quad,4));
 assert(turbulent_surface_count==2 && texture_stats.world_queued==queued+2 && candidates==prior+1);
 for(int k=0;k<2;k++){
  assert(turbulent_surfaces[k].vertex_count==4);
  int shared=0;
  for(int j=0;j<4;j++){
   ps2_gs_screen_vertex_t a=turbulent_surfaces[k].vertices[j];
   assert(k ? a.q>=.2f : a.q<=.2f);
   if(a.q==.2f){assert(a.x==50 && fabsf(a.s-.5f)<.00001f);shared++;}
  }
  assert(shared==2);
 }
 turbulent_surface_count=GS_TURBULENT_LIMIT()-1;
 assert(!PS2_GS_TurbulentDirectPolygonCapture(&pixel,quad,4));
 assert(turbulent_surface_count==GS_TURBULENT_LIMIT()-1);
 memset(v,0,sizeof(v));
#endif
 int limits[] = {
#ifdef PS2_WATER_QUEUE_AB
  DEMO_WATER_HIGH_LIMIT, DEMO_WATER_BASE_LIMIT
#else
  GS_TURBULENT_STORAGE
#endif
 };
 for (unsigned mode=0; mode<sizeof(limits)/sizeof(limits[0]); ++mode) {
  int limit=limits[mode];
  turbulent_surface_count=0;
#ifdef PS2_WATER_QUEUE_AB
  water_limit=limit;
  ps2_demo_water_peak=0;
#endif
  p[0]=0.02f;
  assert(PS2_GS_TurbulentSpanBegin(&pixel,p));
  for (int i=1; i<limit; ++i)
   assert(PS2_GS_TurbulentDirectPolygonCapture(&pixel,v,3));
  assert(!PS2_GS_TurbulentDirectPolygonCapture(&pixel,v,3));
  assert(turbulent_surface_count==limit && water_failure==WATER_FAIL_SURFACES);
  assert(!PS2_GS_TurbulentSpanBegin(&pixel,p));
  assert(turbulent_surface_count==limit && water_failure==WATER_FAIL_SURFACES);
#ifdef PS2_WATER_QUEUE_AB
  assert(ps2_demo_water_peak==(unsigned)limit);
#endif
 }
 puts("PASS: 3584 visible rectangles, STQ phase, capacity/bounds/horizon rejection");
}
'''
out=root/'build/test-turbulent-spans'; out.mkdir(parents=True,exist_ok=True)
(out/'test.c').write_text(c)
cc=Path('C:/msys64/mingw64/bin/gcc.exe'); env=os.environ.copy(); env['PATH']=str(cc.parent)+os.pathsep+env['PATH']
for flags in ([], ['-DPS2_A306W'], ['-DPS2_GS_TURBULENT_SURFACE_LIMIT=64'],
              ['-DPS2_WATER_QUEUE_AB=48'], ['-DPS2_WATER_QUEUE_AB=64']):
    subprocess.run([str(cc),'-std=c99','-O2',*flags,str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env)
    subprocess.run([str(out/'test.exe')],check=True,env=env)
