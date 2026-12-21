"""Actual R_ScanEdges rows/flushes and edge timing partition/layout."""
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
edge = (ROOT/'source/r_edge.c').read_text()
vid = (ROOT/'source/vid_ps2.c').read_text()
demo = (ROOT/'source/cl_demo.c').read_text()
prefix = r'''
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
static double clock_now;
static double Sys_FloatTime(void) {return clock_now;}
'''
prefix += (ROOT/'source/ps2_frame_profile.h').read_text()
prefix += r'''
double ps2_edge_parts[EP_BUCKETS];
double ps2_scan_capture_time,ps2_scan_journal_time,ps2_scan_edges_time,ps2_scan_audio_time;
double ps2_scan_current[SP_BUCKETS],ps2_scan_seconds[SP_BUCKETS];
typedef unsigned char byte;
typedef struct espan_s {int u,v,count;struct espan_s *pnext;} espan_t;
typedef struct edge_s {int u,u_step;struct edge_s *prev,*next;int surfs[2];} edge_t;
typedef struct {espan_t *spans;int spanstate;} surf_t;
static edge_t edge_head,edge_tail,edge_aftertail,edge_sentinel,dummy;
static edge_t *newedges[4],*removeedges[4];
static surf_t surfaces[3],*surface_p=surfaces+3;
static espan_t *span_p,*max_span_p;
static int edge_head_u_shift20,edge_tail_u_shift20,current_iv;
static float fv;
static int r_drawculledpolys,insert_calls,remove_calls,step_calls,spans_calls,draw_calls,audio_calls;
static struct {struct {int x,y,width;} vrect;int vrectright,vrectbottom;} r_refdef={{0,0,640},640,4};
static float ps2_surface_draw_time,ps2_surface_cache_time,ps2_surface_color_time,ps2_surface_z_time;
#define MAXSPANS 1024
#define CACHE_SIZE 32
static void R_InsertNewEdges(edge_t *a,edge_t *b) {insert_calls++;clock_now+=1;edge_head.next=&dummy;}
static void R_RemoveEdges(edge_t *e) {remove_calls++;clock_now+=2;}
static void R_StepActiveU(edge_t *e) {step_calls++;clock_now+=4;}
static void make_spans(void) {spans_calls++;clock_now+=3;span_p+=300;}
static void (*pdrawfunc)(void)=make_spans;
static void VID_UnlockBuffer(void) {}
static void VID_LockBuffer(void) {}
static void S_ExtraUpdate(void) {audio_calls++;clock_now+=1;}
static void D_DrawSurfaces(void) {draw_calls++;clock_now+=5;}
static void R_DrawCulledPolys(void) {assert(0);}
static int ps2_bench_run=4,ps2_bench_frames[3]={100,100,100};
static float ps2_bench_seconds[3]={10,10,10};
static double bench_scan_seconds[SP_BUCKETS];static unsigned bench_frame_samples=2901;
typedef int qboolean;
#define false 0
#define true 1
static struct {int width,height;} vid={640,224};
static int drawn,dx[32],dy[32],dw[32];static char texts[32][80];
static void Draw_Fill(int x,int y,int w,int h,int colour) {assert(w==640 && h==224);}
static void Draw_String(int x,int y,char *s) {
 int i,w=strlen(s)*8;assert(x>=0 && y>=0 && x+w<=640 && y+8<=224);
 for(i=0;i<drawn;i++) assert(x+w<=dx[i] || dx[i]+dw[i]<=x || y+8<=dy[i] || dy[i]+8<=y);
 dx[drawn]=x;dy[drawn]=y;dw[drawn]=w;snprintf(texts[drawn++],80,"%s",s);
}
'''
a = edge.index('#ifdef PS2_EDGE_WORK_PROFILE\n#define R_InsertNewEdges')
b = edge.index('\nvoid R_ScanEdges', a)
# EE pointers/long are 32-bit; host Windows long is 32-bit but pointers 64-bit.
scan = function(edge,'void R_ScanEdges (void)').replace('(long)(basespans', '(uintptr_t)(basespans')
parts=[prefix,function(edge,'static void R_DrawSurfacesTimed (void)'),edge[a:b],scan,
       function(vid,'void PS2_ScanProfileSet('),function(demo,'qboolean CL_PS2_DrawBenchmarkResults(void)')]
parts.append(r'''
int main(void) {
 int i;double sum=0;
 newedges[0]=newedges[3]=&dummy;removeedges[1]=&dummy;
 R_ScanEdges();
 assert(insert_calls==2 && spans_calls==4 && remove_calls==1 && step_calls==3);
 assert(draw_calls==2 && audio_calls==1);
 assert(ps2_surface_draw_time==10 && ps2_scan_audio_time==1 && ps2_scan_edges_time==28);
 assert(ps2_edge_parts[EP_INSERT]==2 && ps2_edge_parts[EP_SPANS]==12);
 assert(ps2_edge_parts[EP_REMOVE]==2 && ps2_edge_parts[EP_STEP]==12);
 /* Expected edge sum is 28: setup/loop clock has no modeled overhead here.
  * Parent edges = 28, surfaces = 10, audio = 1 => scan = 39. */
 assert(clock_now==39);
 PS2_ScanProfileSet(clock_now,ps2_surface_draw_time,0,0,0);
 for(i=SP_INSERT;i<=SP_EDGE_REST;i++) sum+=ps2_scan_current[i];
 assert(sum==ps2_scan_current[SP_EDGES]);
 assert(ps2_scan_current[SP_EDGE_REST]==0);
 for(i=0;i<SP_BUCKETS;i++) bench_scan_seconds[i]=ps2_scan_current[i]*bench_frame_samples;
 assert(CL_PS2_DrawBenchmarkResults() && drawn==16);
 assert(strstr(texts[1],"A218E") && strstr(texts[9],"Make visible spans"));
 assert(strstr(texts[13],"Edges TOTAL"));
 ps2_scan_edges_time=1;PS2_ScanProfileSet(1,0,0,0,0);assert(ps2_scan_current[SP_EDGE_REST]<0);
 puts("PASS: production four-row edge loop, last row, span flush/audio, helper call counts, exclusive child sum, signed residual and 224-line result layout");
}
''')
out=ROOT/'build/test-edge-work-profile';out.mkdir(exist_ok=True)
(out/'test.c').write_text('\n'.join(parts))
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
flags=['-DPS2_FRAME_PROFILE','-DPS2_SCAN_PROFILE','-DPS2_SCAN_WORK_PROFILE','-DPS2_EDGE_WORK_PROFILE',
       '-DPS2_DEMO1_BENCHMARK','-DPS2_DIAGNOSTIC_METRICS']
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-O2',*flags,str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env)
subprocess.run([str(out/'test.exe')],check=True,env=env)
