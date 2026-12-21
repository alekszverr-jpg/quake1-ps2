"""Actual hall gate/snapshot and label decoding, before recovery destroys queues."""
from pathlib import Path
import os,subprocess
from test_viewmodel_full_capture import function
ROOT=Path(__file__).resolve().parents[1]
s=(ROOT/'source/r_main.c').read_text();h=(ROOT/'source/ps2_hall_audit.h').read_text()
c=r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define PS2_START_HALL_AUDIT
'''+h+r'''
ps2_hall_audit_t ps2_hall_audit;
static int key_dest,r_dowarp,r_drawculledpolys,r_worldpolysbacktofront,debug_mode,particle_ready=1;
#define key_game 0
static struct{int value;}r_drawentities={1},r_drawflat;
typedef struct{int unused;} model_t;
typedef struct{model_t *model;}entity_t;
static entity_t cl_entities[2],entity;
static entity_t *cl_visedicts[2];static int cl_numvisedicts;
static struct{int viewentity;}cl;
static int R_ParticlesCanDefer(void){return particle_ready;}
static int PS2_GS_WorldDebugMode(void){return debug_mode;}
typedef struct{int world_frame_ready,world_frame_reason,world_dropped,world_rejected,world_depth_skipped,world_preflight_reason,world_preflight_width,world_preflight_height,world_preflight_lightmaps,world_stage_lightmap_texels;}ps2_gs_texture_stats_t;
static ps2_gs_texture_stats_t stats;
static int first,sub,mask;
static const ps2_gs_texture_stats_t *PS2_GS_GetTextureStats(void){return &stats;}
static int PS2_GS_WorldFailureDetail(void){return first;}
static int PS2_GS_WorldSurfaceFailure(void){return sub;}
static int PS2_GS_WorldFailureMask(void){return mask;}
'''+function(s,'static int R_HallGateBits(void)')+'\n'+function(s,'static void R_HallSnapshot(void)')+r'''
int main(void){
 assert(R_HallGateBits()==0);
 key_dest=1;assert(R_HallGateBits()==1);key_dest=0;
 r_dowarp=1;assert(R_HallGateBits()==2);r_dowarp=0;
 r_drawentities.value=0;assert(R_HallGateBits()==4);r_drawentities.value=1;
 debug_mode=1;assert(R_HallGateBits()==8);debug_mode=0;
 particle_ready=0;assert(R_HallGateBits()==16);particle_ready=1;
 cl_visedicts[0]=&entity;cl_numvisedicts=1;assert(R_HallGateBits()==32);
 cl_visedicts[0]=&cl_entities[0];assert(R_HallGateBits()==0);cl_numvisedicts=0;
 r_drawflat.value=1;r_drawculledpolys=1;r_worldpolysbacktofront=1;
 assert(R_HallGateBits()==(64|128|256));
 r_drawflat.value=r_drawculledpolys=r_worldpolysbacktofront=0;
 stats=(ps2_gs_texture_stats_t){0,3,5,7,9};first=8;sub=1;mask=2;
 stats.world_preflight_reason=4;stats.world_preflight_width=40;stats.world_preflight_height=12;
 stats.world_preflight_lightmaps=7;stats.world_stage_lightmap_texels=999;
 ps2_hall_audit.gate=32;R_HallSnapshot();
#ifdef PS2_HALL_RESOURCE_AUDIT
 assert(ps2_hall_audit.resource==4&&ps2_hall_audit.width==40&&ps2_hall_audit.height==12);
 assert(ps2_hall_audit.lightmaps==7&&ps2_hall_audit.stage_texels==999);
 assert(!strcmp(PS2_HallResourceName(4),"LM-SIZE"));
 for(int n=-1;n<10;n++)assert(PS2_HallResourceName(n));
 assert(!strcmp(PS2_HallResourceName(9),"INVALID"));
#endif
 assert(ps2_hall_audit.sampled&&ps2_hall_audit.gate==32);
 assert(ps2_hall_audit.reason==3&&ps2_hall_audit.first==8&&ps2_hall_audit.surface==1);
 assert(ps2_hall_audit.dropped==5&&ps2_hall_audit.rejected==7&&ps2_hall_audit.depth_skipped==9);
 ps2_hall_audit_t saved=ps2_hall_audit;memset(&stats,0,sizeof(stats));first=11;sub=0;mask=0;
 R_HallSnapshot();assert(!memcmp(&saved,&ps2_hall_audit,sizeof(saved)));
 memset(&ps2_hall_audit,0,sizeof(ps2_hall_audit));stats.world_frame_ready=1;
 R_HallSnapshot();assert(ps2_hall_audit.ready==1&&ps2_hall_audit.reason==0);
 for(int n=-1;n<=12;n++){assert(PS2_HallFirstName(n));assert(PS2_HallSurfaceName(n));}
 assert(!strcmp(PS2_HallFirstName(3),"SKY"));assert(!strcmp(PS2_HallSurfaceName(1),"MESH"));
 puts("PASS: actual gate bits, read-only first snapshot retained across queue clears, reset, native outcome and bounded label decoding");
}
'''
out=ROOT/'build/test-hall-audit';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
cc=Path('C:/msys64/mingw64/bin/gcc.exe');env=os.environ.copy();env['PATH']=str(cc.parent)+os.pathsep+env['PATH'];exe=out/'test.exe'
for defines in ([],['-DPS2_HALL_RESOURCE_AUDIT']):
 subprocess.run([str(cc),'-std=c99','-O2',*defines,str(src),'-o',str(exe)],env=env,check=True)
 subprocess.run([str(exe)],env=env,check=True)

early=s[s.index('r_world_scan_status = 2;',s.index('if (r_world_native_attempt &&')):s.index('goto ps2_world_restart;',s.index('if (r_world_native_attempt &&'))]
assert early.index('R_HallSnapshot()')<early.index('PS2_GS_TextureCacheBeginFrame()')
assert s.index('R_HallSnapshot();',s.index('PS2_GS_WorldFrameFinalize ();'))<s.index('else R_WorldRecoverScan();')
vid=(ROOT/'source/vid_ps2.c').read_text();assert 'Draw_String(4, 81, line)' in vid and 'Draw_String(4, 89, line)' in vid and 'vid.width, 98' in vid
assert 'WORLD_FORCE_PROFILE' in (ROOT/'tools/build.py').read_text()
print('PASS: early/finalize snapshots precede recovery queue resets; audit rows fit 98-pixel overlay')

assert "Draw_String(4, 97, line)" in vid and "vid.width, 106" in vid
print("PASS: resource cause/dimensions/stage counts retained before reset; new row fits 106-pixel overlay")
