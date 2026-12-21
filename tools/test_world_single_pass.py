"""A241S actual edge driver and complete alias gate, including newly found blockers."""
import os, subprocess
from pathlib import Path
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1];out=R/'build/test-world-single-pass';out.mkdir(exist_ok=True)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
main=(R/'source/r_main.c').read_text()
code=r"""
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define PS2_WORLD_SCAN_BYPASS
#define PS2_NATIVE_BRUSH_POLYGONS
#define PS2_GS_PARTICLE_DEFER_RASTER
#define PS2_GS_SPRITE_DEFER_RASTER
#define NUMSTACKEDGES 2
#define NUMSTACKSURFACES 2
#define CACHE_SIZE 8
#define R_COLLECT_DETAILED_TIMINGS() 0
#define false 0
#define key_game 0
#define mod_sprite 2
typedef struct {int unused;} edge_t;
typedef struct {int unused;} surf_t;
typedef struct {int type;} model_t;
typedef struct {model_t *model;} entity_t;
static entity_t cl_entities[2],found_entity;static entity_t *cl_visedicts[2];
static struct {int viewentity;} cl={0};
static int cl_numvisedicts,key_dest,r_dowarp,r_drawculledpolys,r_worldpolysbacktofront;
static struct {float value;} r_drawentities={1},r_drawflat={0},r_dspeeds={0};
static edge_t *auxedges,*r_edges;static surf_t *surfaces,*surf_max;
static int r_surfsonstack,r_cnumsurfs,r_drawpolys;
static int r_world_native_attempt,r_world_scan_recovery,r_world_scan_status,r_world_inventory_only;
static float ps2_surface_draw_time,ps2_surface_cache_time,ps2_surface_color_time,ps2_surface_z_time;
static float rw_time1,rw_time2,db_time1,db_time2,se_time1,se_time2;
static int particles_ok=1,debug_mode,null_model;
static int world_calls,inventory_calls,native_calls,software_calls,brush_native,scans,cache_begins,ownership,forced,lazy,depth_off,queued;
static model_t model={1};
static int R_ParticlesCanDefer(void){return particles_ok;}
static int PS2_GS_WorldDebugMode(void){return debug_mode;}
static void R_SurfacePatch(void){}
static void R_BeginEdgeFrame(void){}
static double Sys_FloatTime(void){return 0;}
static void PS2_GS_TextureCacheBeginFrame(void){cache_begins++;queued=0;}
static void PS2_GS_WorldColourOwnershipUsed(void){ownership++;}
static void PS2_GS_WorldFrameForceSoftware(void){forced++;}
static void D_PS2_LazyBegin(void){lazy++;}
static void D_PS2_DepthBegin(int enabled){assert(!enabled);depth_off++;}
static void R_RenderWorld(void){
 world_calls++;
 cl_numvisedicts=1;found_entity.model=null_model?0:&model;cl_visedicts[0]=&found_entity;
 if(r_world_inventory_only){inventory_calls++;return;}
 if(r_world_native_attempt){native_calls++;queued++;}else{software_calls++;assert(!queued);}
}
static void D_TurnZOn(void){assert(!r_world_native_attempt || cl_visedicts[0]->model);}
static void R_DrawBEntitiesOnList(void){
 assert(cl_numvisedicts==1);assert(!r_world_inventory_only);
 if(r_world_native_attempt){assert(cl_visedicts[0]->model);brush_native++;}
}
static void R_ScanEdges(void){assert(!r_world_native_attempt);scans++;}
static void VID_UnlockBuffer(void){}static void VID_LockBuffer(void){}static void S_ExtraUpdate(void){}
"""+function(main[main.index('static int R_AliasCanDeferFrame(void)\n{'):],'static int R_AliasCanDeferFrame(void)')+'\n'+function(main,'void R_EdgeDrawing (void)')
code+=r"""
static void reset(void){
 world_calls=inventory_calls=native_calls=software_calls=brush_native=scans=cache_begins=ownership=forced=lazy=depth_off=queued=0;
 cl_numvisedicts=0;null_model=debug_mode=r_world_scan_recovery=r_world_inventory_only=0;
 particles_ok=1;r_drawentities.value=1;r_world_scan_status=0;
}
int main(void){
 reset();R_EdgeDrawing();
 #ifdef PS2_WORLD_SINGLE_PASS
 assert(world_calls==1 && inventory_calls==0);
 #else
 assert(world_calls==2 && inventory_calls==1);
 #endif
 assert(native_calls==1 && !software_calls && brush_native==1 && !scans && !forced && !depth_off);
 // A newly discovered unsupported entity was absent from the initial visible list.
 reset();null_model=1;R_EdgeDrawing();
 assert(world_calls==2 && software_calls==1 && !brush_native && scans==1 && r_world_scan_status==2);
 #ifdef PS2_WORLD_SINGLE_PASS
 assert(native_calls==1 && inventory_calls==0 && forced==1 && lazy==1 && depth_off==1 && cache_begins==2 && !queued);
 #else
 assert(native_calls==0 && inventory_calls==1);
 #endif
 // Existing blockers skip native capture before beginning the world walk.
 reset();particles_ok=0;R_EdgeDrawing();assert(world_calls==1 && software_calls==1 && !native_calls && scans==1);
 reset();debug_mode=1;R_EdgeDrawing();assert(world_calls==1 && !native_calls && scans==1);
 reset();r_drawentities.value=0;R_EdgeDrawing();assert(world_calls==1 && !native_calls && scans==1);
 // Late recovery remains a single Software world pass, without inventory/capture.
 reset();r_world_scan_recovery=1;R_EdgeDrawing();assert(world_calls==1 && !native_calls && !inventory_calls && scans==1);
 puts("PASS: actual edge driver/full visible-entity gate; single accepted world walk, newly found blocker recovery before consumers, initial blockers and late Software recovery");
}
"""
(out/'driver.c').write_text(code)
for enabled in [False,True]:
 args=['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2',str(out/'driver.c'),'-o',str(out/'driver.exe')]
 if enabled:args.append('-DPS2_WORLD_SINGLE_PASS')
 subprocess.run(args,check=True,env=env);subprocess.run([str(out/'driver.exe')],check=True,env=env)
subprocess.run(['python',str(R/'tools/test_native_world_vertex_limit.py')],check=True,env=env)
profile=(R/'build/test-native-world-limit/profile.c').read_text().replace('#define PS2_NATIVE_WORLD_VERTEX_LIMIT','#define PS2_NATIVE_WORLD_VERTEX_LIMIT\n#define PS2_WORLD_SINGLE_PASS').replace('assert(strstr(s,"A240V"))','assert(strstr(s,"A241S"))')
(out/'profile.c').write_text(profile)
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2','-I',str(R/'source'),str(out/'profile.c'),'-o',str(out/'profile.exe')],check=True,env=env)
subprocess.run([str(out/'profile.exe')],check=True,env=env)
render=function(main,'void R_RenderView_ (void)');assert render.count('R_DrawParticles ();')==1
assert '#if defined(PS2_NATIVE_BRUSH_POLYGONS) && !defined(PS2_WORLD_SINGLE_PASS)' in function(main,'void R_EdgeDrawing (void)')
print('PASS: A241S actual result-screen title/bounds; particle simulation remains single')
