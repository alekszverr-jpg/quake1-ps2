"""Actual page plan, material, ST packing and streamed draw integration."""
from pathlib import Path
import os,subprocess
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1];s=(R/'source/ps2_gs.c').read_text()
c=r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include "ps2_lightmap_pages.h"
typedef unsigned int uint32;typedef uint64_t uint64;
#define PS2_GS_LIGHTMAP_PAGES
#define PS2_GS_LIGHTMAP_CACHE
#define PS2_GS_LIGHTMAP_DRAW_STREAM
#define PS2_GS_LIGHTMAP_STREAM_REUSE
#define PS2_GS_GLQUAKE_GEOMETRY_FIX
#define GS_PSM_32 0
static int world_batch_packet_active,world_pair_active;
static void flush_world_pair_packet(void){}
typedef struct {const void *key;int brush,span_count,lightmap_width,lightmap_height;const uint32 *lightmap_staged;}gs_world_batch_surface_t;
typedef struct {float lightmap_s,lightmap_t,q;}ps2_gs_screen_vertex_t;
static gs_world_batch_surface_t world_batch[800];static int world_batch_count;
static ps2_lm_page_plan_t world_lm_page_plan;
static unsigned int world_lm_page_pixels[128*128];
static int world_lm_pages_ready,world_lm_page_resident=-1;
static unsigned world_lm_page_uploads,world_lm_page_draws,world_lm_page_fallbacks;
static const uint32 *lightmap_stream_pixels;static uint32 lightmap_stream_address;
static int lightmap_stream_width,lightmap_stream_height;
static unsigned lightmap_stream_attempts,lightmap_stream_reuses;
static int lightmap_cache_ready=1,lightmap_cache_slot_count=1;
static struct {uint32 address;}lightmap_cache[1]={{8192}};
static unsigned world_colour_frame_lightmaps,uploads,draws;
static struct {unsigned pre[8],pixels[128*128],post[8];}vram;
static int pitch;static uint64 texstate,clampstate;
enum {tex0_1=1,clamp_1=2};
#define WORLD_BEGIN_PACKET(...) ((void)0)
#define WORLD_COMMIT_PACKET() ((void)0)
#define WORLD_DATA_AD(reg,value) do{if((reg)==tex0_1)texstate=(value);if((reg)==clamp_1)clampstate=(value);}while(0)
/* Erase unrelated AD arguments, but retain actual texture layout/clamp fields. */
#undef WORLD_DATA_AD
#define WORLD_DATA_AD(reg,value) WORLD_WRITE_##reg(value)
#define WORLD_WRITE_tex0_1(value) (texstate=(value))
#define WORLD_WRITE_clamp_1(value) (clampstate=(value))
#define WORLD_WRITE_zbuf_1(...) ((void)0)
#define WORLD_WRITE_test_1(...) ((void)0)
#define WORLD_WRITE_alpha_1(...) ((void)0)
#define WORLD_WRITE_texflush(...) ((void)0)
#define WORLD_WRITE_tex1_1(...) ((void)0)
#define WORLD_WRITE_prim(...) ((void)0)
#define WORLD_WRITE_rgbaq(...) ((void)0)
#define GS_SET_TEX0(addr,tbw,psm,tw,th,...) ((uint64)(tbw)|((uint64)(tw)<<8)|((uint64)(th)<<16))
#define GS_SET_CLAMP(a,b,c,d,e,f) ((uint64)(c)|((uint64)(d)<<16)|((uint64)(e)<<32)|((uint64)(f)<<48))
static uint64 pack_st(float a,float b){union{float f;uint32 u;}x={a},y={b};return (uint64)x.u|((uint64)y.u<<32);}
static int lightmap_surface_eligible(const gs_world_batch_surface_t *p){return p->lightmap_width>0&&p->lightmap_height>0;}
static void upload_image(uint32 address,int stride,int psm,int w,int h,void *data,unsigned bytes){
 world_lm_page_resident=-1;lightmap_stream_pixels=NULL;assert(bytes==w*h*4);
 if(address!=8192)return;
 assert((stride==128&&w==128&&h==128)||(stride==64&&w<=32&&h<=32));uploads++;pitch=stride;
 for(int y=0;y<h;y++)memcpy(vram.pixels+y*stride,(uint32*)data+y*w,w*4);
}
"""
for sig in ['static int texture_log2(', 'static const ps2_lm_page_rect_t *world_lightmap_page_rect(', 'static uint64 pack_world_lightmap_st(', 'static void upload_lightmap_stream(', 'static void prepare_world_lightmap_pages(']:c+=function(s,sig)+'\n'
c+=r"""
static void draw_world_surface_geometry(const gs_world_batch_surface_t*p,int lm){
 const ps2_lm_page_rect_t*r=world_lightmap_page_rect(p);assert(lm==1);draws++;
 int pw=1<<texture_log2(p->lightmap_width),ph=1<<texture_log2(p->lightmap_height);
 assert((texstate&255)==(r?2:1));assert(((texstate>>8)&255)==(r?7:texture_log2(p->lightmap_width)));
 assert(((texstate>>16)&255)==(r?7:texture_log2(p->lightmap_height)));
 assert((clampstate&65535)==(r?r->x:0));assert(((clampstate>>16)&65535)==(r?r->x:0)+p->lightmap_width-1);
 assert(((clampstate>>32)&65535)==(r?r->y:0));assert(((clampstate>>48)&65535)==(r?r->y:0)+p->lightmap_height-1);
 for(int y=0;y<p->lightmap_height;y++)for(int x=0;x<p->lightmap_width;x++){
  ps2_gs_screen_vertex_t v={(x+.5f)/pw*.013f,(y+.5f)/ph*.013f,.013f};
  uint64 packed=pack_world_lightmap_st(p,&v);union{uint32 u;float f;}a={(uint32)packed},b={(uint32)(packed>>32)};
  int ax=(int)(a.f/v.q*(r?128:pw)),ay=(int)(b.f/v.q*(r?128:ph));
  assert(ax==(r?r->x:0)+x&&ay==(r?r->y:0)+y);
  assert(vram.pixels[ay*pitch+ax]==p->lightmap_staged[y*p->lightmap_width+x]);
 }
}
"""
c+=function(s,'static void draw_lightmap_surface(')+'\n'
for sig in ['static void begin_world_batch_packets(void)','static void end_world_batch_packets(void)']:
 c+=function(s[s.index(sig+'\n{'):],sig)+'\n'
c+=r"""
int main(void){
 static unsigned payload[800][1024];
 for(int i=0;i<8;i++)vram.pre[i]=vram.post[i]=0xFACE;
 for(int frame=0;frame<40;frame++){
  world_batch_count=390;uploads=draws=world_lm_page_uploads=world_lm_page_draws=world_lm_page_fallbacks=0;
  for(int i=0;i<world_batch_count;i++){
   gs_world_batch_surface_t*p=&world_batch[i];p->key=(void*)(uintptr_t)(i%17+1);p->brush=i%37==0;p->span_count=i%41==0;
   p->lightmap_width=1+(i*7+frame)%32;p->lightmap_height=1+(i*13)%32;p->lightmap_staged=payload[i];
   for(int j=0;j<p->lightmap_width*p->lightmap_height;j++)payload[i][j]=frame*100000+i*1024+j;
  }
  prepare_world_lightmap_pages();assert(world_lm_pages_ready);begin_world_batch_packets();
  for(int root=0;root<17;root++){
   unsigned junk=0;upload_image(9000,1,0,1,1,&junk,4);
   for(int i=root;i<world_batch_count;i+=17)if(!world_batch[i].brush)draw_lightmap_surface(&world_batch[i]);
  }
  assert(world_lm_page_draws+world_lm_page_fallbacks==draws&&draws==379&&world_lm_page_fallbacks>0);
  assert(uploads==world_lm_page_uploads+world_lm_page_fallbacks&&uploads<draws/2);
  end_world_batch_packets();assert(!world_lm_pages_ready&&world_lm_page_resident==-1);
  /* Standalone calls use the unchanged fixed-slot stream. */
  unsigned fallback_before=world_lm_page_fallbacks;gs_world_batch_surface_t separate=world_batch[1];draw_lightmap_surface(&separate);assert(world_lm_page_fallbacks==fallback_before+1);
  /* A failed plan disables all page ST and uses legacy stream pixels. */
  world_batch[4].lightmap_staged=NULL;prepare_world_lightmap_pages();assert(!world_lm_pages_ready);
  draw_lightmap_surface(&world_batch[1]);assert(world_lm_page_fallbacks==fallback_before+2);
  for(int i=0;i<8;i++)assert(vram.pre[i]==0xFACE&&vram.post[i]==0xFACE);
 }
 puts("PASS:40 frames of actual group planner/draw/ST/material,390 requests, dynamic pixel refresh, conservative base-upload invalidation, end-batch/standalone/failed-plan fallback, canaries and reduced page uploads");
}
"""
c='#include "ps2_page_audit.h"\n#ifdef PS2_GS_PAGE_AUDIT\nstatic float audit_clock;float Sys_FloatTime(void){return audit_clock+=.000001f;}\n#endif\n'+c
out=R/'build/test-lightmap-page-draw' ;out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH'];exe=out/'test.exe'
results=[]
for mode,flags in [('normal',[]),('timed',['-DPS2_GS_PAGE_AUDIT','-DPS2_PAGE_AUDIT_IMPLEMENTATION']),('fast',['-DPS2_GS_LIGHTMAP_PAGES_FAST'])]:
 exe=out/(mode+'.exe')
 subprocess.run(['gcc','-std=c11','-O2','-I'+str(R/'source'),*flags,str(src),'-lm','-o',str(exe)],check=True,env=env)
 results.append(subprocess.check_output([str(exe)],env=env))
assert results[0]==results[1]==results[2]
print(results[0].decode().strip())
print('PASS: A263D page timing preserves actual planner/draw/material pixels, uploads and fallback behavior')
