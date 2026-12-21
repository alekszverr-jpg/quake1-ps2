"""Verify emitted depth, STQ and lightmap planes after coverage expansion."""
import ast
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / 'source/ps2_gs.c').read_text()
tree = ast.parse((ROOT / 'tools/test_glquake_geometry.py').read_text())
harness = next(ast.literal_eval(n.value) for n in tree.body
               if isinstance(n, ast.Assign)
               and any(isinstance(t, ast.Name) and t.id == 'HARNESS' for t in n.targets))
geometry = function(source, 'static void draw_world_surface_geometry')
geometry = ('static void draw_world_surface_geometry('
            'const gs_world_batch_surface_t *surface, int lightmap)\n'
            + geometry[geometry.index('{'):])
main = r'''
static float unbits(uint64 b){union{float f;uint32 u;}v;v.u=(uint32)b;return v.f;}
static void near(float a,float b){assert(fabsf(a-b)<.00000005f);}
static float plane(int k,float x,float y){
 return .003f+k*.001f+(x-33000)*(.00000013f+k*.00000002f)
  +(y-33000)*(.00000031f+k*.00000001f);
}
int main(void){
 for(int trial=0;trial<1500;trial++){
  for(int face=0;face<2;face++){
   gs_world_batch_surface_t s={0};
   s.vertex_count=(trial%2)?5:4;
   int x[5]={33000,34600,34600,33000,33000};
   int y[5]={33000+face*800,33000+face*800,33800+face*800,33800+face*800,0};
   if(s.vertex_count==5){for(int i=4;i>0;i--){x[i]=x[i-1];y[i]=y[i-1];}}
   for(int i=0;i<s.vertex_count;i++){
    x[i]+=trial%19;y[i]+=trial%13;
    s.vertices[i]=(ps2_gs_screen_vertex_t){x[i],y[i],plane(1,x[i],y[i]),plane(2,x[i],y[i]),
     plane(0,x[i],y[i]),plane(3,x[i],y[i]),plane(4,x[i],y[i])};
   }
   kicks=0;draw_world_surface_geometry(&s,0);
   int count=kicks;uint64 saved_xyz[128],saved_q[128];
   for(int i=0;i<count;i++){
    float px=(uint16)xyz[i],py=(uint16)(xyz[i]>>16);
    near(unbits(qs[i]),plane(0,px,py));
    near(unbits(coords[i]),plane(1,px,py));near(unbits(coords[i]>>32),plane(2,px,py));
    assert(llabs((long long)(xyz[i]>>32)-world_depth(plane(0,px,py)))<=2);
    saved_xyz[i]=xyz[i];saved_q[i]=qs[i];
   }
   kicks=0;draw_world_surface_geometry(&s,1);assert(kicks==count);
   for(int i=0;i<count;i++){
    float px=(uint16)xyz[i],py=(uint16)(xyz[i]>>16);
    assert(xyz[i]==saved_xyz[i] && qs[i]==saved_q[i]);
    near(unbits(coords[i]),plane(3,px,py));near(unbits(coords[i]>>32),plane(4,px,py));
   }
   s.brush=1;kicks=0;draw_world_surface_geometry(&s,0);
   assert((uint16)xyz[0]==s.vertices[0].x && (uint16)(xyz[0]>>16)==s.vertices[0].y);
  }
 }

 /* A197R: a clipped leading triangle is almost collinear after XY rounding,
  * while STQ retains the unrounded projected samples. */
 gs_world_batch_surface_t clipped={0};clipped.vertex_count=5;
 int cx[5]={33000,33800,34600,34600,33000};
 int cy[5]={33000,33000,33001,34600,34600};
 for(int i=0;i<5;i++){
  clipped.vertices[i]=(ps2_gs_screen_vertex_t){cx[i],cy[i],plane(1,cx[i],cy[i]),plane(2,cx[i],cy[i]),plane(0,cx[i],cy[i]),plane(3,cx[i],cy[i]),plane(4,cx[i],cy[i])};
 }
 /* Equivalent to a half-subpixel discrepancy in pre-round projected XY. */
 clipped.vertices[1].q+=.00000015f;
 clipped.vertices[1].s+=.00000015f;
 kicks=0;draw_world_surface_geometry(&clipped,0);
 int ci[9]={0,1,2,0,2,3,0,3,4};
 assert(kicks==9);
 for(int i=0;i<kicks;i++){
  float px=(uint16)xyz[i],py=(uint16)(xyz[i]>>16);
  float dq=clipped.vertices[ci[i]].q-plane(0,cx[ci[i]],cy[ci[i]]);
  float ds=clipped.vertices[ci[i]].s-plane(1,cx[ci[i]],cy[ci[i]]);
  near(unbits(qs[i]),plane(0,px,py)+dq);
  near(unbits(coords[i]),plane(1,px,py)+ds);
 }
 /* Runtime EXACT keeps all input vertices and planes, in both passes. */
 debug_mode=4;
 for(int pass=0;pass<2;pass++){
  kicks=0;draw_world_surface_geometry(&clipped,pass);assert(kicks==9);
  for(int i=0;i<kicks;i++){
   const ps2_gs_screen_vertex_t *v=&clipped.vertices[ci[i]];
   assert((uint16)xyz[i]==v->x && (uint16)(xyz[i]>>16)==v->y);
   near(unbits(qs[i]),v->q);
   near(unbits(coords[i]),pass?v->lightmap_s:v->s);
   near(unbits(coords[i]>>32),pass?v->lightmap_t:v->t);
  }
 }
 debug_mode=0;
 gs_world_batch_surface_t degenerate={0};degenerate.vertex_count=3;
 for(int i=0;i<3;i++)degenerate.vertices[i]=(ps2_gs_screen_vertex_t){33000+i*160,33000,.01f,.02f,.003f,.04f,.05f};
 kicks=0;draw_world_surface_geometry(&degenerate,0);assert(kicks==3);
 for(int i=0;i<3;i++){
  assert((uint16)xyz[i]==degenerate.vertices[i].x && (uint16)(xyz[i]>>16)==degenerate.vertices[i].y);
  near(unbits(qs[i]),.003f);
 }
 puts("PASS: 3000 adjacent planar faces preserve emitted STQ, lightmap STQ and Z; paired geometry, duplicate vertices, degenerate fallback, clipped subpixel noise and brush coverage");
}
'''
harness = '#define PS2_GS_GLQUAKE_DEBUG\nstatic int debug_mode;\nstatic int PS2_GS_WorldDebugMode(void){return debug_mode;}\n#include <stdlib.h>\n#include <string.h>\n' + harness[:harness.index('int main(void)')]
out = ROOT / 'build/test-glquake-coverage-planes'
out.mkdir(parents=True, exist_ok=True)
cfile = out / 'test.c'
cfile.write_text(harness.replace('/* GEOMETRY */', geometry)
                 .replace('/* LIGHTING */', '') + main)
cc = Path('C:/msys64/mingw64/bin/gcc.exe')
env = os.environ.copy()
env['PATH'] = str(cc.parent) + os.pathsep + env['PATH']
exe = out / 'test.exe'
subprocess.run([str(cc), '-std=c99', '-O2', '-DPS2_GS_GLQUAKE_COVERAGE_PLANES',
                str(cfile), '-o', str(exe)], check=True, env=env)
subprocess.run([str(exe)], check=True, env=env)
