"""Actual A242P coarse accounting and full stage/outcome screen checks."""
import os, subprocess
from pathlib import Path
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1];out=R/'build/test-native-stage';out.mkdir(exist_ok=True)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
subprocess.run(['python',str(R/'tools/test_world_scan_bypass.py')],check=True,env=env)
code=(R/'build/test-world-scan-bypass/profile.c').read_text().split('int main(void)')[0]
code=code.replace('#define PS2_WORLD_SCAN_BYPASS','#define PS2_WORLD_SCAN_BYPASS\n#define PS2_NATIVE_BRUSH_POLYGONS\n#define PS2_NATIVE_WORLD_VERTEX_LIMIT\n#define PS2_WORLD_SINGLE_PASS\n#define PS2_NATIVE_STAGE_PROFILE')
code=code.replace(function(code,'static void Draw_String(int x,int y,const char *s)'),r'''
static void Draw_String(int x,int y,const char *s){
 assert(x>=0 && y>=0 && y+8<=224 && x+8*(int)strlen(s)<=640);
 if(y==32){assert(strstr(s,"A242P"));title++;}
 if(y==136){assert(strstr(s,"Samples 2 NEG 1 HW 2 REPLAY 0 MIXED 0"));samples++;}
 if(y==144){assert(!strcmp(s,"WORLD DIRECT 2 EARLY 0 LATE 0"));zrow++;}
 if(y>=152){
  static const char *labels[10]={"World/PVS capture", "Brush capture", "Scan/audio tail", "Entities", "Weapon",
   "Particles", "VID prep", "GS submit/wait", "Other (residual)", "TOTAL FRAME"};
  int i=(x==16?0:5)+(y-152)/12;char expected[100];
  double ms=i<8?i+1:i==8?-6:30;
  snprintf(expected,sizeof(expected),"%s: %.3f",labels[i],ms);assert(!strcmp(s,expected));rows++;
 }
}
''')
code='#include <math.h>\n'+code
code+=r'''
int main(void){
 double stages[FP_BUCKETS]={0};for(int i=0;i<FP_OTHER;i++)stages[i]=.001*(i+1);
 PS2_FrameProfileReset();r_world_scan_status=1;r_alias_defer_status=1;ps2_depth_defer_status=2;
 PS2_FrameProfileRecord(1,stages,1);assert(!ps2_frame_samples);
 PS2_FrameProfileRecord(1.05,stages,1);assert(ps2_frame_samples==1 && !ps2_frame_negative);
 assert(fabs(ps2_frame_seconds[FP_OTHER]-.014)<1e-9);
 PS2_FrameProfileRecord(1.06,stages,1);assert(ps2_frame_samples==2 && ps2_frame_negative==1);
 double sum=0;for(int i=0;i<=FP_OTHER;i++)sum+=ps2_frame_seconds[i];
 assert(fabs(sum-ps2_frame_seconds[FP_TOTAL])<1e-9 && fabs(sum-.06)<1e-9);
 PS2_FrameProfileRecord(1.1,stages,0);PS2_FrameProfileRecord(1.2,stages,1);
 assert(ps2_frame_samples==2); // eligibility gap establishes another warmup boundary
 bench_frame_samples=ps2_frame_samples;bench_frame_negative=ps2_frame_negative;
 for(int i=0;i<FP_BUCKETS;i++)bench_frame_seconds[i]=ps2_frame_seconds[i];
 for(int i=0;i<3;i++){bench_world_scan_counts[i]=ps2_world_scan_counts[i];bench_alias_defer_counts[i]=ps2_alias_defer_counts[i];}
 assert(CL_PS2_DrawBenchmarkResults());assert(rows==10 && title==1 && samples==1 && zrow==1);
 PS2_FrameProfileReset();assert(!ps2_frame_samples && !ps2_frame_negative);
 for(int i=0;i<FP_BUCKETS;i++)assert(!ps2_frame_seconds[i]);
 puts("PASS: actual coarse signed residual/additivity, warmup/gaps, reset, all ten A242P stage values, ownership rows and 640x224 bounds");
}
'''
(out/'profile.c').write_text(code)
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2','-I',str(R/'source'),str(out/'profile.c'),'-o',str(out/'profile.exe')],check=True,env=env)
subprocess.run([str(out/'profile.exe')],check=True,env=env)
# Build-helper preserves A241S rendering flags and removes only nested profiling.
helper=(R/'tools/build_a242p_native_stages.py').read_text()
assert "args.remove(option)" in helper and "args.append('--native-stage-profile')" in helper
print('PASS: diagnostic build derives from accepted A241S command; no gameplay rebuild')
