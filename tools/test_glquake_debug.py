"""Execute runtime comparison gate and material selection against host stubs."""
import ast
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / 'source/ps2_gs.c').read_text()
rmain = (ROOT / 'source/r_main.c').read_text()
tree = ast.parse((ROOT / 'tools/test_glquake_pairs.py').read_text())
harness = next(ast.literal_eval(n.value) for n in tree.body
               if isinstance(n, ast.Assign)
               and any(isinstance(t, ast.Name) and t.id == 'HARNESS' for t in n.targets))
harness = harness[:harness.index('/* FUNCTIONS */')]
harness = harness.replace('#define GS_PRIM(a,b,c,d,e,f,g,h,i) (e)',
                          '#define GS_PRIM(a,b,c,d,e,f,g,h,i) (c)')
funcs = '\n'.join((function(rmain, 'int PS2_GS_WorldDebugMode'),
                   function(source, 'int PS2_GS_WorldFrameColourReady'),
                   function(source, 'static void set_world_base_material')))
main = r'''
int main(void){
 gs_world_batch_surface_t s={0,128,64,0,0};gs_texture_slot_t slot={640};
 texture_stats.world_frame_ready=1;
 for(int mode=0;mode<5;mode++){
  gs_world_debug.value=mode;
  assert(PS2_GS_WorldDebugMode()==mode);
  assert(PS2_GS_WorldFrameColourReady()==(mode!=1));
  s.brush=0;set_world_base_material(&s,&slot);assert(blend==(mode!=2 && mode!=3));
  s.brush=1;set_world_base_material(&s,&slot);assert(blend==(mode!=2 && mode!=3));
 }
 gs_world_debug.value=0;texture_stats.world_preflight_reason=2;
 assert(!PS2_GS_WorldFrameColourReady());
 texture_stats.world_preflight_reason=0;texture_stats.world_frame_ready=0;
 assert(!PS2_GS_WorldFrameColourReady());
 gs_world_debug.value=99;assert(PS2_GS_WorldDebugMode()==0);
 puts("PASS: Software rejects direct scene; normal/lightmap preserve atomic gates; lightmap mode disables base texture for BSP and brushes");
}
'''
prefix = '#define PS2_GS_GLQUAKE_DEBUG\n'
state = '\nstatic struct {float value;} gs_world_debug;\nstatic struct {int world_frame_ready,world_frame_reason,world_preflight_reason;} texture_stats;\n'
out = ROOT / 'build/test-glquake-debug'
out.mkdir(parents=True, exist_ok=True)
cfile = out / 'test.c'
cfile.write_text(prefix + harness + state + funcs + main)
cc = Path('C:/msys64/mingw64/bin/gcc.exe')
env = os.environ.copy()
env['PATH'] = str(cc.parent) + os.pathsep + env['PATH']
exe = out / 'test.exe'
subprocess.run([str(cc), '-std=c99', '-O2', str(cfile), '-o', str(exe)], check=True, env=env)
subprocess.run([str(exe)], check=True, env=env)
