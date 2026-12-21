"""Reproduce current lighting discrepancies without running an emulator.

This is an audit of the existing path, not a passing correctness regression.
"""
import ast
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / 'source/ps2_gs.c').read_text()
tree = ast.parse((ROOT / 'tools/test_glquake_geometry.py').read_text())
harness = next(ast.literal_eval(node.value) for node in tree.body
               if isinstance(node, ast.Assign)
               and any(isinstance(t, ast.Name) and t.id == 'HARNESS' for t in node.targets))
geometry = function(source, 'static void draw_world_surface_geometry')
geometry = ('static void draw_world_surface_geometry('
            'const gs_world_batch_surface_t *surface, int lightmap)\n'
            + geometry[geometry.index('{'):])
harness = harness[:harness.index('int main(void)')]
main = r'''
static float unbits(uint64 b){union{float f;uint32 u;}v;v.u=(uint32)b;return v.f;}
static float face_q_at_y(int face, float target_y){
 gs_world_batch_surface_t s={0};s.vertex_count=4;
 int x[4]={33000,34600,34600,33000};
 int y[4]={33000+800*face,33000+800*face,33800+800*face,33800+800*face};
 for(int i=0;i<4;i++){
  float q=.003f+(y[i]-33000)*.000001f;
  s.vertices[i]=(ps2_gs_screen_vertex_t){x[i],y[i],q*2,q*3,q,q*4,q*5};
 }
 kicks=0;draw_world_surface_geometry(&s,0);assert(kicks==6);
 /* Recover q along emitted left edge: first triangle vertex 0, second's 2. */
 float y0=(uint16)(xyz[0]>>16),y1=(uint16)(xyz[5]>>16);
 float q0=unbits(qs[0]),q1=unbits(qs[5]);
 return q0+(q1-q0)*(target_y-y0)/(y1-y0);
}
int main(void){
 float a=face_q_at_y(0,33800),b=face_q_at_y(1,33800);
 printf("Shared coplanar boundary: Q0=%.9f Q1=%.9f delta=%.9f\n",a,b,fabsf(a-b));
#ifdef PS2_GS_GLQUAKE_EXACT_COVERAGE
 assert(fabsf(a-b)<.00000001f);
#else
 assert(fabsf(a-b)>.00002f);
#endif
}
'''
out = ROOT / 'build/audit-glquake-lighting'
out.mkdir(parents=True, exist_ok=True)
cfile = out / 'geometry.c'
cfile.write_text(harness.replace('/* GEOMETRY */', geometry)
                 .replace('/* LIGHTING */', '') + main)
cc = Path('C:/msys64/mingw64/bin/gcc.exe')
env = os.environ.copy()
env['PATH'] = str(cc.parent) + os.pathsep + env['PATH']
for exact in (False, True):
    exe = out / ('exact.exe' if exact else 'dilated.exe')
    flags = ['-DPS2_GS_GLQUAKE_EXACT_COVERAGE'] if exact else []
    subprocess.run([str(cc), '-std=c99', *flags, str(cfile), '-o', str(exe)],
                   check=True, env=env)
    print('Exact coverage:' if exact else 'Current dilation:', flush=True)
    subprocess.run([str(exe)], check=True, env=env)

# Both mesh formulas reduce to the same texel-centre coordinate.
for extent in range(0, 513, 16):
    width = (extent >> 4) + 1
    pow2 = 1 << (width - 1).bit_length()
    for position in (0, extent / 3, extent):
        mesh = (position + 8) / (extent + 16) * width / pow2
        reference = (position / 16 + .5) / pow2
        assert abs(mesh - reference) < 1e-12
print('Local lightmap coordinate normalization: 99 cases agree')

# The production formula shifts each map by 8; GLQuake shifts the accumulated
# 8.8 lighting by 7 (R_BuildLightMap, id Software gl_rsurf.c).
assert 'surface->lightmap_scales[map] >> 8' in source
for sample in (32, 64, 96, 128):
    current = min(255, sample * 256 >> 8)
    glquake = min(255, sample * 256 >> 7)
    print(f'Sample {sample}, style 256: current {current}/255; GLQuake {glquake}/255')
