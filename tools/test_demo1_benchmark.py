"""Host test of the actual benchmark completion and launch functions."""
import argparse
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
HARNESS = r'''
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#define PS2_DEMO1_BENCHMARK
#define true 1
#define false 0
enum { key_game, key_console };
static int key_dest, queued, cmd_source, src_command, host_framecount=100;
static int open_ok=1;
static char output[8192];
static struct {int demonum,demoplayback,timedemo,td_startframe,td_lastframe;} cls;
static void Con_Printf(const char *fmt,...) {
 va_list ap; va_start(ap,fmt); vsnprintf(output+strlen(output),sizeof(output)-strlen(output),fmt,ap); va_end(ap);
}
static void Cbuf_AddText(const char *s) {assert(!strcmp(s,"timedemo demo1\n"));queued++;}
static int Cmd_Argc(void) {return 2;}
static void CL_PlayDemo_f(void) {cls.demoplayback=open_ok;}
static int ps2_bench_run,ps2_bench_frames[3];
static float ps2_bench_seconds[3];
#ifdef PS2_FRAME_PROFILE
/* FRAME HEADER */
#ifdef PS2_OTHER_PROFILE
double ps2_other_seconds[OP_BUCKETS], bench_other_seconds[OP_BUCKETS];
double ps2_screen_start, ps2_view_start, ps2_view_end, ps2_video_start;
#ifdef PS2_RENDER_REST_PROFILE
double ps2_render_rest_current[RP_BUCKETS], ps2_render_rest_seconds[RP_BUCKETS];
double bench_render_rest_seconds[RP_BUCKETS];
#endif
#endif
#ifdef PS2_LAZY_PROFILE
/* LAZY HEADER */
double ps2_lp_time[3], ps2_lp_sum[LP_BUCKETS], bench_lp[LP_BUCKETS];
unsigned ps2_lp_count[LP_BUCKETS];
#endif
#ifdef PS2_COLOR_PROFILE
double ps2_color_parts[CP_BUCKETS];
static float colour_clock,ps2_surface_color_time;
float Sys_FloatTime(void) {return colour_clock;}
/* COLOUR MACRO */
#endif
#ifdef PS2_SCAN_PROFILE
double ps2_scan_current[SP_BUCKETS],ps2_scan_seconds[SP_BUCKETS];
static double bench_scan_seconds[SP_BUCKETS];
/* SCAN FUNCTIONS */
#endif
#ifdef PS2_CACHE_PROFILE
unsigned ps2_cp_current[SCP_BUCKETS];
double ps2_cp_generate_current,ps2_cp_sum[SCP_BUCKETS],ps2_cp_generate_sum;
static double bench_cp_counts[SCP_BUCKETS],bench_cp_generate_seconds;
/* CACHE FUNCTIONS */
#endif
/* GS HEADER */
#ifdef PS2_GS_PROFILE
double ps2_gp_current[GP_BUCKETS],ps2_gp_seconds[GP_BUCKETS];
unsigned ps2_gp_flags[GP_COUNTS],ps2_gp_counts[GP_COUNTS];
static double bench_gp_seconds[GP_BUCKETS];
static unsigned bench_gp_counts[GP_COUNTS];
static double gp_start,gp_mark;
static int gp_bucket, gp_active;
static float gp_clock;
float Sys_FloatTime(void) {return gp_clock;}
/* GS FUNCTIONS */
#endif
double ps2_frame_seconds[FP_BUCKETS];
unsigned ps2_frame_samples,ps2_frame_negative;
static double frame_profile_previous;
static double bench_frame_seconds[FP_BUCKETS];
static unsigned bench_frame_samples,bench_frame_negative;
/* FRAME FUNCTIONS */
#endif
#ifdef PS2_ENT_PROFILE
/* PROFILE HEADER */
double ps2_ent_seconds[ENT_BUCKETS];
unsigned ps2_ent_samples;
static int ent_bucket=-1;
static double ent_stamp,clock_now;
static double Sys_FloatTime(void) {return clock_now;}
static double bench_ent_seconds[ENT_BUCKETS];
static unsigned bench_ent_samples;
/* PROFILE FUNCTIONS */
#endif
typedef int qboolean;
static struct {int width,height;} vid={640,224};
static int drawn,cleared,draw_x[32],draw_y[32],draw_w[32];
static char draw_text[32][80];
static void Draw_Fill(int x,int y,int w,int h,int color) {
 assert(x==0 && y==0 && w==640 && h==224 && color==0);cleared++;
}
static void Draw_String(int x,int y,char *s) {
 int i,w=(int)strlen(s)*8;
 assert(x>=0 && y>=0 && x+(int)strlen(s)*8<=vid.width && y+8<=vid.height);
 for(i=0;i<drawn;i++) assert(x+w<=draw_x[i] || draw_x[i]+draw_w[i]<=x || y+8<=draw_y[i] || draw_y[i]+8<=y);
 draw_x[drawn]=x;draw_y[drawn]=y;draw_w[drawn]=w;
 snprintf(draw_text[drawn],sizeof(draw_text[drawn]),"%s",s);
 drawn++;
}
/* DRAW */
/* RESULT */
/* START */
int main(void) {
 int i;
#ifdef PS2_COLOR_PROFILE
 for(i=0;i<CP_BUCKETS;i++) {PS2_TIME_COLOR(i, colour_clock += i+1);}
 assert(ps2_surface_color_time==10);
 PS2_ScanProfileSet(28,24,3,10,2);
 assert(ps2_scan_current[SP_ORDINARY]==1 && ps2_scan_current[SP_WATER]==2);
 assert(ps2_scan_current[SP_SKY]==3 && ps2_scan_current[SP_BACKGROUND]==4);
#endif
#ifdef PS2_SCAN_PROFILE
 { double stages[FP_OTHER]={0};
 PS2_FrameProfileReset();PS2_ScanProfileSet(28,24,3,14,2);
 assert(ps2_scan_current[SP_SURFACE_REST]==5 && ps2_scan_current[SP_SCAN_REST]==4);
 PS2_FrameProfileRecord(10,stages,1);assert(ps2_scan_seconds[SP_TOTAL]==0);
 PS2_FrameProfileRecord(11,stages,1);assert(ps2_scan_seconds[SP_TOTAL]==28);
 PS2_FrameProfileRecord(12,stages,0);assert(ps2_scan_seconds[SP_TOTAL]==28);
 PS2_FrameProfileReset();assert(ps2_scan_seconds[SP_TOTAL]==0);
 PS2_ScanProfileSet(2,3,1,2,1);assert(ps2_scan_current[SP_SURFACE_REST]==-1 && ps2_scan_current[SP_SCAN_REST]==-1);
 }
#endif
#ifdef PS2_GS_PROFILE
 gp_clock=10;PS2_GPBegin();
 gp_clock=11;PS2_GPStage(GP_WORLD);
 gp_clock=13;PS2_GPStage(GP_WATER_TILE);
 gp_clock=14;PS2_GPStage(GP_WATER_UPLOAD);
 gp_clock=16;PS2_GPStage(GP_WATER_DRAW);
 gp_clock=19;PS2_GPStage(GP_VSYNC);
 gp_clock=23;PS2_GPEnd();
 assert(ps2_gp_current[GP_BASE]==1 && ps2_gp_current[GP_WORLD]==2);
 assert(ps2_gp_current[GP_WATER_TILE]==1 && ps2_gp_current[GP_WATER_UPLOAD]==2);
 assert(ps2_gp_current[GP_WATER_DRAW]==3 && ps2_gp_current[GP_VSYNC]==4);
 assert(ps2_gp_current[GP_TOTAL]==13);
 ps2_gp_flags[GP_DIRECT]=1;ps2_gp_flags[GP_WATER]=1;
 { double stages[FP_OTHER]={0};
 PS2_FrameProfileReset();PS2_FrameProfileRecord(10,stages,1);
 assert(ps2_gp_counts[GP_WATER]==0);
 PS2_FrameProfileRecord(11,stages,1);
 assert(ps2_gp_counts[GP_WATER]==1 && ps2_gp_seconds[GP_TOTAL]==13);
 PS2_GPBegin();assert(ps2_gp_flags[GP_WATER]==0 && ps2_gp_current[GP_TOTAL]==0);
 PS2_FrameProfileReset();assert(ps2_gp_seconds[GP_TOTAL]==0 && ps2_gp_counts[GP_WATER]==0);
 }
#endif
#ifdef PS2_LAZY_PROFILE
 { double stages[FP_OTHER]={0};
 PS2_FrameProfileReset(); ps2_lp_time[LP_QUEUE]=.25; ps2_lp_count[LP_PIXELS]=1234;
#ifdef PS2_LAZY_REJECT_PROFILE
 ps2_lp_count[LP_NARROW]=17;
#endif
 PS2_FrameProfileRecord(10,stages,1); assert(ps2_lp_sum[LP_PIXELS]==0);
 PS2_FrameProfileRecord(11,stages,1); assert(ps2_lp_sum[LP_PIXELS]==1234);
 PS2_FrameProfileRecord(12,stages,0); assert(ps2_lp_sum[LP_PIXELS]==1234);
 PS2_FrameProfileReset(); assert(ps2_lp_sum[LP_PIXELS]==0);
 }
#endif
 CL_TimeDemo_f();
 assert(!CL_PS2_DrawBenchmarkResults() && drawn==0 && cleared==0);
 assert(cls.timedemo && cls.demonum==-1 && key_dest==key_game);
#ifdef PS2_FRAME_PROFILE
 {
 double stages[FP_OTHER]={1,2,3,4,5,6,7,8};
 PS2_FrameProfileRecord(100,stages,1);assert(ps2_frame_samples==0);
 #ifdef PS2_CACHE_PROFILE
 ps2_cp_current[SCP_CALLS]=3;ps2_cp_current[SCP_HITS]=2;
 ps2_cp_generate_current=.005;
 #endif
 #ifdef PS2_OTHER_PROFILE
 ps2_screen_start=102;ps2_view_start=105;ps2_view_end=128;ps2_video_start=132;
 #ifdef PS2_RENDER_REST_PROFILE
 ps2_render_rest_current[RP_FINALIZE]=1.25;
 #endif
 #endif
 PS2_FrameProfileRecord(150,stages,1);
 #ifdef PS2_OTHER_PROFILE
 assert(ps2_other_seconds[OP_HOST]==2 && ps2_other_seconds[OP_SCREEN]==3);
 assert(ps2_other_seconds[OP_RENDER]==2 && ps2_other_seconds[OP_HUD]==4);
 #endif
 PS2_FrameProfileRecord(200,stages,0);
 PS2_FrameProfileRecord(250,stages,1);assert(ps2_frame_samples==1);
 #ifdef PS2_OTHER_PROFILE
 ps2_screen_start=252;ps2_view_start=255;ps2_view_end=278;ps2_video_start=282;
 #endif
 PS2_FrameProfileRecord(300,stages,1);
 assert(ps2_frame_samples==2 && ps2_frame_seconds[FP_TOTAL]==100);
 assert(ps2_frame_seconds[FP_OTHER]==28 && ps2_frame_negative==0);
 #ifdef PS2_OTHER_PROFILE
 assert(ps2_other_seconds[OP_HOST]==4 && ps2_other_seconds[OP_SCREEN]==6);
 assert(ps2_other_seconds[OP_RENDER]==4 && ps2_other_seconds[OP_HUD]==8);
 #ifdef PS2_RENDER_REST_PROFILE
 assert(ps2_render_rest_seconds[RP_FINALIZE]==2.5);
 #endif
 #endif
 #ifdef PS2_CACHE_PROFILE
 assert(ps2_cp_sum[SCP_CALLS]==6 && ps2_cp_sum[SCP_HITS]==4);
 assert(ps2_cp_generate_sum==.010);
 #endif
 }
#endif
#ifdef PS2_ENT_PROFILE
 {
 int alias_parent,raster_parent,capture_parent;
 PS2_EntStart();assert(ps2_ent_samples==0); /* first frame excluded */
 host_framecount=103; PS2_EntStart(); assert(ps2_ent_samples==1);
 clock_now=1;alias_parent=PS2_EntEnter(ENT_ALIAS);
 clock_now=3;raster_parent=PS2_EntEnter(ENT_RASTER);
 clock_now=7;capture_parent=PS2_EntEnter(ENT_CAPTURE);
 clock_now=8;PS2_EntLeave(capture_parent);
 clock_now=10;PS2_EntLeave(raster_parent);
 clock_now=11;PS2_EntLeave(alias_parent);
 clock_now=12;PS2_EntStop();
 assert(ps2_ent_seconds[ENT_OTHER]==2 && ps2_ent_seconds[ENT_ALIAS]==3);
 assert(ps2_ent_seconds[ENT_RASTER]==6 && ps2_ent_seconds[ENT_CAPTURE]==1);
 assert(ent_bucket==-1 && PS2_EntEnter(ENT_RASTER)==-1);
 }
#endif
 CL_PS2_BenchmarkResult(9999,1); /* deliberately different warmup */
 assert(queued==1 && ps2_bench_frames[0]==0);
 for(i=0;i<3;i++) CL_PS2_BenchmarkResult(100,10);
 assert(queued==3 && ps2_bench_run==4 && key_dest==key_console);
 assert(strstr(output,"Combined: 10.00 fps"));
#ifdef PS2_FRAME_PROFILE
 assert(bench_frame_samples==6 && bench_frame_seconds[FP_TOTAL]==300);
#ifdef PS2_LAZY_PROFILE
 assert(bench_lp[LP_PIXELS]==7404 && bench_lp[LP_QUEUE]==1.5);
#ifdef PS2_LAZY_REJECT_PROFILE
 assert(bench_lp[LP_NARROW]==102);
#endif
#endif
#ifdef PS2_CACHE_PROFILE
 assert(bench_cp_counts[SCP_CALLS]==18 && bench_cp_counts[SCP_HITS]==12);
 assert(bench_cp_generate_seconds>.029 && bench_cp_generate_seconds<.031);
#endif
 assert(CL_PS2_DrawBenchmarkResults() && cleared==1);
#ifdef PS2_CACHE_PROFILE
 assert(strstr(draw_text[0],"DEMO1 BENCH COMPLETE"));
 #ifdef PS2_SURFACE_CACHE_UNROLL4
 assert(strstr(draw_text[1],"A185U / CACHE DETAIL"));
 assert(strstr(draw_text[2],"No VSync"));
 #elif defined(PS2_SURFACE_CACHE_LOCAL_DRAW)
 assert(strstr(draw_text[1],"A184L / CACHE DETAIL"));
 assert(strstr(draw_text[2],"No VSync"));
 #elif defined(PS2_BENCHMARK_NO_VSYNC)
 assert(strstr(draw_text[1],"A183U / CACHE DETAIL"));
 assert(strstr(draw_text[2],"No VSync"));
 #else
 assert(strstr(draw_text[1],"A182C / CACHE DETAIL"));
 #endif
 assert(strstr(draw_text[8],"Cache calls"));
 assert(strstr(draw_text[16],"Cache TOTAL ms"));
 assert(strstr(draw_text[17],"Build pixels ms"));
#endif
#if defined(PS2_SCAN_PROFILE) && !defined(PS2_COLOR_PROFILE)
 assert(drawn==14);
#else
 #if defined(PS2_GS_LAZY_VALUE_FILTER) || defined(PS2_GS_PROFILE)
 assert(drawn==19);
#else
 assert(drawn==18);
#endif
#endif
 {
 double stages[FP_OTHER]={1,2,3,4,5,6,7,8};
 PS2_FrameProfileReset();assert(ps2_frame_samples==0 && ps2_frame_seconds[FP_TOTAL]==0);
 PS2_FrameProfileRecord(100,stages,1);PS2_FrameProfileRecord(101,stages,1);
 assert(ps2_frame_seconds[FP_OTHER]==-35 && ps2_frame_negative==1);
 }
#elif defined(PS2_ENT_PROFILE)
 assert(bench_ent_samples==3 && bench_ent_seconds[ENT_RASTER]==18);
 assert(CL_PS2_DrawBenchmarkResults() && drawn==8+ENT_BUCKETS && cleared==1);
#else
 assert(CL_PS2_DrawBenchmarkResults() && drawn==9 && cleared==1);
#endif
#ifdef PS2_GS_GLQUAKE_PAIRED_PASSES
 assert(strstr(output,"Build: A193P / GLQ WORLD"));
 assert(strstr(draw_text[1],"A193P / GLQ WORLD"));
 assert(strstr(draw_text[2],"No VSync"));
 assert(strstr(draw_text[8],"World"));
 assert(strstr(draw_text[17],"TOTAL FRAME"));
#elif defined(PS2_GS_GLQUAKE_GEOMETRY_FIX)
 assert(strstr(output,"Build: A192D / GLQ WORLD"));
 assert(strstr(draw_text[1],"A192D / GLQ WORLD"));
 assert(strstr(draw_text[2],"No VSync"));
 assert(strstr(draw_text[8],"World"));
 assert(strstr(draw_text[17],"TOTAL FRAME"));
#elif defined(PS2_GS_GLQUAKE_WORLD)
 assert(strstr(output,"Build: A191G / GLQ WORLD"));
 assert(strstr(draw_text[1],"A191G / GLQ WORLD"));
 assert(strstr(draw_text[2],"No VSync"));
 assert(strstr(draw_text[8],"World"));
 assert(strstr(draw_text[17],"TOTAL FRAME"));
#elif defined(PS2_RENDER_REST_PROFILE)
 #ifdef PS2_ATLAS_PROFILE
 assert(strstr(output,"Build: A190A / ATLAS DETAIL"));
 assert(strstr(draw_text[1],"A190A / ATLAS DETAIL"));
 #elif defined(PS2_GS_ATLAS_SKIP_LIGHTMAPS)
 assert(strstr(output,"Build: A189L / RENDER REST"));
 assert(strstr(draw_text[1],"A189L / RENDER REST"));
 #else
 assert(strstr(output,"Build: A188R / RENDER REST"));
 assert(strstr(draw_text[1],"A188R / RENDER REST"));
 #endif
 assert(strstr(draw_text[2],"No VSync"));
 #ifdef PS2_ATLAS_PROFILE
 assert(strstr(draw_text[8],"Atlas sort"));
 assert(strstr(draw_text[12],"Atlas total"));
 assert(strstr(draw_text[14],"World finalize"));
 #else
 assert(strstr(draw_text[8],"Frame setup"));
 assert(strstr(draw_text[10],"World finalize"));
 assert(strstr(draw_text[15],"Unassigned render"));
 #endif
 assert(strstr(draw_text[17],"TOTAL FRAME"));
#elif defined(PS2_OTHER_PROFILE)
 assert(strstr(output,"Build: A187O / OTHER DETAIL"));
 assert(strstr(draw_text[1],"A187O / OTHER DETAIL"));
 assert(strstr(draw_text[2],"No VSync"));
 assert(strstr(draw_text[8],"Before screen"));
 assert(strstr(draw_text[12],"Unassigned rest"));
 assert(strstr(draw_text[17],"TOTAL FRAME"));
#elif defined(PS2_SURFACE_CACHE_UNROLL4) && defined(PS2_FRAME_SUMMARY)
 assert(strstr(output,"Build: A186F / FRAME DETAIL"));
 assert(strstr(draw_text[1],"A186F / FRAME DETAIL"));
 assert(strstr(draw_text[2],"No VSync"));
 assert(strstr(draw_text[8],"World"));
 assert(strstr(draw_text[17],"TOTAL FRAME"));
#elif defined(PS2_SURFACE_CACHE_UNROLL4)
 assert(strstr(output,"Build: A185U"));
#elif defined(PS2_SURFACE_CACHE_LOCAL_DRAW)
 assert(strstr(output,"Build: A184L"));
#elif defined(PS2_BENCHMARK_NO_VSYNC)
 assert(strstr(output,"Build: A183U / NO VSYNC"));
#elif defined(PS2_CACHE_PROFILE)
 assert(strstr(output,"Build: A182C"));
#elif defined(PS2_SCAN_SUMMARY)
 assert(strstr(output,"Build: A181S"));
#elif defined(PS2_FRAME_SUMMARY)
 assert(strstr(output,"Build: A180F"));
#elif defined(PS2_GS_LAZY_VALUE_TUNE)
 assert(strstr(output,"Build: A179T"));
#elif defined(PS2_GS_LAZY_FULL_ONLY) && !defined(PS2_GS_LAZY_VALUE_FILTER)
 assert(strstr(output,"Build: A178N"));
#elif defined(PS2_GS_LAZY_FULL_ONLY)
 assert(strstr(output,"Build: A177F"));
#elif defined(PS2_GS_LAZY_VALUE_FILTER)
 assert(strstr(output,"Build: A176V"));
#elif defined(PS2_GS_LAZY_EDGE4)
 assert(strstr(output,"Build: A175E"));
#elif defined(PS2_GS_LAZY_BLOCK16)
 assert(strstr(output,"Build: A174B"));
#elif defined(PS2_GS_LAZY_SKIP_PROJECT)
 assert(strstr(output,"Build: A173P"));
#elif defined(PS2_GS_LAZY_MASK_FILL)
 assert(strstr(output,"Build: A172M"));
#elif defined(PS2_GS_LAZY_ROW_INDEX)
 assert(strstr(output,"Build: A171I"));
#elif defined(PS2_GS_WORLD_LAZY_COLOR)
 assert(strstr(output,"Build: A170L"));
#elif defined(PS2_GS_TURBULENT_REUSE)
 assert(strstr(output,"Build: A169C"));
#elif defined(PS2_GS_TURBULENT_SPANS)
 assert(strstr(output,"Build: A167S"));
#elif defined(PS2_GS_ALIAS_FUSED_WALK)
 assert(strstr(output,"Build: A165F"));
#elif defined(PS2_GS_ALIAS_REUSE_CULL)
 assert(strstr(output,"Build: A164R"));
#elif defined(PS2_GS_ALIAS_LOCAL_STEPS)
 assert(strstr(output,"Build: A163L"));
#else
 assert(strstr(output,"Build: A162S"));
#endif
#ifdef PS2_ENT_PROFILE_DETAIL
 {
 int setup_parent,vertex_parent,triangle_parent,child;
 PS2_EntReset();clock_now=0;PS2_EntStart();
 setup_parent=PS2_EntEnter(ENT_ALIAS);
 clock_now=1;vertex_parent=PS2_EntEnter(ENT_VERTEX);
 clock_now=3;PS2_EntLeave(vertex_parent);
 triangle_parent=PS2_EntEnter(ENT_TRIANGLES);
 clock_now=4;child=PS2_EntEnter(ENT_CAPTURE);
 clock_now=5;PS2_EntLeave(child);
 child=PS2_EntEnter(ENT_RASTER);
 clock_now=8;PS2_EntLeave(child);
 clock_now=9;PS2_EntLeave(triangle_parent);
 clock_now=10;PS2_EntLeave(setup_parent);PS2_EntStop();
 assert(ps2_ent_seconds[ENT_ALIAS]==2 && ps2_ent_seconds[ENT_VERTEX]==2);
 assert(ps2_ent_seconds[ENT_TRIANGLES]==2 && ps2_ent_seconds[ENT_CAPTURE]==1);
 assert(ps2_ent_seconds[ENT_RASTER]==3 && ps2_ent_samples==1);
 }
#endif
 cls.timedemo=0;open_ok=0;
 CL_TimeDemo_f();
 assert(!cls.timedemo && key_dest==key_console && queued==3);
 assert(strstr(output,"BENCH FAILED"));
 puts("PASS: warmup excluded, three runs, aggregate, final console, missing demo");
 return 0;
}
'''


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--cc', default='gcc')
    args = parser.parse_args()
    source = (ROOT / 'source/cl_demo.c').read_text()
    harness = HARNESS.replace('/* RESULT */', function(source, 'static void CL_PS2_BenchmarkResult('))
    harness = harness.replace('/* DRAW */', function(source, 'qboolean CL_PS2_DrawBenchmarkResults(void)'))
    harness = harness.replace('/* START */', function(source, 'void CL_TimeDemo_f (void)\n{'))
    profile = (ROOT / 'source/r_main.c').read_text()
    harness = harness.replace('/* PROFILE HEADER */', (ROOT / 'source/ps2_ent_profile.h').read_text())
    signatures = ['void PS2_EntReset(void)', 'int PS2_EntEnter(int bucket)',
                  'void PS2_EntLeave(int previous)', 'void PS2_EntStart(void)',
                  'void PS2_EntStop(void)']
    harness = harness.replace('/* PROFILE FUNCTIONS */', '\n'.join(function(profile, sig) for sig in signatures))
    vid_source = (ROOT / 'source/vid_ps2.c').read_text()
    harness = harness.replace('/* FRAME HEADER */', (ROOT / 'source/ps2_frame_profile.h').read_text())
    harness = harness.replace('/* SCAN FUNCTIONS */', function(vid_source, 'void PS2_ScanProfileSet('))
    harness = harness.replace('/* CACHE FUNCTIONS */', function(vid_source, 'void PS2_CacheProfileBegin(void)'))
    colour_source = (ROOT / 'source/d_edge.c').read_text()
    macro_start = colour_source.index('#define PS2_TIME_COLOR(kind, call)')
    harness = harness.replace('/* COLOUR MACRO */', colour_source[macro_start:colour_source.index('#else', macro_start)])
    harness = harness.replace('/* GS HEADER */', (ROOT / 'source/ps2_gs_profile.h').read_text())
    gs_source = (ROOT / 'source/ps2_gs.c').read_text()
    harness = harness.replace('/* GS FUNCTIONS */', '\n'.join(function(gs_source, sig) for sig in
        ['void PS2_GPBegin(void)', 'void PS2_GPStage(int bucket)', 'void PS2_GPEnd(void)']))
    harness = harness.replace('/* FRAME FUNCTIONS */', '\n'.join(function(vid_source, sig) for sig in
        ['void PS2_FrameProfileReset(void)', 'void PS2_FrameProfileRecord(double now, const double *stages, int eligible)']))
    harness = harness.replace('/* LAZY HEADER */', (ROOT / 'source/ps2_world_lazy.h').read_text())
    out = ROOT / 'build/test-demo1-benchmark'
    out.mkdir(parents=True, exist_ok=True)
    cfile = out / 'test.c'
    cfile.write_text(harness)
    env = os.environ.copy()
    env['PATH'] = str(Path(args.cc).resolve().parent) + os.pathsep + env['PATH']
    for local, profiling, detail, reuse in ((False, False, False, 0), (True, False, False, 0), (True, True, False, 0), (True, True, True, 0), (True, False, False, 1), (True, False, False, 2), (True, False, False, 3), (True, False, False, 4), (True, False, False, 5), (True, False, False, 6), (True, False, False, 7), (True, False, False, 8), (True, False, False, 9), (True, False, False, 10), (True, False, False, 11), (True, False, False, 12), (True, False, False, 13), (True, False, False, 14), (True, False, False, 15), (True, False, False, 16), (True, False, False, 17), (True, False, False, 18), (True, False, False, 19), (True, False, False, 20), (True, False, False, 21), (True, False, False, 22), (True, False, False, 23), (True, False, False, 24), (True, False, False, 25), (True, False, False, 26), (True, False, False, 27), (True, False, False, 28), (True, False, False, 29), (True, False, False, 30), (True, False, False, 31), (True, False, False, 32), (True, False, False, 33), (True, False, False, 34), (True, False, False, 35), (True, False, False, 36), (True, False, False, 37), (True, False, False, 38), (True, False, False, 39), (True, False, False, 40), (True, False, False, 41), (True, False, False, 42), (True, False, False, 43)):
        exe = out / ('frame.exe' if reuse == 3 else 'fused.exe' if reuse == 2 else 'reuse.exe' if reuse else 'detail.exe' if detail else 'profile.exe' if profiling else 'local.exe' if local else 'baseline.exe')
        flags = ['-DPS2_GS_ALIAS_LOCAL_STEPS'] if local else []
        if profiling:
            flags.append('-DPS2_ENT_PROFILE')
        if detail:
            flags.append('-DPS2_ENT_PROFILE_DETAIL')
        if reuse:
            flags.append('-DPS2_GS_ALIAS_REUSE_CULL')
        if reuse >= 2:
            flags.append('-DPS2_GS_ALIAS_FUSED_WALK')
        if reuse >= 4:
            flags.append('-DPS2_GS_TURBULENT_SPANS')
            exe = out / ('water-frame.exe' if reuse == 5 else 'water.exe')
        if reuse in (3, 5, 6, 7, 8):
            flags.append('-DPS2_FRAME_PROFILE')
        if reuse == 6:
            flags.append('-DPS2_GS_PROFILE')
            exe = out / 'gs-detail.exe'
        if reuse in (7, 8):
            flags += ['-DPS2_SCAN_PROFILE', '-DPS2_GS_TURBULENT_REUSE']
            exe = out / 'scan-detail.exe'
        if reuse in (24,25):
            flags += ["-DPS2_GS_LAZY_FULL_ONLY", "-DPS2_GS_LAZY_VALUE_FILTER", "-DPS2_GS_LAZY_EDGE4", "-DPS2_GS_WORLD_LAZY_COLOR"]
            if reuse==25:
                flags += ["-DPS2_LAZY_PROFILE", "-DPS2_FRAME_PROFILE"]
            exe = out / ("full-only-detail.exe" if reuse==25 else "full-only.exe")
        if reuse in (26,27):
            flags += ["-DPS2_GS_LAZY_FULL_ONLY", "-DPS2_GS_LAZY_EDGE4", "-DPS2_GS_WORLD_LAZY_COLOR"]
            if reuse==27:
                flags += ["-DPS2_LAZY_PROFILE", "-DPS2_FRAME_PROFILE"]
            exe = out / ("no-filter-detail.exe" if reuse==27 else "no-filter.exe")
        if reuse in (28,29):
            flags += ["-DPS2_GS_LAZY_VALUE_TUNE", "-DPS2_GS_LAZY_FULL_ONLY", "-DPS2_GS_LAZY_VALUE_FILTER", "-DPS2_GS_LAZY_EDGE4", "-DPS2_GS_WORLD_LAZY_COLOR"]
            if reuse==29:
                flags += ["-DPS2_LAZY_PROFILE", "-DPS2_FRAME_PROFILE"]
            exe = out / ("tune-detail.exe" if reuse==29 else "tune.exe")
        if reuse == 30:
            flags += ["-DPS2_FRAME_SUMMARY", "-DPS2_FRAME_PROFILE", "-DPS2_GS_LAZY_BLOCK16", "-DPS2_GS_WORLD_LAZY_COLOR"]
            exe = out / "frame-summary.exe"
        if reuse in (36, 37, 38, 39, 40, 41, 42, 43):
            flags += ["-DPS2_FRAME_SUMMARY", "-DPS2_FRAME_PROFILE", "-DPS2_GS_LAZY_BLOCK16", "-DPS2_GS_WORLD_LAZY_COLOR", "-DPS2_BENCHMARK_NO_VSYNC", "-DPS2_SURFACE_CACHE_LOCAL_DRAW", "-DPS2_SURFACE_CACHE_UNROLL4"]
            exe = out / "unroll4-frame-summary.exe"
            if reuse in (37, 38, 39, 40):
                flags.append('-DPS2_OTHER_PROFILE')
                exe = out / "other-summary.exe"
            if reuse in (38, 39, 40):
                flags.append('-DPS2_RENDER_REST_PROFILE')
                exe = out / "render-rest-summary.exe"
            if reuse in (39, 40):
                flags.append('-DPS2_GS_ATLAS_SKIP_LIGHTMAPS')
                exe = out / "atlas-skip-lightmaps-summary.exe"
            if reuse == 40:
                flags.append('-DPS2_ATLAS_PROFILE')
                exe = out / "atlas-profile-summary.exe"
        if reuse in (41, 42, 43):
            flags.append('-DPS2_GS_GLQUAKE_WORLD')
            exe = out / 'glquake-world-summary.exe'
        if reuse in (42, 43):
            flags.append('-DPS2_GS_GLQUAKE_GEOMETRY_FIX')
            exe = out / 'glquake-geometry-summary.exe'
        if reuse == 43:
            flags.append('-DPS2_GS_GLQUAKE_PAIRED_PASSES')
            exe = out / 'glquake-pairs-summary.exe'
        if reuse == 31:
            flags += ["-DPS2_SCAN_SUMMARY", "-DPS2_COLOR_PROFILE", "-DPS2_SCAN_PROFILE", "-DPS2_FRAME_PROFILE", "-DPS2_GS_LAZY_BLOCK16", "-DPS2_GS_WORLD_LAZY_COLOR"]
            exe = out / "scan-summary.exe"
        if reuse in (32, 33, 34, 35):
            flags += ["-DPS2_CACHE_PROFILE", "-DPS2_COLOR_PROFILE", "-DPS2_SCAN_PROFILE", "-DPS2_FRAME_PROFILE", "-DPS2_GS_LAZY_BLOCK16", "-DPS2_GS_WORLD_LAZY_COLOR"]
            if reuse in (33, 34, 35):
                flags.append("-DPS2_BENCHMARK_NO_VSYNC")
            if reuse in (34, 35):
                flags.append("-DPS2_SURFACE_CACHE_LOCAL_DRAW")
            if reuse == 35:
                flags.append("-DPS2_SURFACE_CACHE_UNROLL4")
            exe = out / ("unroll4-cache-summary.exe" if reuse == 35 else "local-cache-summary.exe" if reuse == 34 else "uncapped-cache-summary.exe" if reuse == 33 else "cache-summary.exe")
        if reuse in (22,23):
            flags += ["-DPS2_GS_LAZY_VALUE_FILTER", "-DPS2_GS_LAZY_EDGE4", "-DPS2_GS_WORLD_LAZY_COLOR"]
            if reuse==23:
                flags += ["-DPS2_LAZY_PROFILE", "-DPS2_FRAME_PROFILE"]
            exe = out / ("value-detail.exe" if reuse==23 else "value.exe")
        if reuse in (20,21):
            flags += ["-DPS2_GS_LAZY_EDGE4", "-DPS2_GS_LAZY_BLOCK16", "-DPS2_GS_WORLD_LAZY_COLOR"]
            if reuse==21:
                flags += ["-DPS2_LAZY_PROFILE", "-DPS2_FRAME_PROFILE"]
            exe = out / ("edge-detail.exe" if reuse==21 else "edge.exe")
        if reuse==19:
            flags += ["-DPS2_GS_LAZY_BLOCK16", "-DPS2_GS_WORLD_LAZY_COLOR", "-DPS2_LAZY_PROFILE", "-DPS2_FRAME_PROFILE", "-DPS2_LAZY_REJECT_PROFILE"]
            exe = out / "eligibility.exe"
        if reuse in (17,18):
            flags += ["-DPS2_GS_LAZY_BLOCK16", "-DPS2_GS_LAZY_SKIP_PROJECT", "-DPS2_GS_LAZY_MASK_FILL", "-DPS2_GS_LAZY_ROW_INDEX", "-DPS2_GS_WORLD_LAZY_COLOR"]
            if reuse==18:
                flags += ["-DPS2_LAZY_PROFILE", "-DPS2_FRAME_PROFILE"]
            exe = out / ("block16-detail.exe" if reuse==18 else "block16.exe")
        if reuse in (15,16):
            flags += ["-DPS2_GS_LAZY_SKIP_PROJECT", "-DPS2_GS_LAZY_MASK_FILL", "-DPS2_GS_LAZY_ROW_INDEX", "-DPS2_GS_WORLD_LAZY_COLOR"]
            if reuse==16:
                flags += ["-DPS2_LAZY_PROFILE", "-DPS2_FRAME_PROFILE"]
            exe = out / ("project-detail.exe" if reuse==16 else "project.exe")
        if reuse in (13,14):
            flags += ["-DPS2_GS_LAZY_MASK_FILL", "-DPS2_GS_LAZY_ROW_INDEX", "-DPS2_GS_WORLD_LAZY_COLOR"]
            if reuse==14:
                flags += ["-DPS2_LAZY_PROFILE", "-DPS2_FRAME_PROFILE"]
            exe = out / ("fill-detail.exe" if reuse==14 else "fill.exe")
        if reuse in (11,12):
            flags += ["-DPS2_GS_LAZY_ROW_INDEX", "-DPS2_GS_WORLD_LAZY_COLOR"]
            if reuse == 12:
                flags += ["-DPS2_LAZY_PROFILE", "-DPS2_FRAME_PROFILE"]
            exe = out / ("indexed-detail.exe" if reuse==12 else "indexed.exe")
        if reuse == 10:
            flags += ['-DPS2_GS_WORLD_LAZY_COLOR', '-DPS2_LAZY_PROFILE', '-DPS2_FRAME_PROFILE']
            exe = out / 'lazy-detail.exe'
        if reuse == 9:
            flags.append('-DPS2_GS_WORLD_LAZY_COLOR')
            exe = out / 'lazy.exe'
        if reuse == 8:
            flags.append('-DPS2_COLOR_PROFILE')
            exe = out / 'colour-detail.exe'
        subprocess.run([args.cc, '-std=c99', '-O2', *flags, str(cfile), '-o', str(exe)], env=env, check=True)
        subprocess.run([str(exe)], env=env, check=True)


if __name__ == '__main__':
    main()



