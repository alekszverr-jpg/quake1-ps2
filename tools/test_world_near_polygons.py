"""Exercise actual near clip and ordinary-world dispatch for mixed coverage regression."""
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function
ROOT=Path(__file__).resolve().parents[1]
s=(ROOT/'source/d_edge.c').read_text()
clip=function(s,'static ps2_gs_world_clip_vertex_t PS2_GS_WorldClipLerp')+function(s,'static int PS2_GS_WorldClipNear')
a=s.index('\t#if !defined(PS2_GS_WORLD_FULL_POLYGONS)'); b=s.index('\n\t{\n#ifdef PS2_A307P',a)
route='#ifdef PS2_GS_BRUSH_SPAN_CLIP\n'+s[a:b]+'\n return PS2_GS_WorldBatchAdd(0);\n}'
prefix=r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#define PS2_GS_WORLD_PROBE_MAX_VERTS 24
#define PS2_GS_WORLD_FULL_POLYGONS
#define PS2_GS_WORLD_NEAR_SPAN_FALLBACK
#define PS2_GS_BRUSH_SPAN_CLIP
#define PS2_WORLD_SURFACE_REJECT(...) assert(0)
#define PS2_GS_WorldSpanBatchAdd(...) 1
#define PS2_GS_WorldBatchAdd(...) 2
typedef struct {float x,y,z,view_z,s,t,lightmap_s,lightmap_t;} ps2_gs_world_clip_vertex_t;
'''
main=r'''
int main(void){
 for(int trial=0;trial<1000;trial++){
  float dx=trial*.013f;
  ps2_gs_world_clip_vertex_t a[4]={{dx,0,0,1},{dx+12,0,0,13},{dx+12,12,0,13},{dx,12,0,1}},out[24];
  int clipped=0,n=PS2_GS_WorldClipNear(a,4,out,&clipped,24);
  assert(clipped && n==4);
  for(int i=0;i<n;i++)assert(out[i].view_z>=5 && isfinite(out[i].x));
  assert(fabsf(out[0].x-(dx+4))<.00002f);
  assert(route_world(1,0)==2);
#ifdef PS2_GS_WORLD_NEAR_POLYGONS
  assert(route_world(0,1)==2); /* no integer span boundary for the close floor */
#else
  assert(route_world(0,1)==1); /* reproduce previous mixed route */
#endif
 }
 /* Integer span cutoff and subpixel neighbour disagree along a sloped edge.
  * This open interval vanishes when both faces keep the same GS edge. */
 int gaps=0;
 for(int y=0;y<224;y++){
  float edge=40.13f+y*.317f,rounded=roundf(edge*16)/16;
  if(ceilf(edge)>rounded)gaps++;
 }
 assert(gaps>200);
 puts("PASS: production near clipping and dispatch; old close-floor span route reproduced, new full-polygon route selected; mixed boundary discrepancy reproduced");
}
'''
out=ROOT/'build/test-world-near-polygons';out.mkdir(parents=True,exist_ok=True)
cfile=out/'test.c';cfile.write_text(prefix+clip+'\nstatic int route_world(int depth_safe,int was_near_clipped){\n'+route+main)
cc=Path('C:/msys64/mingw64/bin/gcc.exe');env=os.environ.copy();env['PATH']=str(cc.parent)+os.pathsep+env['PATH']
for new in [False,True]:
 exe=out/('new.exe' if new else 'old.exe')
 args=[str(cc),'-std=c99','-O2',str(cfile),'-lm','-o',str(exe)]
 if new:args.append('-DPS2_GS_WORLD_NEAR_POLYGONS')
 subprocess.run(args,check=True,env=env);subprocess.run([str(exe)],check=True,env=env)
