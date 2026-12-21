"""Check production exclusive nesting, frame snapshots, bounded stack and real wrapper returns."""
from pathlib import Path
import os,subprocess
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1];s=(R/'source/ps2_gs.c').read_text()
c=r'''
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#define PS2_WORLD_STAGE_AUDIT
#define PS2_WORLD_AUDIT_IMPLEMENTATION
static float clock_seconds;
float Sys_FloatTime(void){return clock_seconds;}
#include "ps2_world_audit.h"
static double expected[WA_BUCKETS];static unsigned counts[WA_BUCKETS];
static unsigned rng=12345;
static unsigned random_value(void){rng=rng*1664525u+1013904223u;return rng;}
static void advance(int bucket,int ticks){clock_seconds+=ticks*.001f;expected[bucket]+=ticks;}
static void node(int depth){
 int bucket=random_value()%WA_BUCKETS;
 PS2_WABegin(bucket);counts[bucket]++;
 advance(bucket,1+random_value()%4);
 if(depth>0){node(depth-1);node(depth-1);}
 advance(bucket,1+random_value()%4);PS2_WAEnd();
}
static int raw_calls,raw_result;
static int PS2_GS_WorldResourcePreflight_wa_raw(void){raw_calls++;clock_seconds+=.005f;return raw_result;}
'''
a=s.index('#undef PS2_GS_WorldResourcePreflight');c+=function(s[a:],'static int PS2_GS_WorldResourcePreflight(')
c+=r'''
int main(void){
 for(int trial=0;trial<100;trial++){
  memset(expected,0,sizeof(expected));memset(counts,0,sizeof(counts));
  clock_seconds=0;node(4);clock_seconds+=10; /* unmeasured gaps excluded */
  PS2_WAFinishFrame();const ps2_world_audit_t *p=PS2_WAGet();assert(p->errors==0);
  for(int k=0;k<WA_BUCKETS;k++){assert(p->calls[k]==counts[k]);assert(fabs(p->ms[k]-expected[k])<.01);}
  ps2_world_audit_t saved=*p;PS2_WABegin(WA_CAPTURE);clock_seconds+=.001f;PS2_WAEnd();assert(!memcmp(&saved,p,sizeof(saved)));
  PS2_WAFinishFrame();assert(PS2_WAGet()->calls[WA_CAPTURE]==1);
 }
 PS2_WAFinishFrame();for(int result=0;result<=1;result++){raw_result=result;assert(PS2_GS_WorldResourcePreflight()==result);}
 PS2_WAFinishFrame();assert(raw_calls==2&&PS2_WAGet()->calls[WA_PREFLIGHT]==2&&fabs(PS2_WAGet()->ms[WA_PREFLIGHT]-10)<.02&&PS2_WAGet()->errors==0);
 /* Nested same bucket still has one exclusive elapsed total. */
 clock_seconds=0;PS2_WABegin(WA_UPLOAD);clock_seconds=.001f;PS2_WABegin(WA_UPLOAD);clock_seconds=.003f;PS2_WAEnd();clock_seconds=.005f;PS2_WAEnd();PS2_WAFinishFrame();assert(fabs(PS2_WAGet()->ms[WA_UPLOAD]-5)<.001&&PS2_WAGet()->calls[WA_UPLOAD]==2);
 PS2_WAEnd();PS2_WAFinishFrame();assert(PS2_WAGet()->errors==1);
 for(int i=0;i<18;i++)PS2_WABegin(WA_CLIP);for(int i=0;i<18;i++)PS2_WAEnd();PS2_WAFinishFrame();assert(PS2_WAGet()->errors==2&&PS2_WAGet()->calls[WA_CLIP]==16);
 PS2_WABegin(WA_CLIP);PS2_WAFinishFrame();assert(PS2_WAGet()->errors==1);PS2_WAFinishFrame();assert(PS2_WAGet()->errors==0);
 puts("PASS: production exclusive profiler over 100 nested trees, same-bucket recursion, omitted gaps, completed snapshot/reset, underflow/overflow/unfinished frame, real preflight wrapper success/failure returns");
}
'''
out=R/'build/test-world-stage-audit';out.mkdir(parents=True,exist_ok=True);(out/'test.c').write_text(c)
cc=Path('C:/msys64/mingw64/bin/gcc.exe');env=os.environ.copy();env['PATH']=str(cc.parent)+os.pathsep+env['PATH']
subprocess.run([str(cc),'-O2','-std=c99','-I'+str(R/'source'),str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env);subprocess.run([str(out/'test.exe')],check=True,env=env)
v=(R/'source/vid_ps2.c').read_text();u=v[v.index('void\tVID_Update'):]
assert u.index('put_image8(')<u.index('PS2_WAFinishFrame();')
for source,name in [('source/d_edge.c','D_PS2_CaptureWorldFace'),('source/r_bsp.c','R_RenderWorld'),('source/r_main.c','R_MarkLeaves')]:
 text=(R/source).read_text();assert '#define '+name+' '+name+'_wa_raw' in text and '#undef '+name in text
assert 'PS2_WAFinishFrame' not in function(s,'void PS2_GS_TextureCacheBeginFrame(')
print('PASS: one snapshot after completed presenter, includes recovery work rather than resetting at cache segments; real capture/BSP/PVS wrapper routing')
