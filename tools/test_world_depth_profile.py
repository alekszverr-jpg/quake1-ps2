"""Compare actual instrumented Z writes and production sample/reset accounting."""
import os, subprocess
from pathlib import Path
from test_viewmodel_full_capture import function

ROOT=Path(__file__).resolve().parents[1]
scan=(ROOT/'source/d_scan.c').read_text()
vid=(ROOT/'source/vid_ps2.c').read_text()
code=r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define PS2_FRAME_PROFILE
#define PS2_GS_ALIAS_DEFER_RASTER
#define PS2_WORLD_DEPTH_PROFILE
#include "ps2_frame_profile.h"
typedef struct espan_s {int u,v,count;struct espan_s *pnext;} espan_t;
static short z[20480],expected[20480],*d_pzbuffer=z;
static int d_zwidth=640;
static float d_zistepu,d_zistepv,d_ziorigin,ps2_surface_z_time;
unsigned ps2_depth_current[3],ps2_depth_max_hw;
double ps2_depth_counts[3][3],ps2_depth_seconds[3];
double ps2_frame_seconds[FP_BUCKETS];
unsigned ps2_frame_samples,ps2_frame_negative,ps2_alias_defer_counts[3];
int r_alias_defer_status;
static double frame_profile_previous;
'''
f=function(scan,'void D_DrawZSpans (espan_t *pspan)')
code+='\n#undef PS2_WORLD_DEPTH_PROFILE\n'+f.replace('void D_DrawZSpans (','void baseline (')
code+='\n#define PS2_WORLD_DEPTH_PROFILE\n'+f
code+='\n'+function(vid,'void PS2_FrameProfileReset(void)')
code+='\n'+function(vid,'void PS2_FrameProfileRecord(double now, const double *stages, int eligible)')
code+=r'''
int main(void){
 espan_t spans[32];
 for(int t=0;t<4096;t++){
  unsigned pixels=0;
  for(int i=0;i<32;i++){
   spans[i].u=(t+i*31)%500;spans[i].v=i;spans[i].count=1+(t*7+i*11)%100;
   spans[i].pnext=i<31?&spans[i+1]:NULL;pixels+=spans[i].count;
  }
  for(int i=0;i<20480;i++)z[i]=(short)(i+t);
  d_ziorigin=0.05f+(t%7)*0.01f;d_zistepu=(t%5-2)*0.00001f;d_zistepv=0.000001f;
  baseline(spans);memcpy(expected,z,sizeof(z));
  for(int i=0;i<20480;i++)z[i]=(short)(i+t);
  memset(ps2_depth_current,0,sizeof(ps2_depth_current));D_DrawZSpans(spans);
  assert(!memcmp(z,expected,sizeof(z)));
  assert(ps2_depth_current[0]==1 && ps2_depth_current[1]==32 && ps2_depth_current[2]==pixels);
 }
 PS2_FrameProfileReset();double stages[FP_BUCKETS]={0};
 r_alias_defer_status=1;ps2_surface_z_time=0.002f;
 ps2_depth_current[0]=5;ps2_depth_current[1]=100;ps2_depth_current[2]=200;
 PS2_FrameProfileRecord(1,stages,1);assert(!ps2_frame_samples && !ps2_depth_max_hw);
 PS2_FrameProfileRecord(2,stages,1);assert(ps2_depth_max_hw==100 && ps2_depth_counts[0][1]==100);
 r_alias_defer_status=2;ps2_depth_current[1]=300;
 PS2_FrameProfileRecord(3,stages,1);assert(ps2_depth_max_hw==100 && ps2_depth_counts[1][1]==300);
 r_alias_defer_status=3;PS2_FrameProfileRecord(4,stages,1);
 assert(ps2_frame_samples==3 && ps2_depth_counts[2][1]==300);
 for(int i=0;i<3;i++)assert(ps2_depth_seconds[i] == (double)ps2_surface_z_time);
 PS2_FrameProfileRecord(5,stages,0);PS2_FrameProfileRecord(6,stages,1);
 assert(ps2_frame_samples==3);
 PS2_FrameProfileReset();assert(!ps2_depth_max_hw && !ps2_frame_samples);
 for(int i=0;i<3;i++){assert(!ps2_depth_seconds[i]);for(int k=0;k<3;k++)assert(!ps2_depth_counts[i][k]);}
 puts("PASS: 4096 production Z buffer comparisons and call/span/pixel counts; sampled HW/replay/mixed accounting, max, warmup and reset");
}
'''
out=ROOT/'build/test-world-depth-profile';out.mkdir(exist_ok=True)
(out/'test.c').write_text(code)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2','-fno-strict-aliasing','-I',str(ROOT/'source'),str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env)
subprocess.run([str(out/'test.exe')],check=True,env=env)

# Compile the entire production results function with the diagnostic macros.
# This catches placing the custom summary inside the separate title chain.
demo=(ROOT/'source/cl_demo.c').read_text()
screen=r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define PS2_FRAME_PROFILE
#define PS2_SCAN_PROFILE
#define PS2_SCAN_WORK_PROFILE
#define PS2_WORLD_DEPTH_PROFILE
#define PS2_GS_ALIAS_DEFER_RASTER
#define PS2_BENCHMARK_NO_VSYNC
#include "ps2_frame_profile.h"
typedef int qboolean;
#define true 1
#define false 0
static struct {int width,height;} vid={640,224};
static int ps2_bench_run=4,ps2_bench_frames[3]={969,969,969};
static float ps2_bench_seconds[3]={39,39,39};
static unsigned bench_frame_samples=4,bench_frame_negative,bench_alias_defer_counts[3]={2,1,1},bench_depth_max_hw=150;
static double bench_depth_counts[3][3]={{4,240,5000}},bench_depth_seconds[3]={0.004,0.001,0.001},bench_scan_seconds[SP_BUCKETS];
static int rows,title,samples;
static void Draw_Fill(int x,int y,int w,int h,int c){assert(w==640 && h==224);}
static void Draw_String(int x,int y,const char *s){
 assert(x>=0 && y>=0 && y+8<=224 && x+8*(int)strlen(s)<=640);
 if(y==32){assert(strstr(s,"A233Z"));title++;}
 if(y==136){assert(strstr(s,"Samples 4 HW 2 REPLAY 1 MIXED 1 NEG 0"));samples++;}
 if(y>=152){rows++;if(x==16 && y==152)assert(!strcmp(s,"CPU Z all ms: 1.500"));
  if(x==16 && y==164)assert(!strcmp(s,"CPU Z HW ms: 2.000"));
  if(x==336 && y==152)assert(!strcmp(s,"Z spans/HW frame: 120.000"));
  if(x==336 && y==164)assert(!strcmp(s,"Max Z spans HW: 150.000"));}
}
'''
screen+='\n'+function(demo,'qboolean CL_PS2_DrawBenchmarkResults(void)')
screen+='\nint main(void){assert(CL_PS2_DrawBenchmarkResults());assert(rows==10 && title==1 && samples==1);ps2_bench_run=3;assert(!CL_PS2_DrawBenchmarkResults());puts("PASS: actual A233Z results route, ten rows, denominators and framebuffer bounds");}\n'
(out/'screen.c').write_text(screen)
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2','-I',str(ROOT/'source'),str(out/'screen.c'),'-o',str(out/'screen.exe')],check=True,env=env)
subprocess.run([str(out/'screen.exe')],check=True,env=env)
