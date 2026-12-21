"""Actual host filter/present wrapper: policy equivalence and completed pacing samples."""
import os,subprocess
from pathlib import Path
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1];env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
host=(R/'source/host.c').read_text();gs=(R/'source/ps2_gs.c').read_text();vid=(R/'source/vid_ps2.c').read_text()
c=r"""
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#define PS2_PACING_AUDIT_IMPLEMENTATION
#include "ps2_pacing_audit.h"
typedef uint64_t uint64;
typedef int qboolean;
#define true 1
#define false 0
static double now,realtime,oldrealtime;static float host_frametime;
static struct {int timedemo;} cls;static struct {float value;} host_framerate;
float Sys_FloatTime(void){return (float)now;}
#define PS2_BENCHMARK_NO_VSYNC
static int uncapped,events;static uint64_t csr;static uint64_t *CSR=&csr;
static int CL_PS2_TimedemoUncapped(void){return uncapped;}
#define BEGIN_GS_PACKET(x) do {events=events*10+1;} while(0)
#define GIF_TAG_AD(...) do {events=events*10+2;} while(0)
#define GIF_DATA_AD(...) do {events=events*10+3;} while(0)
#define SEND_GS_PACKET(x) do {events=events*10+4;} while(0)
static void draw_wait_finish(void){events=events*10+5;now+=.0008;}
static void graph_wait_vsync(void){events=6;now+=.0126;}
"""+function(host,'qboolean Host_FilterTime (float time)')+'\n'+function(gs,'static void GS_WaitForPresent(void)')
c+=r"""
static uint64_t hash=1469598103934665603ULL;
static void record(double n){hash=(hash^(uint64_t)(n*1000000))*1099511628211ULL;}
int main(void){
 /* Full production filter equivalence: short inputs, timedemo and fixed simulation. */
 for(int i=0;i<10000;i++){
  float input=(1+i%19)*.0007f;now+=input;
  cls.timedemo=i%37==0;host_framerate.value=i%23==0?.04f:0;
  int ok=Host_FilterTime(input);record(ok);record(realtime);record(oldrealtime);record(host_frametime);
 }
 printf("%llu\n",(unsigned long long)hash);
 #ifdef PS2_PACING_AUDIT
 /* Seed completed end; startup and multi-accepted intervals are invalid. */
 PS2_PacingFinish(.1,.08,.09);assert(!PS2_PacingGet()->valid);
 PS2_PacingAccepted(.101,.0836,.0836);now=.171;
 events=0;uncapped=0;GS_WaitForPresent();assert(events==6);
 PS2_PacingFinish(.1836,.140,.150);
 const ps2_pacing_audit_t *a=PS2_PacingGet();assert(a->valid);
 assert(fabs(a->frame_ms-83.6)<.001 && fabs(a->gap_ms-1)<.001);
 assert(fabs(a->work_ms-70)<.01 && fabs(a->wait_ms-12.6)<.01);
 assert(fabs(a->frame_ms-a->gap_ms-a->work_ms-a->wait_ms)<.0001);
 assert(a->vsync==1 && !a->finish_waits && fabs(a->input_ms-83.6)<.001 && fabs(a->sim_ms-83.6)<.001);
 PS2_PacingAccepted(.1846,.0836,.04);assert(PS2_PacingGet()->frame_ms==a->frame_ms);
 ps2_pacing_current.rejected=7;ps2_pacing_current.filter_input_ms=2.5;
 now=.200;uncapped=1;events=0;csr=0;GS_WaitForPresent();assert(csr==2&&events==12345);
 PS2_PacingFinish(.201,.190,.195);a=PS2_PacingGet();assert(a->valid && a->finish_waits==1 && !a->vsync);
 assert(fabs(a->wait_ms-.8)<.01 && a->rejected==7 && a->filter_input_ms==2.5 && a->sim_ms==40);
 PS2_PacingAccepted(.202,.03,.03);PS2_PacingAccepted(.203,.03,.03);
 now=.210;uncapped=0;GS_WaitForPresent();PS2_PacingFinish(now,.205,.207);assert(!PS2_PacingGet()->valid);
 PS2_PacingAccepted(now+.001,.03,.03);PS2_PacingFinish(now+.020,now+.002,now+.003);assert(!PS2_PacingGet()->valid);
 #else
 now=.171;events=0;uncapped=0;GS_WaitForPresent();assert(events==6);
 now=.200;uncapped=1;events=0;csr=0;GS_WaitForPresent();assert(csr==2&&events==12345);
 #endif
}
"""
out=R/'build/test-pacing-audit';out.mkdir(exist_ok=True);src=out/'test.c';src.write_text(c);results=[]
for mode in ('normal','audit'):
 exe=out/(mode+'.exe');args=['gcc','-std=c99','-O2','-I'+str(R/'source'),str(src),'-lm','-o',str(exe)]
 if mode=='audit':args.append('-DPS2_PACING_AUDIT')
 subprocess.run(args,check=True,env=env);results.append(subprocess.check_output([str(exe)],env=env))
assert results[0]==results[1]
assert vid.index('PS2_PacingFinish(frame_end, update_start, upload_start);')>vid.index('put_image8(vid.width')
assert 'Draw_Fill(0,49,vid.width,33,0)' in vid and 'Draw_String(4,73,line)' in vid
print('PASS: 10000 actual host filtering/simulation decisions unchanged; VSync and FINISH command paths unchanged; frame/work/wait/gap identity, startup/invalid and completed snapshot/reset; overlay fits existing82 rows')
