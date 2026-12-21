"""Check production exclusive entity timers and A221E result layout."""
from pathlib import Path
import os
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
main = (ROOT/'source/r_main.c').read_text()
demo = (ROOT/'source/cl_demo.c').read_text()
prefix = r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static double clock_now;
static double Sys_FloatTime(void) {return clock_now;}
static struct {int timedemo,td_startframe;} cls;
static int host_framecount;
'''+(ROOT/'source/ps2_ent_profile.h').read_text()+r'''
double ps2_ent_seconds[ENT_BUCKETS];unsigned ps2_ent_samples;
static int ent_bucket=-1;static double ent_stamp;
typedef int qboolean;
#define true 1
#define false 0
static int ps2_bench_run=4,ps2_bench_frames[3]={969,969,969};
static float ps2_bench_seconds[3]={42.36f,42.36f,42.37f};
static double bench_ent_seconds[ENT_BUCKETS];static unsigned bench_ent_samples;
static struct {int width,height;} vid={640,224};
static int drawn,dx[32],dy[32],dw[32];static char texts[32][80];
static void Draw_Fill(int x,int y,int w,int h,int c) {
 (void)x;(void)y;(void)c;assert(w==640 && h==224);
}
static void Draw_String(int x,int y,char *s) {
 int i,w=(int)strlen(s)*8;assert(drawn<32);
 assert(x>=0 && y>=0 && x+w<=640 && y+8<=224);
 for(i=0;i<drawn;i++) assert(x+w<=dx[i] || dx[i]+dw[i]<=x || y+8<=dy[i] || dy[i]+8<=y);
 dx[drawn]=x;dy[drawn]=y;dw[drawn]=w;
 snprintf(texts[drawn++],80,"%s",s);
}
'''
parts = [prefix]
for sig in ['void PS2_EntReset(void)','int PS2_EntEnter(int bucket)',
            'void PS2_EntLeave(int previous)','void PS2_EntStart(void)',
            'void PS2_EntStop(void)']:
    parts.append(function(main,sig))
parts.append(function(demo,'qboolean CL_PS2_DrawBenchmarkResults(void)'))
parts.append(r'''
int main(void) {
 int i,pa,pv,pt,pr,pc;double sum=0;
 PS2_EntReset();clock_now=100;cls.td_startframe=5;host_framecount=7;
 PS2_EntStart();assert(ent_bucket==-1 && ps2_ent_samples==0);
 assert(PS2_EntEnter(ENT_ALIAS)==-1);
 cls.timedemo=1;host_framecount=6;PS2_EntStart();assert(ent_bucket==-1);
 host_framecount=7;PS2_EntStart();assert(ps2_ent_samples==1);
 clock_now=101;PS2_EntEnter(ENT_MASK);
 clock_now=103;PS2_EntEnter(ENT_OTHER);
 clock_now=106;pa=PS2_EntEnter(ENT_ALIAS);
 clock_now=110;pv=PS2_EntEnter(ENT_VERTEX);
 clock_now=115;PS2_EntEnter(ENT_TRIANGLES);
 clock_now=121;pr=PS2_EntEnter(ENT_RASTER);
 clock_now=128;pc=PS2_EntEnter(ENT_CAPTURE);
 clock_now=136;PS2_EntLeave(pc);
 clock_now=145;PS2_EntLeave(pr);
 clock_now=155;PS2_EntLeave(pv);
 clock_now=166;PS2_EntLeave(pa);
 clock_now=178;PS2_EntEnter(ENT_MASK);
 clock_now=191;PS2_EntStop();assert(ent_bucket==-1);
 assert(ps2_ent_seconds[ENT_OTHER]==16 && ps2_ent_seconds[ENT_ALIAS]==15);
 assert(ps2_ent_seconds[ENT_VERTEX]==5 && ps2_ent_seconds[ENT_TRIANGLES]==16);
 assert(ps2_ent_seconds[ENT_RASTER]==16 && ps2_ent_seconds[ENT_CAPTURE]==8);
 assert(ps2_ent_seconds[ENT_MASK]==15);
 for(i=0;i<ENT_BUCKETS;i++) sum+=ps2_ent_seconds[i];assert(sum==91);
 clock_now=200;PS2_EntLeave(ENT_ALIAS);assert(ent_bucket==-1);
 bench_ent_samples=2901;
 for(i=0;i<ENT_BUCKETS;i++) bench_ent_seconds[i]=ps2_ent_seconds[i]*2.901;
 assert(CL_PS2_DrawBenchmarkResults() && drawn==16);
 assert(strstr(texts[1],"A221E") && strstr(texts[15],"Entities TOTAL: 91.000"));
 /* Zero samples stays finite and the complete layout still fits. */
 bench_ent_samples=0;drawn=0;assert(CL_PS2_DrawBenchmarkResults());
 assert(strstr(texts[15],"Entities TOTAL: 0.000"));
 PS2_EntReset();assert(ps2_ent_samples==0 && ent_bucket==-1);
 for(i=0;i<ENT_BUCKETS;i++) assert(ps2_ent_seconds[i]==0);
 puts("PASS: nested exclusive timers, inactive/warmup exclusion, reset, total sum, zero samples and 224-line A221E layout");
}
''')
out = ROOT/'build/test-entity-work-profile'
out.mkdir(exist_ok=True)
(out/'test.c').write_text('\n'.join(parts))
env = os.environ.copy()
env['PATH'] = 'C:/msys64/mingw64/bin;' + env['PATH']
flags = ['-DPS2_ENT_PROFILE','-DPS2_ENT_PROFILE_DETAIL','-DPS2_ENTITY_WORK_PROFILE']
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-O2',*flags,str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env)
subprocess.run([str(out/'test.exe')],check=True,env=env)
