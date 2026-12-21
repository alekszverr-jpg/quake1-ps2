"""Production scan timing wrappers, exclusive partition and result layout."""
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
edge = (ROOT/'source/d_edge.c').read_text()
vid = (ROOT/'source/vid_ps2.c').read_text()
demo = (ROOT/'source/cl_demo.c').read_text()
redge = (ROOT/'source/r_edge.c').read_text()
a = edge.index('#ifdef PS2_SCAN_WORK_PROFILE\n#define PS2_GS_ConsiderWorldSurface')
b = edge.index('\nvoid D_DrawSurfaces', a)
c = redge.index('ps2_scan_edges_time = Sys_FloatTime()')
d = redge.index(';', c) + 1
prefix = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
static double clock_now;
static double Sys_FloatTime(void) {return clock_now;}
'''
prefix += (ROOT/'source/ps2_frame_profile.h').read_text()
prefix += r'''
double ps2_scan_capture_time,ps2_scan_journal_time,ps2_scan_edges_time,ps2_scan_audio_time;
double ps2_scan_current[SP_BUCKETS],ps2_scan_seconds[SP_BUCKETS];
double ps2_frame_seconds[FP_BUCKETS];unsigned ps2_frame_samples,ps2_frame_negative;
static double frame_profile_previous;
static int ps2_bench_run=4, ps2_bench_frames[3]={100,100,100};
static float ps2_bench_seconds[3]={10,10,10};
static double bench_scan_seconds[SP_BUCKETS];
static unsigned bench_frame_samples;
static int calls;
static int PS2_GS_ConsiderWorldSurface(int reason) {calls++;clock_now+=2; if(reason) return 0;return 1;}
static int PS2_GS_QueueWaterPolygon(int reason) {calls++;clock_now+=3;return reason;}
static int D_PS2_LazyQueue(int reason) {calls++;clock_now+=4;if(reason) return 0;return 1;}
typedef int qboolean;
#define true 1
#define false 0
static struct {int width,height;} vid={640,224};
static int drawn,dx[32],dy[32],dw[32];static char texts[32][80];
static void Draw_Fill(int x,int y,int w,int h,int colour) {assert(w==640 && h==224);}
static void Draw_String(int x,int y,char *s) {
 int i,w=strlen(s)*8;assert(x>=0 && y>=0 && x+w<=640 && y+8<=224);
 for(i=0;i<drawn;i++) assert(x+w<=dx[i] || dx[i]+dw[i]<=x || y+8<=dy[i] || dy[i]+8<=y);
 dx[drawn]=x;dy[drawn]=y;dw[drawn]=w;snprintf(texts[drawn++],80,"%s",s);
}
'''
parts = [prefix,edge[a:b],function(vid,'void PS2_ScanProfileSet('),
         function(vid,'void PS2_FrameProfileReset(void)'),
         function(vid,'void PS2_FrameProfileRecord(double now, const double *stages, int eligible)'),
         function(demo,'qboolean CL_PS2_DrawBenchmarkResults(void)'),
         'static void finish_edges(double ps2_scan_started,double ps2_surface_draw_time) {\n'+redge[c:d]+'\n}']
parts.append(r'''
int main(void) {
 int i;double sum,stages[FP_OTHER]={0};
 assert(PS2_GS_ConsiderWorldSurface(0)==1);assert(PS2_GS_ConsiderWorldSurface(1)==0);
 assert(PS2_GS_QueueWaterPolygon(-1)==-1);assert(D_PS2_LazyQueue(0)==1);assert(D_PS2_LazyQueue(1)==0);
 assert(calls==5 && ps2_scan_capture_time==7 && ps2_scan_journal_time==8);
 clock_now=25;ps2_scan_audio_time=1;finish_edges(1,18);assert(ps2_scan_edges_time==5);
 ps2_scan_capture_time=5;ps2_scan_journal_time=1;ps2_scan_edges_time=8;ps2_scan_audio_time=1;
 PS2_ScanProfileSet(30,20,2,3,4);
 assert(ps2_scan_current[SP_SURFACE_REST]==5 && ps2_scan_current[SP_SCAN_REST]==1);
 sum=0;for(i=0;i<SP_BUCKETS;i++) if(i!=SP_TOTAL) sum+=ps2_scan_current[i];
 assert(sum==30 && sum==ps2_scan_current[SP_TOTAL]);
 PS2_FrameProfileReset();PS2_ScanProfileSet(30,20,2,3,4);
 PS2_FrameProfileRecord(1,stages,1);assert(ps2_scan_seconds[SP_CAPTURE]==0);
 PS2_FrameProfileRecord(2,stages,1);PS2_FrameProfileRecord(3,stages,0);
 assert(ps2_scan_seconds[SP_CAPTURE]==5 && ps2_scan_seconds[SP_TOTAL]==30);
 PS2_FrameProfileReset();assert(ps2_scan_seconds[SP_CAPTURE]==0);
 PS2_ScanProfileSet(1,1,2,3,4);
 assert(ps2_scan_current[SP_SURFACE_REST]<0 && ps2_scan_current[SP_SCAN_REST]<0);
 bench_frame_samples=2901;
 for(i=0;i<SP_BUCKETS;i++) bench_scan_seconds[i]=123;
 assert(CL_PS2_DrawBenchmarkResults() && drawn==18);
 assert(strstr(texts[1],"A217S") && strstr(texts[14],"GS capture/prepare"));
 puts("PASS: single evaluation/early returns, capture+journal timing, edge exclusion, signed exclusive sum, eligibility/reset and ten-row 224-line layout");
}
''')
out = ROOT/'build/test-scan-work-profile'
out.mkdir(exist_ok=True)
(out/'test.c').write_text('\n'.join(parts))
env = os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
flags=['-DPS2_FRAME_PROFILE','-DPS2_SCAN_PROFILE','-DPS2_SCAN_WORK_PROFILE','-DPS2_DEMO1_BENCHMARK']
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-O2',*flags,str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env)
subprocess.run([str(out/'test.exe')],check=True,env=env)
