"""Execute production transfer timing; ensure exclusive buckets and frame gating."""
from pathlib import Path
import os,subprocess
from test_viewmodel_full_capture import function
ROOT=Path(__file__).resolve().parents[1]
gs=(ROOT/'source/ps2_gs.c').read_text()
header=(ROOT/'source/ps2_gs_profile.h').read_text()
funcs='\n'.join(function(gs,s) for s in ['void PS2_GPBegin(void)','void PS2_GPStage(int bucket)','void PS2_GPEnd(void)','static double PS2_GPTransferBegin(void)','static void PS2_GPTransferEnd(double started)'])
c=r'''
#include <assert.h>
#include <string.h>
#include <stdio.h>
#define PS2_GS_PROFILE
'''+header+r'''
double ps2_gp_current[GP_BUCKETS],ps2_gp_seconds[GP_BUCKETS];
unsigned ps2_gp_flags[GP_COUNTS],ps2_gp_counts[GP_COUNTS];
static double clock_now,gp_start,gp_mark;static int gp_bucket,gp_active;
float Sys_FloatTime(void){return clock_now;}
'''+funcs+r'''
int main(void){
 double started,sum;
 clock_now=10;started=PS2_GPTransferBegin();assert(started==-1);
 PS2_GPTransferEnd(started);assert(ps2_gp_current[GP_UPLOAD]==0);
 PS2_GPBegin();
 clock_now=11;PS2_GPStage(GP_WORLD);
 clock_now=12;started=PS2_GPTransferBegin();
 clock_now=15;PS2_GPTransferEnd(started);
 clock_now=16;PS2_GPStage(GP_ENTITIES);
 assert(ps2_gp_current[GP_WORLD]==2&&ps2_gp_current[GP_UPLOAD]==3);
 clock_now=17;started=PS2_GPTransferBegin();clock_now=18;PS2_GPTransferEnd(started);
 clock_now=19;PS2_GPStage(GP_VSYNC);
 clock_now=21;PS2_GPEnd();
 assert(ps2_gp_current[GP_ENTITIES]==2&&ps2_gp_current[GP_VSYNC]==2);
 assert(ps2_gp_current[GP_UPLOAD]==4&&ps2_gp_current[GP_TOTAL]==11);
 sum=0;for(int i=0;i<GP_TOTAL;i++)sum+=ps2_gp_current[i];assert(sum==11);
 clock_now=22;started=PS2_GPTransferBegin();clock_now=23;PS2_GPTransferEnd(started);
 assert(ps2_gp_current[GP_UPLOAD]==4); /* outside-frame uploads excluded */
 PS2_GPBegin();assert(ps2_gp_current[GP_UPLOAD]==0);
 puts("PASS: transfers separated from parent stages; sum equals total; frame gating/reset");
}
'''
out=ROOT/'build/test-gs-transfer-profile';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
cc=Path('C:/msys64/mingw64/bin/gcc.exe');env=os.environ.copy();env['PATH']=str(cc.parent)+os.pathsep+env['PATH'];exe=out/'test.exe'
subprocess.run([str(cc),'-std=c99','-O2',str(src),'-o',str(exe)],env=env,check=True)
subprocess.run([str(exe)],env=env,check=True)
