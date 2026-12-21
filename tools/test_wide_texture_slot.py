"""Compile actual wide-slot cache, preflight, allocation, resampling and TEX0 state."""
from pathlib import Path
import os,re,subprocess
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1];s=(R/'source/ps2_gs.c').read_text();h=(R/'source/ps2_gs_texture.h').read_text()
c=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef uint16_t uint16;typedef uint32_t uint32;typedef uint64_t uint64;
#define GS_TEXTURE_CACHE_SLOTS 24
#define GS_TEXTURE_SLOT_WIDTH 256
#define GS_TEXTURE_SLOT_HEIGHT 256
#define GS_PSM_8 19
#define GS_PSM_32 0
#define GRAPH_ALIGN_PAGE 8192
#define GS_WORLD_LIGHTMAP_STAGE_TEXELS 8192
#define PS2_GS_NPOT_RESAMPLE
#define PS2_GS_LIGHTMAP_ALIGNED_STAGE
#define PS2_GS_DYNAMIC_LIGHTMAPS
'''
a=s.index('#ifdef PS2_GS_WIDE_TEXTURE_SLOT\n/* Reserve');b=s.index('static gs_texture_slot_t texture_cache',a);c+=s[a:b]
a=h.index('typedef struct ps2_gs_texture_stats_s');b=h.index('} ps2_gs_texture_stats_t;',a)+len('} ps2_gs_texture_stats_t;');c+=h[a:b]
c+=r'''
static gs_texture_slot_t texture_cache[24];static ps2_gs_texture_stats_t texture_stats;
static int texture_cache_ready;static uint32 texture_use_serial;
static struct {uint64 before;unsigned char data[65536];uint64 after;} scratch;
#define texture_resample_pixels scratch.data
static struct {uint64 before;unsigned char data[65536];uint64 after;} vram[24];
static unsigned char pixels[65536];static int allocs,uploads,last_stride,last_width,last_height;static uint64 uploaded_hash;
static int graph_vram_allocate(int w,int h,int psm,int align){
 assert(w*h==65536&&psm==GS_PSM_8&&align==GRAPH_ALIGN_PAGE);assert(allocs<24);
#ifdef PS2_GS_WIDE_TEXTURE_SLOT
 assert(w==(allocs?256:512)&&h==(allocs?256:128));
#else
 assert(w==256&&h==256);
#endif
 return (allocs++)*65536;
}
'''
init=s[s.index('void gs_init(GS_MODE mode)\n{'):];a=init.index('for (i = 0; i < GS_TEXTURE_CACHE_SLOTS; ++i)');allocation=function(init[a:],'for (i = 0; i < GS_TEXTURE_CACHE_SLOTS; ++i)')
c+='\nstatic void allocate(void){int i;texture_cache_ready=1;'+allocation+'}\n'
c+='\n'+function(s,'static int texture_log2(')
c+='\n#ifdef PS2_GS_WIDE_TEXTURE_SLOT\n'+function(s,'static int texture_clamp_max(')+'\n#endif\n'
c+=r'''
#ifndef PS2_GS_WIDE_TEXTURE_SLOT
static int texture_slot_width(int i){return 256;}static int texture_slot_height(int i){return 256;}
static int texture_dimensions_supported(int w,int h){return w>0&&h>0&&w<=256&&h<=256;}
static int texture_slot_fits(int i,int w,int h){return texture_dimensions_supported(w,h);}
#endif
static void upload_image(uint32 address,int stride,int psm,int w,int h,void *data,int bytes){
 int i=address/65536;assert(i>=0&&i<24&&address%65536==0);assert(stride==texture_slot_width(i));
 assert(psm==GS_PSM_8&&w<=stride&&h<=texture_slot_height(i)&&bytes==w*h&&bytes<=65536);
 for(int y=0;y<h;y++)memcpy(vram[i].data+y*stride,(unsigned char*)data+y*w,w);
 uploads++;last_stride=stride;last_width=w;last_height=h;uploaded_hash=0;
 for(int j=0;j<bytes;j++)uploaded_hash=uploaded_hash*33+((unsigned char*)data)[j];
}
'''
for name in ('static const unsigned char *texture_upload_pixels(', 'int PS2_GS_TextureCacheTouch(', 'int PS2_GS_TextureCacheRefresh(', 'void PS2_GS_TextureCacheReset('):c+='\n'+function(s,name)
c+=r'''
typedef struct {
 const void *key,*lightmap_surface;const unsigned char *texture_pixels,*lightmap_samples;
 const uint32 *lightmap_staged;int texture_width,texture_height;
 int lightmap_width,lightmap_height,lightmap_dynamic,ambient_light,lightmap_scales[4],brush;
}gs_world_batch_surface_t;
static gs_world_batch_surface_t world_batch[200];static int world_batch_count;
static int lightmap_probe_texture_ready=1;
static uint32 world_lightmap_stage[8192],lightmap_rgba[1024];
static const void *lightmap_surface_key(const gs_world_batch_surface_t *p){return p->lightmap_surface;}
static void build_lightmap_probe(gs_world_batch_surface_t*p){for(int i=0;i<p->lightmap_width*p->lightmap_height;i++)lightmap_rgba[i]=i+123;}
'''
c+='\n'+function(s,'static int PS2_GS_WorldResourcePreflight(')
c+=r'''
static uint64 ad[16];static int writes;
enum{zbuf_1,test_1,texflush,texclut,tex1_1,tex0_1,clamp_1,prim};
static uint32 depth_buffer=8192,texture_clut=4096;
#define GS_WORLD_DEPTH_PSM 48
#define WORLD_BEGIN_PACKET(n) do{writes=0;assert(n==8);}while(0)
#define WORLD_DATA_AD(r,v) do{ad[r]=(v);writes++;}while(0)
#define WORLD_COMMIT_PACKET() assert(writes==8)
#define GS_SET_ZBUF(...) 0
#define GS_SET_TEST(...) 0
#define GS_SET_TEXFLUSH(...) 0
#define GS_SET_TEXCLUT(...) 0
#define GS_SET_TEX1(...) 0
#define GS_SET_TEX0(a,b,c,d,e,f,g,h,i,j,k,l) ((uint64)(b)|((uint64)(d)<<8)|((uint64)(e)<<16))
#define GS_SET_CLAMP(a,b,c,d,e,f) ((uint64)(d)|((uint64)(f)<<16)|((uint64)(a)<<32))
#define GS_PRIM(...) 0
#define PRIM_TRI 3
'''
c+='\n'+function(s,'static void set_world_base_material(')
c+=r'''
static void safe(void){assert(scratch.before==0x123456789ULL&&scratch.after==0x123456789ULL);for(int i=0;i<24;i++)assert(vram[i].before==0x123456789ULL&&vram[i].after==0x123456789ULL);}
static void reset(void){PS2_GS_TextureCacheReset();uploads=0;texture_use_serial=0;scratch.before=scratch.after=0x123456789ULL;for(int i=0;i<24;i++)vram[i].before=vram[i].after=0x123456789ULL;}
static void surface(int i,int key,int w,int h){gs_world_batch_surface_t*p=&world_batch[i];memset(p,0,sizeof(*p));p->key=(void*)(uintptr_t)(key+1);p->texture_pixels=pixels;p->texture_width=w;p->texture_height=h;p->lightmap_surface=p;p->lightmap_width=p->lightmap_height=1;}
int main(void){
 allocate();assert(texture_cache_ready&&allocs==24);reset();
 for(int i=0;i<65536;i++)pixels[i]=(i*31+i/47)%256;
 for(int w=1;w<=512;w+=17)for(int h=1;h<=256;h+=19){
  int supported=texture_dimensions_supported(w,h);reset();int slot=PS2_GS_TextureCacheTouch((void*)1,w,h,pixels);
  assert((slot>=0)==supported);
  if(slot>=0){
   assert(texture_slot_fits(slot,w,h)&&uploads==1);int uw=1<<texture_log2(w),uh=1<<texture_log2(h);
   assert(last_width==uw&&last_height==uh&&last_stride==texture_slot_width(slot));
   for(int y=0;y<uh;y++)for(int x=0;x<uw;x++)assert(vram[slot].data[y*last_stride+x]==pixels[((2*y+1)*h/(2*uh))*w+(2*x+1)*w/(2*uw)]);
   uint64 before=uploaded_hash;assert(PS2_GS_TextureCacheTouch((void*)1,w,h,pixels)==slot&&uploads==1);
   assert(PS2_GS_TextureCacheRefresh((void*)1,w,h,pixels)==slot&&uploads==2&&uploaded_hash==before);
  }else assert(!uploads);
  safe();
 }
 reset();int wide=PS2_GS_TextureCacheTouch((void*)1,288,64,pixels);
#ifdef PS2_GS_WIDE_TEXTURE_SLOT
 assert(wide==0&&last_stride==512&&last_width==512&&last_height==64);
 gs_world_batch_surface_t group={0};group.texture_width=288;group.texture_height=64;group.brush=1;
 set_world_base_material(&group,&texture_cache[0]);assert(ad[tex0_1]==(8|(9<<8)|(6<<16)));assert(ad[clamp_1]==(511|(63<<16)|(1ULL<<32)));
 // Same pointer changing dimensions migrates classes and uploads fresh data.
 int normal=PS2_GS_TextureCacheTouch((void*)1,256,256,pixels);assert(normal>0&&!texture_cache[0].key);
 assert(PS2_GS_TextureCacheTouch((void*)1,512,128,pixels)==0&&!texture_cache[normal].key);safe();
 assert(PS2_GS_TextureCacheTouch((void*)2,513,1,pixels)<0);
 assert(PS2_GS_TextureCacheTouch((void*)2,288,129,pixels)<0);
#else
 assert(wide<0&&!uploads);
#endif
 reset();texture_cache_ready=0;assert(PS2_GS_TextureCacheTouch((void*)1,16,16,pixels)<0&&!uploads);texture_cache_ready=1;
 // Full production dry schedule versus actual upload count, with interleaved
 // wide/normal keys, eviction pressure and same-key dimension changes.
 for(int pass=0;pass<6;pass++){
  reset();world_batch_count=200;
  for(int i=0;i<200;i++){
#ifdef PS2_GS_WIDE_TEXTURE_SLOT
   int w=i%3==0?288:16+(i%5)*16;int h=i%3==0?64:128;
#else
   int w=16+(i%5)*16,h=128;
#endif
   surface(i,(i*7+pass)%35,w,h);
  }
  assert(PS2_GS_WorldResourcePreflight()&&uploads==0);
  int planned=texture_stats.world_plan_texture_uploads;
  for(int i=0;i<200;i++)assert(PS2_GS_TextureCacheTouch(world_batch[i].key,world_batch[i].texture_width,world_batch[i].texture_height,pixels)>=0);
  assert(uploads==planned);safe();
 }
 reset();world_batch_count=1;surface(0,1,288,64);
#ifdef PS2_GS_WIDE_TEXTURE_SLOT
 assert(PS2_GS_WorldResourcePreflight());
#else
 assert(!PS2_GS_WorldResourcePreflight()&&texture_stats.world_preflight_reason==2);
#endif
 surface(0,1,288,129);assert(!PS2_GS_WorldResourcePreflight()&&texture_stats.world_preflight_reason==2&&texture_stats.world_preflight_width==288);
 safe();puts("PASS: production allocation footprint, cache lanes/evictions/dimension migration, resampled texels/refresh, bounded uploads/canaries, dry-preflight schedule and TEX0/CLAMP state");
}
'''
b=R/'build/tests';b.mkdir(parents=True,exist_ok=True);src=b/'wide_texture_slot.c';exe=b/'wide_texture_slot.exe';src.write_text(c)
for defines in ([],['-DPS2_GS_WIDE_TEXTURE_SLOT']):
 subprocess.run([os.environ.get('CC','gcc'),'-std=gnu17','-O2',*defines,str(src),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
# All 4 texture-cache TEX0 bindings now use slot-specific physical stride.
assert s.count('texture_slot_width((int)(slot-texture_cache)) / 64')==4
assert 'texture_slot_width(candidate)' in function(s,'int PS2_GS_TextureCacheTouch(')
assert 'texture_slot_width(slot)' in function(s,'int PS2_GS_TextureCacheRefresh(')
print('PASS: all cache bindings, cache-touch and refresh uploads use the matching physical stride')
