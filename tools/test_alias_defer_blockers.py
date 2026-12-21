"""Production blocker classification, gate equivalence and sample accounting."""
import os, subprocess
from pathlib import Path
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
main = (ROOT/'source/r_main.c').read_text()
vid = (ROOT/'source/vid_ps2.c').read_text()
code = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define PS2_FRAME_PROFILE
#define PS2_GS_ALIAS_DEFER_RASTER
#define PS2_GS_ALIAS_DEFER_DETAIL
#include "ps2_frame_profile.h"
typedef struct {int type;} model_t;
typedef struct {model_t *model;} entity_t;
enum {mod_alias,mod_sprite,mod_brush};
static entity_t cl_entities[4], entities[3], *cl_visedicts[3];
static struct {int viewentity;} cl;
static int key_dest,key_game=1,r_dowarp,cl_numvisedicts,particles,mode;
static struct {int value;} r_drawentities;
int r_alias_defer_status,r_alias_defer_blockers;
unsigned ps2_alias_defer_counts[3],ps2_alias_blocker_counts[8];
unsigned ps2_frame_samples,ps2_frame_negative;
double ps2_frame_seconds[FP_BUCKETS];
static double frame_profile_previous;
static int R_HasActiveParticles(void){return particles;}
static int PS2_GS_WorldDebugMode(void){return mode;}
'''
for src,sig in [(main,'static int R_AliasDeferBlockers(void)\n{'),
                (main,'static int R_AliasCanDeferFrame(void)\n{'),
                (vid,'void PS2_FrameProfileReset(void)'),
                (vid,'void PS2_FrameProfileRecord(double now, const double *stages, int eligible)')]:
    code += '\n'+function(src,sig)
code += r'''
int main(void){
 model_t models[3]={{mod_alias},{mod_sprite},{mod_brush}};
 double stages[FP_BUCKETS]={0}, now=1;
 unsigned expected[8]={0};
 PS2_FrameProfileReset();
 for(int t=0;t<4096;t++){
  key_dest=t&1;r_dowarp=(t>>1)&1;r_drawentities.value=(t>>2)&1;
  particles=(t>>3)&1;mode=(t>>4)&1;cl_numvisedicts=3;
  int reasons=particles?1:0;
  if(key_dest!=key_game || r_dowarp || !r_drawentities.value || mode==1) reasons|=4;
  for(int i=0;i<3;i++){
   int choice=(t>>(5+2*i))&3;
   entities[i].model=choice==3?NULL:&models[choice];
   cl_visedicts[i]=(i==2 && (t&2048))?&cl_entities[0]:&entities[i];
   if(cl_visedicts[i]==&cl_entities[0])continue;
   if(choice==3)reasons|=4;else if(choice==1)reasons|=2;
  }
  assert(R_AliasCanDeferFrame()==(reasons==0));
  assert(r_alias_defer_blockers==reasons);
  r_alias_defer_status=reasons?3:1;
  PS2_FrameProfileRecord(now,stages,1);now++;
  if(t>0 && reasons)expected[reasons]++;
 }
 assert(ps2_frame_samples==4095);
 unsigned mixed=0;
 for(int i=0;i<8;i++){assert(ps2_alias_blocker_counts[i]==expected[i]);mixed+=expected[i];}
 assert(mixed==ps2_alias_defer_counts[2] && !ps2_alias_blocker_counts[0]);
 assert(ps2_alias_defer_counts[0]+ps2_alias_defer_counts[1]+mixed==ps2_frame_samples);
 unsigned saved=ps2_frame_samples;
 PS2_FrameProfileRecord(now++,stages,0);
 PS2_FrameProfileRecord(now++,stages,1);
 assert(ps2_frame_samples==saved); /* rejected sampling interval and new warmup */
 r_alias_defer_status=2;r_alias_defer_blockers=0;
 PS2_FrameProfileRecord(now++,stages,1);
 assert(ps2_alias_defer_counts[1]==1 && ps2_alias_blocker_counts[0]==0);
 PS2_FrameProfileReset();
 assert(!ps2_frame_samples && !frame_profile_previous);
 for(int i=0;i<8;i++)assert(!ps2_alias_blocker_counts[i]);
 for(int i=0;i<3;i++)assert(!ps2_alias_defer_counts[i]);
 puts("PASS: 4096 production gate/classification cases, mixed totals, recovery, warmup and reset");
}
'''
out=ROOT/'build/test-alias-defer-blockers'
out.mkdir(exist_ok=True)
(out/'test.c').write_text(code)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2','-I',str(ROOT/'source'),str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env)
subprocess.run([str(out/'test.exe')],check=True,env=env)
