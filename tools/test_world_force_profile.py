"""A238F actual failure latching, capture routing, sample/reset and screen checks."""
import os, subprocess
from pathlib import Path
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1]
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
subprocess.run(['python',str(R/'tools/test_world_cost_profile.py')],check=True,env=env)
out=R/'build/test-world-force';out.mkdir(exist_ok=True)
gs=(R/'source/ps2_gs.c').read_text();vid=(R/'source/vid_ps2.c').read_text();demo=(R/'source/cl_demo.c').read_text()
h=(R/'source/ps2_gs_texture.h').read_text();enum=h[h.index('enum { WFR_UNKNOWN'):h.index('void PS2_GS_WorldForceReason')]
code=(R/'build/test-world-cost/profile.c').read_text().split('int main(void)')[0]
code=code.replace('#define PS2_WORLD_COST_PROFILE','#define PS2_WORLD_COST_PROFILE\n#define PS2_WORLD_FORCE_PROFILE')
code=code.replace('static int alias_probe_frame_failed;','static int alias_probe_frame_failed;\nstatic int world_failure_detail,world_failure_mask;\nint ps2_world_force_detail,ps2_world_force_mask;\nunsigned ps2_world_force_counts[12],ps2_world_force_masks[4];\nstatic unsigned bench_world_force_counts[12],bench_world_force_masks[4]={0,1,1,1};\nvoid PS2_GS_WorldFrameForceSoftware(void);\n'+enum)
code=code.replace(function(code,'static void Draw_String(int x,int y,const char *s)'),r'''
static void Draw_String(int x,int y,const char *s){
 assert(x>=0 && y>=0 && y+8<=224 && x+8*(int)strlen(s)<=640);
 if(y==32){assert(strstr(s,"A238F"));title++;}
 if(y>=152)rows++;
 if(y==128){assert(strstr(s,"D 3 E 0 L 2"));outcome_row++;}
 if(y==136){assert(strstr(s,"CAP ONLY 1 FORCE ONLY 1 BOTH 1"));reasons_a++;}
 if(y==144){assert(strstr(s,"PRIMARY DROP/FORCE"));reasons_b++;}
}
''')
for sig in ['static void world_failure_note(int reason, int mask)','int PS2_GS_WorldFailureDetail(void)',
 'int PS2_GS_WorldFailureMask(void)','void PS2_GS_WorldForceReason(int reason)','void PS2_GS_WorldFrameForceSoftware(void)']:
 code+='\n'+function(gs,sig)
code=code.replace('world_depth_queued,world_queued;} texture_stats;','world_depth_queued,world_queued,world_dropped,world_frame_ready;} texture_stats;')
code+=r'''
int main(void){
 for(int reason=1;reason<12;reason++){
  world_failure_detail=world_failure_mask=0;
  if(reason<3)world_failure_note(reason,1);else PS2_GS_WorldForceReason(reason);
  assert(PS2_GS_WorldFailureDetail()==reason);
  assert(PS2_GS_WorldFailureMask()==(reason<3?1:2));
  PS2_GS_WorldForceReason(WFR_SKY);world_failure_note(WFR_STAGE,1);
  assert(PS2_GS_WorldFailureDetail()==reason && PS2_GS_WorldFailureMask()==3);
 }
 world_failure_detail=world_failure_mask=0;PS2_GS_WorldFrameForceSoftware();
 assert(world_failure_detail==WFR_GENERIC && world_failure_mask==2);
 double stages[FP_BUCKETS]={0};double now=1;PS2_FrameProfileReset();
 r_world_scan_status=3;PS2_FrameProfileRecord(now,stages,1);
 assert(!ps2_world_force_counts[0]);
 for(int i=0;i<12;i++){
  ps2_world_force_detail=i;ps2_world_force_mask=i%4;PS2_FrameProfileRecord(++now,stages,1);
 }
 for(int i=0;i<12;i++)assert(ps2_world_force_counts[i]==1);
 for(int i=0;i<4;i++)assert(ps2_world_force_masks[i]==3);
 r_world_scan_status=1;PS2_FrameProfileRecord(++now,stages,1);
 PS2_FrameProfileRecord(++now,stages,0);PS2_FrameProfileRecord(++now,stages,1);
 for(int i=0;i<12;i++)assert(ps2_world_force_counts[i]==1);
 PS2_FrameProfileReset();for(int i=0;i<12;i++)assert(!ps2_world_force_counts[i]);
 for(int i=0;i<4;i++)assert(!ps2_world_force_masks[i]);
 assert(CL_PS2_DrawBenchmarkResults());
 assert(title==1 && rows==12 && outcome_row==1 && reasons_a==1 && reasons_b==1);
 puts("PASS: actual first-cause latch, overlap mask, warmup/outcome/reset and A238F screen bounds");
}
'''
(out/'profile.c').write_text(code)
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2','-I',str(R/'source'),str(out/'profile.c'),'-o',str(out/'profile.exe')],check=True,env=env)
subprocess.run([str(out/'profile.exe')],check=True,env=env)
# Actual world face routing, with diagnostic macro active.
code=(R/'build/test-world-scan-bypass/capture.c').read_text() if (R/'build/test-world-scan-bypass/capture.c').exists() else (R/'build/test-world-scan-bypass/world.c').read_text()

code=code.split('int main(void)')[0]
code=code.replace('#define PS2_WORLD_FORCE(reason) PS2_GS_WorldFrameForceSoftware()',
 '#define PS2_WORLD_FORCE(reason) do { last_reason=(reason); PS2_GS_WorldFrameForceSoftware(); } while(0)\nstatic int last_reason;\n'+enum)
code+=r"""
int main(void){
 plane_t plane={{.25f,-.5f,1},20};poly_t poly={4};texture_t texture={64,64,{0}};
 texinfo_t info={&texture};msurface_t face={&poly,&plane,0,&info};
 face.flags=SURF_DRAWSKY;D_PS2_CaptureWorldFace(&face);assert(last_reason==WFR_SKY);
 face.flags=SURF_DRAWBACKGROUND;D_PS2_CaptureWorldFace(&face);assert(last_reason==WFR_BACKGROUND);
 face.flags=0;face.ps2_gs_poly=0;D_PS2_CaptureWorldFace(&face);assert(last_reason==WFR_MESH);
 face.ps2_gs_poly=&poly;face.flags=0;poly.numverts=33;
 D_PS2_CaptureWorldFace(&face);assert(last_reason==WFR_MESH);
 poly.numverts=4;visible=-1;D_PS2_CaptureWorldFace(&face);assert(last_reason==WFR_CLIP);
 visible=0;int saved=forced;D_PS2_CaptureWorldFace(&face);assert(forced==saved);
 visible=1;plane.dist=0;D_PS2_CaptureWorldFace(&face);assert(last_reason==WFR_PLANE);
 plane.dist=20;owned=0;D_PS2_CaptureWorldFace(&face);assert(last_reason==WFR_SURFACE);
 puts("PASS: actual sky/background/mesh/clip/plane/surface routing; clipped-away face stays absent");
}
"""
(out/'capture.c').write_text(code)
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2',str(out/'capture.c'),'-lm','-o',str(out/'capture.exe')],check=True,env=env)
subprocess.run([str(out/'capture.exe')],check=True,env=env)
recover=function((R/'source/r_main.c').read_text(),'static void R_WorldRecoverScan(void)')
assert recover.index('PS2_GS_WorldFailureDetail()') < recover.index('PS2_GS_TextureCacheBeginFrame()')
assert recover.index('PS2_GS_WorldFailureMask()') < recover.index('PS2_GS_WorldFrameForceSoftware()')
reset=function(gs,'void PS2_GS_TextureCacheBeginFrame(void)')
assert 'world_failure_detail = world_failure_mask = 0;' in reset
assert gs.count('world_failure_note(WFR_STAGE, 1);')==2
assert 'world_failure_note(WFR_BATCH, 1);' in gs
print('PASS: snapshot before recovery force/reset; capacity sites and queue reset instrumentation')
