"""Actual journal reasons, pixel partition, frame eligibility and result layout."""
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
ns = {'__file__': str(ROOT / 'tools/test_world_lazy.py')}
src = (ROOT / 'tools/test_world_lazy.py').read_text()
exec(src[:src.index('main = r')], ns)
edge = ns['edge']
vid = (ROOT / 'source/vid_ps2.c').read_text()
demo = (ROOT / 'source/cl_demo.c').read_text()
header = (ROOT / 'source/ps2_frame_profile.h').read_text()
prefix = header + ns['prefix'] + r'''
double ps2_frame_seconds[FP_BUCKETS];
unsigned ps2_frame_samples, ps2_frame_negative;
static double frame_profile_previous;
double ps2_wdp_face_sum[WDP_BUCKETS], ps2_wdp_pixel_sum[WDP_BUCKETS], ps2_wdp_time_sum[WDP_BUCKETS];
double ps2_scan_current[SP_BUCKETS], ps2_scan_seconds[SP_BUCKETS];
static int ps2_bench_run=4, ps2_bench_frames[3]={100,100,100};
static float ps2_bench_seconds[3]={10,10,10};
static double bench_wdp_faces[WDP_BUCKETS], bench_wdp_pixels[WDP_BUCKETS], bench_wdp_time[WDP_BUCKETS];
static double bench_scan_seconds[SP_BUCKETS];
static unsigned bench_frame_samples;
static unsigned bench_frame_negative;
static double bench_frame_seconds[FP_BUCKETS];
static int queued, key_console=1;
static void Cbuf_AddText(const char *s) {queued++;}
static void Con_Printf(const char *fmt, ...) {}
typedef int qboolean;
#define false 0
#define true 1
static int drawn, dx[32], dy[32], dw[32];
static void Draw_Fill(int x,int y,int w,int h,int color) {assert(w==640 && h==224);}
static void Draw_String(int x,int y,char *s) {
 int i,w=strlen(s)*8;
 assert(x>=0 && y>=0 && x+w<=640 && y+8<=224);
 for(i=0;i<drawn;i++) assert(x+w<=dx[i] || dx[i]+dw[i]<=x || y+8<=dy[i] || dy[i]+8<=y);
 dx[drawn]=x;dy[drawn]=y;dw[drawn++]=w;
}
'''
parts = [prefix, ns['raster'], ns['journal'],
         function(vid, 'void PS2_FrameProfileReset(void)'),
         function(vid, 'void PS2_FrameProfileRecord(double now, const double *stages, int eligible)'),
         function(demo, 'qboolean CL_PS2_DrawBenchmarkResults(void)'),
         function(demo, 'static void CL_PS2_BenchmarkResult(')]
# Extract the complete production admission branch, including nested guards.
a = edge.index('#ifdef PS2_GS_WORLD_FULL_COLOR_DEFER', edge.index('int gs_world_owned = 0;'))
depth, b = 0, a
for line in edge[a:].splitlines(keepends=True):
    if line.lstrip().startswith(('#if ', '#ifdef ', '#ifndef ')):
        depth += 1
    elif line.lstrip().startswith('#endif'):
        depth -= 1
    b += len(line)
    if not depth:
        break
c = edge.index('ps2_wdp_time[ps2_defer_reason] +=', b)
d = edge.index(';', c) + 1
parts.append('static float ps2_surface_cache_time, ps2_surface_color_time;\n'
             'static int z_calls;\n'
             'static void dispatch(surf_t *s, msurface_t *pface, int miplevel, int gs_world_owned) {\n'
             'int ps2_defer_reason;float ps2_defer_cache_start,ps2_defer_colour_start;\n'
             + edge[a:b] + '\nps2_surface_cache_time+=1;ps2_surface_color_time+=2;\n'
             + edge[c:d] + '\nps2_world_depth_only: ++z_calls;\n}\n')
parts.append(r'''
int main(void) {
 msurface_t face={3};espan_t span={0,10,640,NULL};surf_t s={0,&span};int i;
 double stages[FP_OTHER]={0};
 D_PS2_LazyBegin();assert(D_PS2_LazyQueue(&s,&face,0));assert(ps2_wdp_reason==WDP_QUEUED);
 D_PS2_DeferProfileFace(&s,ps2_wdp_reason);
 assert(ps2_wdp_faces[WDP_QUEUED]==1 && ps2_wdp_pixels[WDP_QUEUED]==640);
 D_PS2_LazyBegin();lazy_surface_count=LAZY_SURFACES;
 assert(!D_PS2_LazyQueue(&s,&face,0) && ps2_wdp_reason==WDP_FACE_CAP);
 s.insubmodel=1;assert(!D_PS2_LazyQueue(&s,&face,0) && ps2_wdp_reason==WDP_BRUSH);s.insubmodel=0;
 r_dowarp=1;assert(!D_PS2_LazyQueue(&s,&face,0) && ps2_wdp_reason==WDP_OTHER);r_dowarp=0;
 D_PS2_LazyBegin();lazy_span_count=LAZY_SPANS;
 assert(!D_PS2_LazyQueue(&s,&face,0) && ps2_wdp_reason==WDP_SPAN_CAP);
 D_PS2_LazyBegin();span.count=641;
 assert(!D_PS2_LazyQueue(&s,&face,0) && ps2_wdp_reason==WDP_OTHER);span.count=640;
 for(i=0;i<sizeof(ps2_lazy_mask);i++) assert(!ps2_lazy_mask[i]);
 D_PS2_DeferProfileFace(&s,WDP_NO_GS);D_PS2_DeferProfileFace(&s,WDP_BRUSH);
 assert(ps2_wdp_faces[WDP_NO_GS]==1 && ps2_wdp_pixels[WDP_NO_GS]==640);
 /* Actual caller classifies and charges cache/colour to just one reason. */
 for(i=0;i<WDP_BUCKETS;i++) {
  int j,old_z=z_calls;D_PS2_LazyBegin();
  if(i==WDP_BRUSH) s.insubmodel=1;
  if(i==WDP_FACE_CAP) lazy_surface_count=LAZY_SURFACES;
  if(i==WDP_SPAN_CAP) lazy_span_count=LAZY_SPANS;
  if(i==WDP_OTHER) r_dowarp=1;
  dispatch(&s,&face,0,i!=WDP_NO_GS);
  for(j=0;j<WDP_BUCKETS;j++) {
   assert(ps2_wdp_faces[j]==(i==j));assert(ps2_wdp_pixels[j]==(i==j?640:0));
   assert(ps2_wdp_time[j]==(i==j && i!=WDP_QUEUED?3:0));
  }
  assert(z_calls==old_z+1);s.insubmodel=0;r_dowarp=0;
 }
 PS2_FrameProfileReset();
 for(i=0;i<WDP_BUCKETS;i++) {ps2_wdp_faces[i]=i+1;ps2_wdp_pixels[i]=(i+1)*100;ps2_wdp_time[i]=(i+1)*.001;}
 PS2_FrameProfileRecord(1,stages,1);assert(ps2_wdp_face_sum[WDP_OTHER]==0);
 PS2_FrameProfileRecord(2,stages,1);PS2_FrameProfileRecord(3,stages,0);
 assert(ps2_wdp_face_sum[WDP_OTHER]==6 && ps2_wdp_pixel_sum[WDP_OTHER]==600);
 assert(ps2_wdp_time_sum[WDP_OTHER]==.006);
 PS2_FrameProfileReset();assert(ps2_wdp_face_sum[WDP_OTHER]==0 && ps2_wdp_time_sum[WDP_OTHER]==0);
 D_PS2_LazyBegin();assert(ps2_wdp_faces[WDP_NO_GS]==0 && ps2_wdp_time[WDP_OTHER]==0);
 /* Production result aggregation excludes warmup and sums three runs. */
 ps2_bench_run=0;ps2_wdp_face_sum[WDP_OTHER]=999;
 CL_PS2_BenchmarkResult(9999,1);assert(bench_wdp_faces[WDP_OTHER]==0);
 for(i=1;i<=3;i++) {
  ps2_frame_samples=1;ps2_wdp_face_sum[WDP_OTHER]=i;
  ps2_wdp_pixel_sum[WDP_OTHER]=100*i;ps2_wdp_time_sum[WDP_OTHER]=i*.001;
  CL_PS2_BenchmarkResult(100,10);
 }
 assert(bench_wdp_faces[WDP_OTHER]==6 && bench_wdp_pixels[WDP_OTHER]==600);
 assert(bench_wdp_time[WDP_OTHER]>.0059 && bench_wdp_time[WDP_OTHER]<.0061);
 assert(bench_frame_samples==3 && queued==3 && ps2_bench_run==4);
 for(i=0;i<WDP_BUCKETS;i++) {bench_wdp_faces[i]=9999;bench_wdp_pixels[i]=9999999;bench_wdp_time[i]=123;}
 bench_frame_samples=2901;assert(CL_PS2_DrawBenchmarkResults());assert(drawn==15);
 puts("PASS: actual queue reasons, bounds, pixels, capacity precedence, frame eligibility/reset and 224-line result layout");
}
''')
out = ROOT / 'build/test-world-defer-profile'
out.mkdir(exist_ok=True)
(out / 'test.c').write_text('\n'.join(parts))
env = os.environ.copy()
env['PATH'] = 'C:/msys64/mingw64/bin;' + env['PATH']
flags = ['-DPS2_WORLD_DEFER_PROFILE', '-DPS2_FRAME_PROFILE', '-DPS2_SCAN_PROFILE',
         '-DPS2_GS_WORLD_FULL_COLOR_DEFER', '-DPS2_GS_LAZY_MASK_FILL', '-DPS2_DEMO1_BENCHMARK']
if '--large-journal' in __import__('sys').argv:
    flags += ['-DPS2_LAZY_SPAN_CAPACITY=8192', '-DPS2_GS_WORLD_LARGE_JOURNAL']
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe', '-O2', *flags, '-I', str(ROOT/'source'),
                str(out/'test.c'), '-o', str(out/'test.exe')], check=True, env=env)
subprocess.run([str(out/'test.exe')], check=True, env=env)
