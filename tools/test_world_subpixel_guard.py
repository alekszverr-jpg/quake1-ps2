"""Check one-subpixel guard packets, both windings and affine planes with EXACT reference."""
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
harness = harness[:harness.index('/* GEOMETRY */')]
harness = harness.replace('PROBE_MAX_VERTS 16', 'PROBE_MAX_VERTS 24').replace('vertices[16]', 'vertices[24]')
center = function(source, 'static ps2_gs_screen_vertex_t world_polygon_center')
geometry = function(source, 'static void draw_world_surface_geometry')
geometry = ('static void draw_world_surface_geometry(const gs_world_batch_surface_t *surface, int lightmap)\n'
            + geometry[geometry.index('{'):])
prefix = '#define PS2_GS_WORLD_SUBPIXEL_GUARD\n#define PS2_GS_GLQUAKE_DEBUG\nstatic int debug_mode; static int PS2_GS_WorldDebugMode(void){return debug_mode;}\n#define PS2_GS_WORLD_TJUNCTION_MESH\n#define PS2_GS_GLQUAKE_EXACT_COVERAGE\n#define PS2_GS_GLQUAKE_COVERAGE_PLANES\n#include <string.h>\n#include <stdlib.h>\n'
main = r'''
static float unbits(uint64 b){union{float f;uint32 u;}v;v.u=(uint32)b;return v.f;}
static float plane(int k,float x,float y){return .003f+k*.002f+x*.0000001f+y*.0000002f;}
int main(void){
 for(int trial=0;trial<1000;trial++)for(int mode=0;mode<2;mode++){
  debug_mode=mode?4:0;
  gs_world_batch_surface_t s={0};s.vertex_count=8;
  /* Junctions on every side, including both sides incident to old anchor 0. */
  int x[8]={33000,33401,33800,33800,33800,33400,33000,33000};
  int y[8]={33000,33000,33000,33400,33800,33800,33800,33400};
  for(int i=0;i<8;i++){
   x[i]+=trial%13;y[i]+=trial%17;
   if(trial&1){int tx=x[i];x[i]=y[i];y[i]=tx;}
   if(trial%3==0)y[i]=33000+(y[i]-33000)/9;
   s.vertices[i]=(ps2_gs_screen_vertex_t){x[i],y[i],plane(1,x[i],y[i]),plane(2,x[i],y[i]),plane(0,x[i],y[i]),plane(3,x[i],y[i]),plane(4,x[i],y[i])};
  }
  uint64 previous_xyz[24];
  for(int pass=0;pass<2;pass++){
   kicks=0;draw_world_surface_geometry(&s,pass);assert(kicks==24);
   for(int i=0;i<8;i++){
    int j=(i+1)%8;
    for(int k=1;k<=2;k++){
     int original=k==1?i:j;
     int px=(uint16)xyz[3*i+k],py=(uint16)(xyz[3*i+k]>>16);
     assert(abs(px-x[original])<=2 && abs(py-y[original])<=2);
     if(mode)assert(px==x[original] && py==y[original]);
     else assert(px!=x[original] || py!=y[original]);
    }
    for(int c=0;c<3;c++){
     int v=3*i+c;float px=(uint16)xyz[v],py=(uint16)(xyz[v]>>16);
     assert(fabsf(unbits(qs[v])-plane(0,px,py))<.00000002f);
     assert(fabsf(unbits(coords[v])-plane(pass?3:1,px,py))<.00000002f);
     if(pass)assert(xyz[v]==previous_xyz[v]);else previous_xyz[v]=xyz[v];
    }
   }
  }
  /* Cached brush remains on its original triangulation. */
  s.brush=1;kicks=0;draw_world_surface_geometry(&s,0);assert(kicks==18);
 }
 puts("PASS: 2000 guarded/EXACT fans, both windings and thin inclined projections; offsets bounded to two GS units, canonical STQ/Z preserved, paired geometry identical, brushes unchanged");
}
'''
out = ROOT / 'build/test-world-subpixel-guard'
out.mkdir(parents=True, exist_ok=True)
cfile = out / 'test.c'
cfile.write_text(prefix + harness + center + geometry + main)
cc = Path('C:/msys64/mingw64/bin/gcc.exe')
env = os.environ.copy()
env['PATH'] = str(cc.parent) + os.pathsep + env['PATH']
exe = out / 'test.exe'
subprocess.run([str(cc), '-std=c99', '-O2', str(cfile), '-lm', '-o', str(exe)], check=True, env=env)
subprocess.run([str(exe)], check=True, env=env)
