"""Check actual interior-fan packets retain collinear junction segments."""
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
prefix = '#define PS2_GS_WORLD_TJUNCTION_MESH\n#define PS2_GS_GLQUAKE_EXACT_COVERAGE\n#define PS2_GS_GLQUAKE_COVERAGE_PLANES\n#include <string.h>\n'
harness = harness.replace('if(reg==clamp_1)clamp=value;', 'if(reg==test_1){assert(value==2);tests++;} if(reg==clamp_1)clamp=value;')
prefix += '#define PS2_GS_TURBULENT_FULL_POLYGONS\n#define PS2_GS_TURBULENT_SPANS\n'
water = function(source, 'static void PS2_GS_TurbulentDirectDraw')
extra = r'''
enum {frame_1=100,xyoffset_1,scissor_1,texclut};
static int tests;
#undef GS_SET_TEST
#define GS_SET_TEST(a,b,c,d,e,f,g,h) h
#define GS_FRAME(...) 0
#define GS_XYOFFSET(...) 0
#define GS_SCISSOR(...) 0
#define GS_SET_TEXCLUT(...) 0
#define R_GenTurbTile(...) ((void)0)
#define GP_STAGE(...) ((void)0)
#define upload_image(...) ((void)0)
static int alias_texture_ready=1;
static unsigned int alias_texture,alias_texture_clut,frame_buffer[2],draw_buffer,frame_width=640,frame_psm,max_x=639,max_y=223;
static unsigned char turbulent_tile[128*128];
static int turbulent_surface_count=1;
typedef struct {const unsigned char *base_pixels;int vertex_count,span_first,span_count;float planes[9];ps2_gs_screen_vertex_t vertices[24];} gs_turbulent_surface_t;
static gs_turbulent_surface_t turbulent_surfaces[1];
'''
harness = harness.replace('static int span_pass', 'static int tests;\nstatic int span_pass')
extra = extra.replace('static int tests;', '')
main = r'''
int main(void){
 gs_turbulent_surface_t *s=&turbulent_surfaces[0];s->base_pixels=turbulent_tile;s->vertex_count=4;
 for(int i=0;i<4;i++){s->vertices[i]=(ps2_gs_screen_vertex_t){32768+(i==1||i==2?1000:0),32768+(i>=2?1000:0),.001f,.002f,.01f,0,0};}
 PS2_GS_TurbulentDirectDraw();assert(kicks==12&&tests==1);
 for(int i=0;i<4;i++){
  assert(xyz[3*i+1]==GS_XYZ2(s->vertices[i].x,s->vertices[i].y,world_depth(.01f)));
  int j=(i+1)%4;assert(xyz[3*i+2]==GS_XYZ2(s->vertices[j].x,s->vertices[j].y,world_depth(.01f)));
 }
 puts("PASS: production water draw emits every boundary segment, interior fan and GEQUAL instead of unconditional Software span overwrite");
}
'''
out = ROOT / 'build/test-water-packets'
out.mkdir(parents=True, exist_ok=True)
cfile = out / 'test.c'
cfile.write_text(prefix + harness + extra + center + water + main)
cc = Path('C:/msys64/mingw64/bin/gcc.exe')
env = os.environ.copy()
env['PATH'] = str(cc.parent) + os.pathsep + env['PATH']
exe = out / 'test.exe'
subprocess.run([str(cc), '-std=c99', '-O2', str(cfile), '-lm', '-o', str(exe)], check=True, env=env)
subprocess.run([str(exe)], check=True, env=env)
