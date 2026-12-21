"""Validate actual preflight/residency and upload-once gate, including rejection paths."""
from pathlib import Path
import os,subprocess
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1];s=(R/'source/ps2_gs.c').read_text();h=(R/'source/ps2_gs_texture.h').read_text()
a=h.index('typedef struct ps2_gs_texture_stats_s');b=h.index('} ps2_gs_texture_stats_t;',a)+len('} ps2_gs_texture_stats_t;')
c=r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
typedef uint32_t uint32;
#define PS2_GS_LIGHTMAP_CACHE
#define PS2_GS_LIGHTMAP_ALIGNED_STAGE
#define PS2_GS_LIGHTMAP_DRAW_STREAM
#define PS2_GS_WORLD_SURFACE_CACHE
#define PS2_GS_WORLD_SURFACE_DEFER
#define GS_TEXTURE_CACHE_SLOTS 24
#define GS_TEXTURE_SLOT_WIDTH 256
#define GS_TEXTURE_SLOT_HEIGHT 256
#define GS_LIGHTMAP_CACHE_SLOTS 8
#define GS_WORLD_LIGHTMAP_STAGE_TEXELS 65536
#define GS_PSM_32 0
'''+h[a:b]+r'''
typedef struct {
 const void *key,*lightmap_surface;const unsigned char *texture_pixels,*lightmap_samples;
 const uint32 *lightmap_staged;int texture_width,texture_height;
 int lightmap_width,lightmap_height,lightmap_dynamic,ambient_light,lightmap_scales[4],brush;
}gs_world_batch_surface_t;
typedef struct {const void*key;uint32 address,last_used;int width,height,scales[4],ambient_light;} gs_lightmap_slot_t;
static gs_world_batch_surface_t world_batch[800];static int world_batch_count;
static struct {const void *key;uint32 last_used;} texture_cache[24];
static int texture_cache_ready=1,lightmap_cache_ready=1,lightmap_cache_slot_count=8;
static gs_lightmap_slot_t lightmap_cache[8];static uint32 lightmap_use_serial;
static int lightmap_cache_frame_hits,lightmap_cache_frame_uploads;
static uint32 world_lightmap_stage[65536] __attribute__((aligned(16))),lightmap_rgba[1024];
static ps2_gs_texture_stats_t texture_stats;
static int uploads;static uint32 payload_hash;
static void upload_image(uint32 addr,int stride,int psm,int w,int h,const void*data,int bytes){
 assert(addr>=8192&&stride==64&&psm==0&&w>0&&w<=32&&h>0&&h<=32&&bytes==w*h*4);
 assert(((uintptr_t)data&15)==0);uploads++;
 const uint32 *p=data;for(int i=0;i<w*h;i++)payload_hash=payload_hash*33+p[i];
}
static void build_lightmap_probe(const gs_world_batch_surface_t*p){for(int i=0;i<p->lightmap_width*p->lightmap_height;i++)lightmap_rgba[i]=i+p->ambient_light+123;}
'''
for sig in ['static int lightmap_surface_eligible(', 'static const void *lightmap_surface_key(', 'static uint32 lightmap_cache_touch(', 'static int PS2_GS_WorldResourcePreflight(']:c+=function(s,sig)+'\n'
c+='\n#ifdef PS2_GS_LIGHTMAP_UPLOAD_ONCE\n'+function(s,'static int world_lightmap_stream_ready(')+'\n#endif\n'
c+=function(s,'static int PS2_GS_WorldResourceResidency(')
c+=r'''
static void setup(int count,int size){
 memset(&texture_stats,0,sizeof(texture_stats));memset(lightmap_cache,0,sizeof(lightmap_cache));
 for(int i=0;i<8;i++)lightmap_cache[i].address=8192+i*4096;
 world_batch_count=count;lightmap_cache_ready=texture_cache_ready=1;lightmap_cache_slot_count=8;
 lightmap_cache_frame_hits=lightmap_cache_frame_uploads=uploads=0;payload_hash=0;
 for(int i=0;i<count;i++){
  gs_world_batch_surface_t*p=&world_batch[i];memset(p,0,sizeof(*p));
  p->key=(void*)(uintptr_t)(1+i%12);p->texture_pixels=(unsigned char*)1;
  p->texture_width=p->texture_height=64;p->lightmap_surface=p;
  p->lightmap_width=size;p->lightmap_height=size;p->ambient_light=i;
 }
}
static uint32 draw_stream(void){
 payload_hash=0;
 for(int i=0;i<world_batch_count;i++){
  gs_world_batch_surface_t*p=&world_batch[i];
  upload_image(lightmap_cache[0].address,64,0,p->lightmap_width,p->lightmap_height,p->lightmap_staged,p->lightmap_width*p->lightmap_height*4);
 }
 return payload_hash;
}
int main(void){
 for(int n=1;n<=800;n+=17)for(int size=1;size<=32;size++){
  setup(n,size);int pre=PS2_GS_WorldResourcePreflight();
  if(!pre){assert(texture_stats.world_preflight_reason==6);continue;}
  assert(PS2_GS_WorldResourceResidency());
  #ifdef PS2_GS_LIGHTMAP_UPLOAD_ONCE
  assert(uploads==0&&texture_stats.world_upload_lightmap_uploads==0);
  #else
  assert(uploads==n&&texture_stats.world_upload_lightmap_uploads==n);
  #endif
  int before=uploads;uint32 got=draw_stream(),expected=0;
  for(int k=0;k<n;k++)for(int i=0;i<size*size;i++)expected=expected*33+i+k+123;
  assert(got==expected&&uploads-before==n);
 }
 setup(390,7);assert(PS2_GS_WorldResourcePreflight());assert(PS2_GS_WorldResourceResidency());
 #ifdef PS2_GS_LIGHTMAP_UPLOAD_ONCE
 assert(uploads==0);draw_stream();assert(uploads==390);
 setup(8,3);assert(PS2_GS_WorldResourcePreflight());assert(world_lightmap_stream_ready());
 const uint32 *ptr=world_batch[3].lightmap_staged;
 world_batch[3].lightmap_staged=ptr+1;assert(!world_lightmap_stream_ready());world_batch[3].lightmap_staged=ptr;
 world_batch[3].lightmap_staged=NULL;assert(!world_lightmap_stream_ready());world_batch[3].lightmap_staged=ptr;
 lightmap_cache_ready=0;assert(!world_lightmap_stream_ready());lightmap_cache_ready=1;
 lightmap_cache_slot_count=0;assert(!world_lightmap_stream_ready());lightmap_cache_slot_count=8;
 lightmap_cache[0].address=0;assert(!world_lightmap_stream_ready());lightmap_cache[0].address=8192;
 world_batch[2].lightmap_width=33;assert(!world_lightmap_stream_ready());world_batch[2].lightmap_width=3;
 texture_stats.world_replay_lightmap_uploads--;assert(!world_lightmap_stream_ready());texture_stats.world_replay_lightmap_uploads++;
 texture_stats.world_replay_lightmap_texels--;assert(!world_lightmap_stream_ready());texture_stats.world_replay_lightmap_texels++;
 texture_stats.world_stage_lightmap_texels++;assert(!world_lightmap_stream_ready());texture_stats.world_stage_lightmap_texels--;
 texture_stats.world_preflight_reason=0;assert(world_lightmap_stream_ready());assert(uploads==0);
 texture_cache_ready=0;assert(!PS2_GS_WorldResourcePreflight()&&texture_stats.world_preflight_reason==1);
 setup(1,3);world_batch[0].texture_width=257;assert(!PS2_GS_WorldResourcePreflight()&&texture_stats.world_preflight_reason==2);
 #else
 assert(uploads==390);draw_stream();assert(uploads==780);
 #endif
 puts("PASS: actual preflight/residency across 1..800 surfaces and 1..32 lightmaps; bounded stage/payloads; same draw-stream data; legacy 780 versus upload-once 390 transfers for 390 faces; resource rejection retains Software gate");
}
'''
out=R/'build/test-lightmap-upload-once';out.mkdir(parents=True,exist_ok=True);(out/'test.c').write_text(c)
cc=Path('C:/msys64/mingw64/bin/gcc.exe');env=os.environ.copy();env['PATH']=str(cc.parent)+os.pathsep+env['PATH']
for flags,label in [([], 'legacy'),(['-DPS2_GS_LIGHTMAP_UPLOAD_ONCE'],'once')]:
 exe=out/(label+'.exe');subprocess.run([str(cc),'-O2','-std=c99',*flags,str(out/'test.c'),'-o',str(exe)],check=True,env=env);subprocess.run([str(exe)],check=True,env=env)
# Final geometry uses the exact old stream uploader, no dependency on LRU keys.
draw=function(s,'static void draw_lightmap_surface(')
assert 'texture_address = lightmap_cache[0].address;' in draw and 'upload_image_classified(4,' in draw
assert 'PS2_GS_LIGHTMAP_UPLOAD_ONCE' not in draw
print('PASS: final draw-stream function remains independent of residency/LRU content; audit labels it LM-DRAW')
