"""Check production native alias state, frame gate, depth scale and audit clear."""
import ast
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT/'source/ps2_gs.c').read_text()
tree = ast.parse((ROOT/'tools/test_alias_model_reuse.py').read_text())
prefix = next(ast.literal_eval(n.value) for n in tree.body
              if isinstance(n, ast.Assign) and any(isinstance(t,ast.Name) and t.id=='prefix' for t in n.targets))
prefix = prefix.replace('static int alias_depth(int z,int pass){return z+pass;}', '')
prefix = prefix.replace('#define GS_SET_TEST(...) VALUE(__VA_ARGS__)', '#define GS_SET_TEST(...) checked_test(__VA_ARGS__)')
prefix += r'''
#define PS2_GS_NATIVE_WORLD_Z32
#define PRIM_SPRITE 6
#define PS2_GS_NATIVE_WORLD_DEPTH
#define PS2_GS_ALIAS_MODEL_REUSE
#define PS2_GS_VIEWMODEL_VISIBILITY_MASK
static int expected_date,test_calls,ready,overlay_calls,mask_calls,alias_calls,debug_mode;
static uint64_t checked_test(int ate,int atst,int aref,int afail,int date,int datm,int zte,int ztst){
 assert(ate==1 && atst==6 && aref==0 && afail==0);
 assert(date==expected_date && datm==expected_date && zte==1 && ztst==2);
 test_calls++; return 0;
}
static int PS2_GS_WorldFrameColourReady(void){return ready;}
static void draw_entity_overlay(void){overlay_calls++;}
static void prepare_entity_visibility_mask(void){mask_calls++;}
static void PS2_GS_AliasDirectDraw(void){alias_calls++;}
static int PS2_GS_WorldDebugMode(void){return debug_mode;}
'''
body = function(source,'static void PS2_GS_AliasDirectDrawPass(int viewmodel_pass)\n{')
layer = function(source,'static void draw_alias_scene_layer(int direct_scene)\n{')
background = function(source,'static void draw_coverage_background(int width, int height)\n{')
parts = [prefix, function(source,'static uint32 world_depth(float inverse_z)\n{'),
         function(source,'static uint32 alias_depth(int inverse_z, int viewmodel)\n{'),
         function(source,'static int alias_texture_extent(int size, int minimum)\n{'),
         body.replace('PS2_GS_AliasDirectDrawPass','Baseline'), layer.replace('draw_alias_scene_layer','BaselineLayer'),
         '#define PS2_GS_ALIAS_NATIVE_DEPTH_AUDIT',
         body.replace('PS2_GS_AliasDirectDrawPass','Native'), layer.replace('draw_alias_scene_layer','NativeLayer'),
         '#define PS2_GS_VIEWMODEL_SINGLE_COLOR', body.replace('PS2_GS_AliasDirectDrawPass','NativeSingle'),
         '#undef PS2_GS_ALIAS_NATIVE_DEPTH_AUDIT', body.replace('PS2_GS_AliasDirectDrawPass','BaselineSingle'),
         # Background TEST is intentionally a separate policy (no Z writes).
         r'''
#undef GS_SET_TEST
#define GS_SET_TEST(a,b,c,d,e,f,g,h) audit_test(a,b,c,d,e,f,g,h)
#undef GS_SET_ZBUF
#define GS_SET_ZBUF(a,b,c) audit_zbuf(a,b,c)
static int clears,clear_zmasked;
static uint64_t audit_test(int a,int b,int c,int d,int e,int f,int g,int h){
 assert(!(a|b|c|d|e|f|g|h));clears++;return 0;
}
static uint64_t audit_zbuf(int a,int b,int masked){assert(masked==1);clear_zmasked++;return 0;}
''', background.replace('draw_coverage_background','BaselineBackground'),
         '#define PS2_GS_ALIAS_NATIVE_DEPTH_AUDIT', background.replace('draw_coverage_background','NativeBackground'),
         r'''
static void check_layer(void (*fn)(int),int native){
 for(int direct=0;direct<2;direct++)for(ready=0;ready<2;ready++){
  overlay_calls=mask_calls=alias_calls=0;fn(direct);
  assert(alias_calls==(direct && ready));
  assert(overlay_calls==(direct && ready && !native));
  assert(mask_calls==overlay_calls);
 }
}
int main(void){
 alias_probe_model_count=2;alias_probe_triangle_count=2;
 for(int m=0;m<2;m++){
  alias_probe_models[m]=(gs_alias_probe_model_t){skins[0],32,32,m,m};
  alias_probe_model_index[m]=m;alias_probe_viewmodel[m]=m;
  for(int v=0;v<3;v++){alias_probe_vertices[m*3+v].inverse_z=100000;}
 }
 for(int pass=0;pass<2;pass++){
  test_calls=0;expected_date=1;Baseline(pass);assert(test_calls==1);
  test_calls=0;expected_date=pass;Native(pass);assert(test_calls==1);
  test_calls=0;expected_date=pass?0:1;BaselineSingle(pass);assert(test_calls==1);
  test_calls=0;expected_date=0;NativeSingle(pass);assert(test_calls==1);
 }
 check_layer(BaselineLayer,0);check_layer(NativeLayer,1);
 for(debug_mode=0;debug_mode<5;debug_mode++){
  clears=clear_zmasked=0;BaselineBackground(640,200);
  assert(clears==(debug_mode==2 || debug_mode==3));
  clears=clear_zmasked=0;NativeBackground(640,200);
  assert(clears==1 && clear_zmasked==1);
  NativeBackground(0,200);NativeBackground(640,0);assert(clears==1);
 }
 uint32 previous=0;
 for(int i=1;i<=200000;i++){
  int zi=i*2000;float q=(float)zi*(1.0f/2147483648.0f);
  uint32 z=alias_depth(zi,0);
  assert(z==world_depth(q) && z>=previous);previous=z;
  /* Weapon bias is undone before GS mapping. Compare within float rounding. */
  uint32 weapon=alias_depth(zi*3,1);
  assert((weapon>z?weapon-z:z-weapon)<=256);
 }
 assert(world_depth(0)==1 && alias_depth(-1,0)==1);
 assert(world_depth(1)==2147483520u);
 puts("PASS: production world/weapon TEST policies, accepted/rejected frame routing, depth scale and CPU-free audit background");
}
''']
out = ROOT/'build/test-alias-native-depth'
out.mkdir(exist_ok=True)
(out/'test.c').write_text('\n'.join(parts))
env = os.environ.copy()
env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2','-Wall',str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env)
subprocess.run([str(out/'test.exe')],check=True,env=env)
