"""Production journal replay, capacity/partial-list transition and storage lifetime."""
import os, subprocess
from pathlib import Path
from test_viewmodel_full_capture import function

ROOT=Path(__file__).resolve().parents[1]
scan=(ROOT/'source/d_scan.c').read_text()
main=(ROOT/'source/r_main.c').read_text()
vid=(ROOT/'source/vid_ps2.c').read_text()
demo=(ROOT/'source/cl_demo.c').read_text()
out=ROOT/'build/test-world-depth-defer';out.mkdir(exist_ok=True)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
prefix=r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct espan_s {int u,v,count;struct espan_s *pnext;} espan_t;
static short pixels[20480],expected[20480],initial[20480],*d_pzbuffer=pixels;
static int d_zwidth=640;
static float d_zistepu,d_zistepv,d_ziorigin;
void D_DrawZSpans(espan_t *span);
'''
f=function(scan,'void D_DrawZSpans (espan_t *pspan)')
code=prefix+'\n#undef PS2_WORLD_DEPTH_DEFER\n'+f.replace('void D_DrawZSpans (','void baseline (')
start=scan.index('#ifdef PS2_WORLD_DEPTH_DEFER\n#ifndef PS2_DEPTH_JOURNAL_CAPACITY')
code+='\n#define PS2_WORLD_DEPTH_DEFER\n'+scan[start:scan.index('void D_DrawZSpans (espan_t *pspan)',start)]+f
code+=r'''
static void make_spans(espan_t *spans,int t,int batch,int n){
 for(int i=0;i<n;i++){
  spans[i].u=(t+batch*13+i*31)%500;spans[i].v=i%32;spans[i].count=1+(t*7+i*11+batch)%100;
  spans[i].pnext=i<n-1?&spans[i+1]:NULL;
 }
 d_zistepu=(batch%5-2)*0.00001f;d_zistepv=(batch%3)*0.000001f;
 d_ziorigin=batch%17?0.05f+(batch%7)*0.01f:-0.9f;
}
int main(void){
 espan_t spans[33];int overflows=0,discards=0,replays=0;
 assert(sizeof(depth_journal_span_t)==20);
 for(int t=0;t<2048;t++){
  int batches=1+t%257,n=1+t%33;
  for(int i=0;i<20480;i++)initial[i]=(short)(i+t);
  memcpy(pixels,initial,sizeof(pixels));
  for(int b=0;b<batches;b++){make_spans(spans,t,b,n);baseline(spans);}
  memcpy(expected,pixels,sizeof(pixels));memcpy(pixels,initial,sizeof(pixels));
  D_PS2_DepthBegin(1);
  for(int b=0;b<batches;b++){
   make_spans(spans,t,b,n);D_DrawZSpans(spans);
   memset(spans,0x55,sizeof(spans)); /* edge flushes reuse this storage */
  }
  int overflow=ps2_depth_defer_status==4,accepted=t&1;
  float zu=d_zistepu,zv=d_zistepv,zo=d_ziorigin;
  if(!overflow)assert(!memcmp(pixels,initial,sizeof(pixels)));
  D_PS2_DepthResolve(accepted);
  assert(d_zistepu==zu && d_zistepv==zv && d_ziorigin==zo);
  assert(!depth_journal_active && !depth_journal_count);
  assert(ps2_depth_defer_status==(overflow?4:accepted?2:3));
  assert(!memcmp(pixels,overflow || !accepted?expected:initial,sizeof(pixels)));
  short resolved[20480];memcpy(resolved,pixels,sizeof(pixels));
  D_PS2_DepthResolve(!accepted);assert(!memcmp(pixels,resolved,sizeof(pixels)));
  if(overflow)overflows++;else if(accepted)discards++;else replays++;
  /* Off/Software path never journals and preserves the original output. */
  memcpy(pixels,initial,sizeof(pixels));D_PS2_DepthBegin(0);
  for(int b=0;b<batches;b++){make_spans(spans,t,b,n);D_DrawZSpans(spans);}
  assert(!memcmp(pixels,expected,sizeof(pixels)) && ps2_depth_defer_status==0);
 }
 assert(overflows>0 && replays>0 && discards>0);
 /* Exact capacity followed by a new span: no drop/duplicate on transition. */
 D_PS2_DepthBegin(1);make_spans(spans,0,0,1);
 for(int i=0;i<PS2_DEPTH_JOURNAL_CAPACITY;i++)D_DrawZSpans(spans);
 assert(depth_journal_count==PS2_DEPTH_JOURNAL_CAPACITY && depth_journal_active);
 D_DrawZSpans(spans);assert(!depth_journal_active && ps2_depth_defer_status==4);
 printf("PASS: capacity %d, 2048 production frames; discard/replay/overflow, reused spans, planes and exact-full transition\n",PS2_DEPTH_JOURNAL_CAPACITY);
}
'''
(out/'journal.c').write_text(code)
for capacity in (8,8192):
    exe=out/f'journal-{capacity}.exe'
    subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2','-fno-strict-aliasing',f'-DPS2_DEPTH_JOURNAL_CAPACITY={capacity}',str(out/'journal.c'),'-o',str(exe)],check=True,env=env)
    subprocess.run([str(exe)],check=True,env=env)
render=function(main,'void R_RenderView_ (void)')
assert render.index('D_PS2_DepthBegin(')<render.index('R_EdgeDrawing ();')
assert render.index('if (!alias_deferred) D_PS2_DepthResolve(0);')<render.index('R_DrawEntitiesOnList ();')
assert render.index('D_PS2_DepthResolve(alias_deferred')<render.index('R_AliasResolveDeferredEntities(')<render.index('D_PS2_LazyResolve()')
assert render.count('R_DrawParticles ();')==1
print('PASS: original-order depth/entity/colour recovery and one particle simulation pass')

profile=r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define PS2_FRAME_PROFILE
#define PS2_FRAME_SUMMARY
#define PS2_WORLD_DEPTH_DEFER
#define PS2_GS_ALIAS_DEFER_RASTER
#include "ps2_frame_profile.h"
double ps2_frame_seconds[FP_BUCKETS];
unsigned ps2_frame_samples,ps2_frame_negative,ps2_depth_defer_counts[3],ps2_alias_defer_counts[3];
int ps2_depth_defer_status,r_alias_defer_status;
static double frame_profile_previous;
typedef int qboolean;
#define true 1
#define false 0
static struct {int width,height;} vid={640,224};
static int ps2_bench_run=4,ps2_bench_frames[3]={969,969,969};
static float ps2_bench_seconds[3]={39,39,39};
static unsigned bench_frame_samples=4,bench_frame_negative,bench_alias_defer_counts[3]={2,1,1},bench_depth_defer_counts[3]={2,1,1};
static double bench_frame_seconds[FP_BUCKETS];
static int rows,title,samples,zrow;
static void Draw_Fill(int x,int y,int w,int h,int c){assert(w==640 && h==224);}
static void Draw_String(int x,int y,const char *s){
 assert(x>=0 && y>=0 && y+8<=224 && x+8*(int)strlen(s)<=640);
 if(y==32){assert(strstr(s,"A234Z"));title++;}
 if(y==136){assert(strstr(s,"Samples 4 NEG 0 HW 2 REPLAY 1 MIXED 1"));samples++;}
 if(y==144){assert(!strcmp(s,"Z SKIP 2 REPLAY 1 FULL 1"));zrow++;}
 if(y>=152){rows++;if(x==16 && y==152)assert(strstr(s,"World:"));
  if(x==336 && y==200)assert(strstr(s,"TOTAL FRAME:"));}
}
'''
profile+='\n'+function(vid,'void PS2_FrameProfileReset(void)')
profile+='\n'+function(vid,'void PS2_FrameProfileRecord(double now, const double *stages, int eligible)')
profile+='\n'+function(demo,'qboolean CL_PS2_DrawBenchmarkResults(void)')
profile+=r'''
int main(void){
 double stages[FP_BUCKETS]={0};PS2_FrameProfileReset();
 ps2_depth_defer_status=2;r_alias_defer_status=1;PS2_FrameProfileRecord(1,stages,1);
 assert(!ps2_frame_samples && !ps2_depth_defer_counts[0]);
 for(int status=2;status<=4;status++){ps2_depth_defer_status=status;PS2_FrameProfileRecord(status,stages,1);}
 for(int i=0;i<3;i++)assert(ps2_depth_defer_counts[i]==1);
 ps2_depth_defer_status=0;PS2_FrameProfileRecord(5,stages,1);
 for(int i=0;i<3;i++)assert(ps2_depth_defer_counts[i]==1);
 assert(CL_PS2_DrawBenchmarkResults());assert(rows==10 && title==1 && samples==1 && zrow==1);
 PS2_FrameProfileReset();for(int i=0;i<3;i++)assert(!ps2_depth_defer_counts[i]);
 puts("PASS: production sample/reset and actual A234Z screen routing, counters and bounds");
}
'''
(out/'profile.c').write_text(profile)
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2','-I',str(ROOT/'source'),str(out/'profile.c'),'-o',str(out/'profile.exe')],check=True,env=env)
subprocess.run([str(out/'profile.exe')],check=True,env=env)
