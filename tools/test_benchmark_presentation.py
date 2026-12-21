"""Three-run completion must present results despite stale native ownership."""
import os,subprocess
from pathlib import Path
from test_viewmodel_full_capture import function
ROOT=Path(__file__).resolve().parents[1]
out=ROOT/'build/test-benchmark-presentation';out.mkdir(exist_ok=True)
vid=(ROOT/'source/vid_ps2.c').read_text()
demo=(ROOT/'source/cl_demo.c').read_text()
gs=(ROOT/'source/ps2_gs.c').read_text()
code=r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define PS2_DEMO1_BENCHMARK
#define PS2_DIAGNOSTIC_METRICS
#define PS2_EXPERIMENTAL_GS
#define PS2_GS_WORLD_BATCH
#define PS2_GS_EXCLUSIVE_OWNERSHIP
#define PS2_GS_SPAN_COLOR_OWNERSHIP
#define PS2_GS_VIEWMODEL_SINGLE_COLOR
#define PS2_VIEWMODEL_OVERLAY_WIDTH 4
#define PS2_VIEWMODEL_OVERLAY_HEIGHT 4
#define GAME_DEATHMATCH 1
#define key_game 0
#define key_console 1
#define key_menu 2
#define true 1
#define false 0
typedef int qboolean;typedef unsigned char byte;
typedef struct {int unused;} vrect_t;
static int key_dest=key_game,scr_fullupdate=1,sb_lines=48,r_frame_warped;
static struct {int gametype;} cl;
static unsigned char framebuffer[640*224];
static struct {int width,height,rowbytes;byte *buffer;} vid={640,224,640,framebuffer};
static int entity_overlay_active=1,viewmodel_overlay_active=1;
static byte entity_overlay[640*224],viewmodel_mask[16],viewmodel_pixels[16];
static unsigned palette32[256],viewmodel_rgba[16];
static int viewmodel_capture_x,viewmodel_capture_y;
static int world_colour_ownership_used=1,ready=1,geometry=99;
static int resets,flips,scene_draws,entities,weapons,metrics,results_draws,restarts;
static int metrics_draws;
static double Sys_FloatTime(void){return 0;}
static void VID_DrawMetrics(void){metrics_draws++;}
static void VID_SmoothMetric(float *metric,float value){*metric=value;}
static float metrics_previous_frame_end, rw_time1,rw_time2,db_time1,db_time2,se_time1,se_time2;
static float de_time1,de_time2,dv_time1,dv_time2,dp_time1,dp_time2;
static float ps2_surface_draw_time,ps2_surface_cache_time,ps2_surface_color_time,ps2_surface_z_time;
static float metrics_frame_ms,metrics_ee_ms,metrics_convert_ms,metrics_gs_ms,metrics_world_ms;
static float metrics_bmodel_ms,metrics_scan_ms,metrics_edge_ms,metrics_surface_ms,metrics_surface_cache_ms;
static float metrics_surface_color_ms,metrics_surface_z_ms,metrics_entities_ms,metrics_viewmodel_ms;
static float metrics_particles_ms,metrics_other_ms;
static int ps2_bench_run=1,ps2_bench_frames[3];static float ps2_bench_seconds[3];
static void Cbuf_AddText(const char *s){assert(!strcmp(s,"timedemo demo1\n"));restarts++;}
static void Con_Printf(const char *fmt,...){(void)fmt;}
static int PS2_GS_WorldFrameColourReady(void){return ready;}
'''
code+=function(gs,'int PS2_GS_WorldColourOwnershipPresentable(int direct_scene)')
code+=r'''
static void PS2_GS_TextureCacheBeginFrame(void){resets++;world_colour_ownership_used=0;ready=geometry=0;}
static int PS2_GS_ViewModelGSColourOwner(void){return ready;}
static void gs_set_metrics_overlay(int w,int h,byte *b){metrics=w!=0;}
static void gs_set_entity_overlay(int w,int h,byte *b){entities=w!=0;}
static void gs_set_viewmodel_overlay(int x,int y,int w,int h,unsigned *b){weapons=w!=0;}
static void put_image8(int w,int h,byte *buffer,int hud_top,int hud_source_x,int direct){
 assert(w==640 && h==224 && buffer==framebuffer);
 if(ps2_bench_run==4){assert(hud_top==224 && !direct && !geometry && !entities && !weapons && !metrics);}
 if(key_dest==key_menu){assert(hud_top==224 && !direct && !metrics);}
 if(direct)assert(hud_top==224-sb_lines && metrics);
 if(direct && ready)scene_draws++;
 if(PS2_GS_WorldColourOwnershipPresentable(direct))flips++;
}
static qboolean CL_PS2_DrawBenchmarkResults(void){
 if(ps2_bench_run!=4)return false;
 memset(framebuffer,42,sizeof(framebuffer));results_draws++;return true;
}
'''
code+=function(demo,'static void CL_PS2_BenchmarkResult(int frames, float seconds)')
code+='\n'+function(vid,'void\tVID_Update (vrect_t *rects)')
code+=r'''
int main(void){
 // Native game frame and intermediate runs preserve their normal scene.
 VID_Update(0);assert(flips==1 && scene_draws==1 && !resets);
 CL_PS2_BenchmarkResult(969,36);assert(ps2_bench_run==2 && restarts==1);
 VID_Update(0);assert(flips==2 && scene_draws==2 && !resets);
 CL_PS2_BenchmarkResult(969,37);assert(ps2_bench_run==3 && restarts==2);
 CL_PS2_BenchmarkResult(969,38);assert(ps2_bench_run==4 && key_dest==key_console && restarts==2);
 for(int i=0;i<3;i++)assert(ps2_bench_frames[i]==969 && ps2_bench_seconds[i]==36+i);
 // Regression: disconnected/console frame with stale ownership is held.
 assert(!PS2_GS_WorldColourOwnershipPresentable(0));
 VID_Update(0);assert(flips==3 && resets==1 && results_draws==1 && scene_draws==2);
 VID_Update(0);assert(flips==4 && resets==2 && results_draws==2);
 // Explicit 2D presentation also holds if key_dest were to stay key_game.
 key_dest=key_game;world_colour_ownership_used=ready=1;geometry=99;
 VID_Update(0);assert(flips==5 && resets==3 && scene_draws==2);
 ps2_bench_run=1;key_dest=key_menu;
 VID_Update(0);assert(flips==6 && scene_draws==2 && metrics_draws==2);
 puts("PASS: actual three-run completion and VID_Update present repeatable 2D results after stale native ownership; game/intermediate scene preserved");
}
'''
(out/'presentation.c').write_text(code)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2',str(out/'presentation.c'),'-o',str(out/'presentation.exe')],check=True,env=env)
subprocess.run([str(out/'presentation.exe')],check=True,env=env)
