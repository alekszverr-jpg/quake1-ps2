"""Execute actual STQ and snapshot code for raw BSP and cached brushes."""
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / 'source/ps2_gs.c').read_text()
start = source.index('\t#ifdef PS2_GS_BRUSH_SOFTWARE_STQ\n', source.index('static int PS2_GS_SpanBatchAdd'))
planes = source[start:source.index('\n\tif (!PS2_GS_BatchAdd', start)]
start = source.index('\t#elif defined(PS2_GS_WORLD_SURFACE_CACHE)\n')
stage = source[start + len('\t#elif defined(PS2_GS_WORLD_SURFACE_CACHE)\n'):source.index('\n\t#else\n\tsurface->texture_pixels', start)]
HARNESS = r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#define PS2_GS_BRUSH_SOFTWARE_STQ
#define PS2_GS_BRUSH_SURFACE_CACHE
typedef struct {float x,y,origin;} plane_t;
static int texture_log2(int v){int i=0;while((1<<i)<v)i++;return i;}
static void near(float a,float b) {assert(fabsf(a-b)<0.00005f);}
static void test_planes(void) {
 for(int brush=0;brush<2;brush++) for(int mip_level=0;mip_level<4;mip_level++)
 for(int trial=0;trial<1000;trial++) {
  plane_t s_plane={0},t_plane={0},q_plane={0},lightmap_s_plane={-7,3,90},lightmap_t_plane={8,-2,70};
  int lightmap_width=7,lightmap_height=9;
  float texture_width=128,texture_height=64;
  float sdivz_step_u=.03f,tdivz_step_u=-.04f,sdivz_step_v=.02f,tdivz_step_v=.05f;
  float sdivz_origin=trial*.03f,tdivz_origin=trial*-.02f;
  float zi_step_u=.001f,zi_step_v=-.002f,zi_origin=.3f;
  int s_adjust=-100000,t_adjust=80000,texture_min_s=-64,texture_min_t=32;
  float s_offset=-2,t_offset=1;
  /* PLANES */
  float x=trial%37,y=trial%23;
  float q=zi_origin+x*zi_step_u+y*zi_step_v;
  float s=sdivz_origin+x*sdivz_step_u+y*sdivz_step_v;
  float t=tdivz_origin+x*tdivz_step_u+y*tdivz_step_v;
  near(q_plane.origin+x*q_plane.x+y*q_plane.y,q);
#ifdef PS2_GS_GLQUAKE_WORLD
  if(!brush) {
   s=(s+q*s_adjust/65536.0f)*(1<<mip_level)+q*(texture_min_s-s_offset*texture_width);
   t=(t+q*t_adjust/65536.0f)*(1<<mip_level)+q*(texture_min_t-t_offset*texture_height);
  } else
#endif
  {
   s+=q*s_adjust/65536.0f; t+=q*t_adjust/65536.0f;
  }
  near(s_plane.origin+x*s_plane.x+y*s_plane.y,s/texture_width);
  near(t_plane.origin+x*t_plane.x+y*t_plane.y,t/texture_height);
#ifdef PS2_GS_GLQUAKE_SPAN_PLANES
  if(!brush){
   float raw_s_q=s+q*s_offset*texture_width;
   float raw_t_q=t+q*t_offset*texture_height;
   near(lightmap_s_plane.origin+x*lightmap_s_plane.x+y*lightmap_s_plane.y,
    (raw_s_q-q*texture_min_s+q*8)/(16*(1<<texture_log2(lightmap_width))));
   near(lightmap_t_plane.origin+x*lightmap_t_plane.x+y*lightmap_t_plane.y,
    (raw_t_q-q*texture_min_t+q*8)/(16*(1<<texture_log2(lightmap_height))));
  }else{
   near(lightmap_s_plane.origin,90);near(lightmap_t_plane.origin,70);
  }
#endif
 }
}
#define GS_WORLD_SURFACE_STAGE_BYTES 256
typedef struct {const void *key;int brush,texture_width,texture_height;const unsigned char *texture_pixels;} surface_t;
static surface_t world_batch[20];
static int world_batch_count,world_surface_stage_cursor;
static unsigned char world_surface_stage[GS_WORLD_SURFACE_STAGE_BYTES];
static struct {int brush_capture_ready,brush_capture_vertices,world_queued,world_dropped;} texture_stats;
static int brush_rejects;
static void PS2_GS_BrushCaptureReject(void) {brush_rejects++;}
static int add(const void *texture_key,int texture_width,int texture_height,const unsigned char *texture_pixels,int brush) {
 surface_t *surface=&world_batch[world_batch_count++];int vertex_count=3;
 *surface=(surface_t){texture_key,brush,texture_width,texture_height,NULL};
 if(brush) {texture_stats.brush_capture_ready++;texture_stats.brush_capture_vertices+=3;}
 else texture_stats.world_queued++;
 /* STAGE */
 return 1;
}
int main(void) {
 unsigned char pixels[256];memset(pixels,31,sizeof pixels);
 test_planes();
 assert(add((void*)1,8,8,pixels,0));const unsigned char *first=world_batch[0].texture_pixels;
 assert(first!=pixels && first[0]==31 && world_surface_stage_cursor==64);
 pixels[0]=73;
 assert(add((void*)1,8,8,pixels,0));
#ifdef PS2_GS_GLQUAKE_WORLD
 assert(world_batch[1].texture_pixels==first && first[0]==31 && world_surface_stage_cursor==64);
#else
 assert(world_batch[1].texture_pixels!=first && world_batch[1].texture_pixels[0]==73);
#endif
 world_surface_stage_cursor=64;
 assert(add((void*)1,4,8,pixels,0));assert(world_surface_stage_cursor==96);
 assert(add((void*)1,8,8,pixels,1));assert(world_surface_stage_cursor==160);
 assert(add((void*)1,8,8,pixels,1));assert(world_surface_stage_cursor==224);
 assert(world_batch[3].texture_pixels!=world_batch[4].texture_pixels);
 int count=world_batch_count,queued=texture_stats.world_queued;
 assert(!add((void*)2,8,8,pixels,0));assert(world_batch_count==count);
 assert(texture_stats.world_queued==queued && texture_stats.world_dropped==1);
 assert(!add((void*)2,8,8,pixels,1));assert(world_batch_count==count);
 assert(texture_stats.brush_capture_ready==2 && texture_stats.brush_capture_vertices==6 && brush_rejects==1);
 puts("STQ: 8000 cases; raw sharing, brush snapshots and overflow rollback pass");
}
'''
out = ROOT / 'build/test-glquake-world'
out.mkdir(parents=True, exist_ok=True)
cfile = out / 'test.c'
cfile.write_text(HARNESS.replace('/* PLANES */', planes).replace('/* STAGE */', stage))
cc = Path('C:/msys64/mingw64/bin/gcc.exe')
env = os.environ.copy()
env['PATH'] = str(cc.parent) + os.pathsep + env['PATH']
for raw, corrected in ((False, False), (True, False), (True, True)):
    exe = out / ('span-planes.exe' if corrected else 'raw.exe' if raw else 'legacy.exe')
    flags = ['-DPS2_GS_GLQUAKE_WORLD'] if raw else []
    if corrected:
        flags.append('-DPS2_GS_GLQUAKE_SPAN_PLANES')
    subprocess.run([str(cc), '-std=c99', '-O2', *flags, str(cfile), '-o', str(exe)], env=env, check=True)
    subprocess.run([str(exe)], env=env, check=True)
