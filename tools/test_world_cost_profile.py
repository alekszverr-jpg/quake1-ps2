"""Actual outcome accounting, primary rejection classification and result screen."""
import os, subprocess
from pathlib import Path
from test_viewmodel_full_capture import function
ROOT=Path(__file__).resolve().parents[1]
out=ROOT/'build/test-world-cost';out.mkdir(exist_ok=True)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
subprocess.run(['python',str(ROOT/'tools/test_world_scan_bypass.py')],check=True,env=env)
base=(ROOT/'build/test-world-scan-bypass/profile.c').read_text()
code=base[:base.index('void PS2_FrameProfileReset(void)')]
code=code.replace('#define PS2_WORLD_SCAN_BYPASS','#define PS2_WORLD_SCAN_BYPASS\n#define PS2_WORLD_COST_PROFILE\n#define PS2_NATIVE_BRUSH_POLYGONS')
code+=r'''
double ps2_world_cost_current[2],ps2_world_cost_seconds[4][WC_BUCKETS];
unsigned ps2_world_cost_counts[4],ps2_world_failure_counts[9];
int ps2_world_failure_class;
static double bench_world_cost_seconds[4][WC_BUCKETS];
static unsigned bench_world_cost_counts[4]={0,3,0,2},bench_world_failure_counts[9]={0,0,0,2};
static int outcome_row,reasons_a,reasons_b;
static struct {int world_frame_reason,world_rejected,brush_capture_rejected,world_depth_skipped,
 world_depth_queued,world_queued;} texture_stats;
static int alias_probe_frame_failed;
'''
code=code.replace(function(code,'static void Draw_String(int x,int y,const char *s)'),r'''
static int outcome_row,reasons_a,reasons_b;
static void Draw_String(int x,int y,const char *s){
 assert(x>=0 && y>=0 && y+8<=224 && x+8*(int)strlen(s)<=640);
 if(y==32){assert(strstr(s,"A237D"));title++;}
 if(y>=152){rows++;if(x==16 && y==152)assert(!strcmp(s,"Direct TOTAL: 10.000"));
  if(x==336 && y==152)assert(!strcmp(s,"Late TOTAL: 20.000"));}
 if(y==128){assert(strstr(s,"D 3 E 0 L 2"));outcome_row++;}
 if(y==136){assert(strstr(s,"DROP/FORCE"));reasons_a++;}
 if(y==144){assert(strstr(s,"DEPTH"));reasons_b++;}
}
''')
vid=(ROOT/'source/vid_ps2.c').read_text();demo=(ROOT/'source/cl_demo.c').read_text()
for signature,source in [('void PS2_FrameProfileReset(void)',vid),
 ('void PS2_FrameProfileRecord(double now, const double *stages, int eligible)',vid),
 ('qboolean CL_PS2_DrawBenchmarkResults(void)',demo[demo.rindex('qboolean CL_PS2_DrawBenchmarkResults(void)'):]),
 ('int PS2_GS_WorldFailureClass(void)',(ROOT/'source/ps2_gs.c').read_text())]:
 code+='\n'+function(source,signature)
code+=r'''
int main(void){
 double stages[FP_BUCKETS]={0};double now=1;
 stages[FP_WORLD]=.001;stages[FP_BRUSH]=.002;stages[FP_PRESENT]=.003;
 stages[FP_ENTITY]=.004;stages[FP_WEAPON]=.005;
 ps2_world_cost_current[0]=.007;ps2_world_cost_current[1]=.011;
 PS2_FrameProfileReset();r_world_scan_status=3;ps2_world_failure_class=0;
 PS2_FrameProfileRecord(now,stages,1);assert(!ps2_world_cost_counts[3]);
 for(int status=0;status<4;status++){
  r_world_scan_status=status;PS2_FrameProfileRecord(++now,stages,1);
 }
 for(int reason=0;reason<9;reason++){
  ps2_world_failure_class=reason;PS2_FrameProfileRecord(++now,stages,1);
 }
 assert(ps2_frame_samples==13);
 for(int i=0;i<4;i++){
  unsigned n=i==3?10:1;assert(ps2_world_cost_counts[i]==n);
  assert(fabs(ps2_world_cost_seconds[i][WC_TOTAL]-n)<1e-9);
  assert(fabs(ps2_world_cost_seconds[i][WC_INVENTORY]-.007*n)<1e-9);
  assert(fabs(ps2_world_cost_seconds[i][WC_REBUILD]-.011*n)<1e-9);
  assert(fabs(ps2_world_cost_seconds[i][WC_CAPTURE]-.003*n)<1e-9);
  assert(fabs(ps2_world_cost_seconds[i][WC_PRESENT]-.003*n)<1e-9);
  assert(fabs(ps2_world_cost_seconds[i][WC_ENTITIES]-.009*n)<1e-9);
 }
 for(int i=0;i<9;i++)assert(ps2_world_failure_counts[i]==(i?1:2));
 PS2_FrameProfileRecord(++now,stages,0);PS2_FrameProfileRecord(++now,stages,1);
 assert(ps2_frame_samples==13); // eligibility gap starts a fresh warmup
 for(int reason=1;reason<=7;reason++){
  memset(&texture_stats,0,sizeof(texture_stats));alias_probe_frame_failed=0;
  texture_stats.world_frame_reason=reason;
  if(reason==2){
   texture_stats.world_rejected=1;texture_stats.brush_capture_rejected=1;alias_probe_frame_failed=1;
   assert(PS2_GS_WorldFailureClass()==1);texture_stats.world_rejected=0;
   assert(PS2_GS_WorldFailureClass()==2);texture_stats.brush_capture_rejected=0;
   assert(PS2_GS_WorldFailureClass()==3);alias_probe_frame_failed=0;
   texture_stats.world_depth_skipped=1;assert(PS2_GS_WorldFailureClass()==4);
   texture_stats.world_depth_skipped=0;assert(PS2_GS_WorldFailureClass()==8);
  }else{int expected=reason==3?0:reason==4?5:reason==5?6:reason==6?7:8;
   assert(PS2_GS_WorldFailureClass()==expected);}
 }
 bench_world_cost_seconds[1][WC_TOTAL]=.030;bench_world_cost_seconds[3][WC_TOTAL]=.040;
 assert(CL_PS2_DrawBenchmarkResults());assert(title==1 && rows==10 && outcome_row==1 && reasons_a==1 && reasons_b==1);
 PS2_FrameProfileReset();for(int i=0;i<4;i++)assert(!ps2_world_cost_counts[i]);
 for(int i=0;i<9;i++)assert(!ps2_world_failure_counts[i]);
 puts("PASS: actual warmup/outcome times, exclusive rejection priority, reset and full A237D screen bounds");
}
'''
code='#include <math.h>\n'+code
(out/'profile.c').write_text(code)
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2','-I',str(ROOT/'source'),str(out/'profile.c'),'-o',str(out/'profile.exe')],check=True,env=env)
subprocess.run([str(out/'profile.exe')],check=True,env=env)
main=(ROOT/'source/r_main.c').read_text()
recover=function(main,'static void R_WorldRecoverScan(void)')
assert recover.index('PS2_GS_WorldFailureClass()') < recover.index('PS2_GS_TextureCacheBeginFrame()')
assert 'ps2_world_cost_current[1] += Sys_FloatTime() - started;' in recover
render=function(main,'void R_RenderView_ (void)')
assert render.index('ps2_world_failure_class = -1;') < render.index('R_EdgeDrawing ();')
assert render.count('R_DrawParticles ();')==1
print('PASS: rejection snapshot before queue clear, per-frame timing reset and single particle simulation')
