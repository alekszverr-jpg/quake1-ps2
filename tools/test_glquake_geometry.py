"""Compare actual base/lightmap packet geometry for the dilated BSP path."""
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / 'source/ps2_gs.c').read_text()
geometry = function(source, 'static void draw_world_surface_geometry')
geometry = 'static void draw_world_surface_geometry(const gs_world_batch_surface_t *surface, int lightmap)\n' + geometry[geometry.index('{'):]
lighting = function(source, 'static void draw_lightmap_surface')
HARNESS = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
typedef uint16_t uint16;typedef uint32_t uint32;typedef uint64_t uint64;
#define PS2_GS_GLQUAKE_WORLD
#define PS2_GS_GLQUAKE_GEOMETRY_FIX
#define PS2_GS_WORLD_COVERAGE_DILATE
#define PS2_GS_WORLD_COVERAGE_DILATE_FULL
#define PS2_GS_BRUSH_SPAN_CLIP
#define PS2_GS_WORLD_COLOR_COMPARE
#define PS2_GS_WORLD_PROBE_MAX_VERTS 16
#define GS_PSM_32 0
typedef struct {uint16 x,y;float s,t,q,lightmap_s,lightmap_t;} ps2_gs_screen_vertex_t;
typedef struct {int vertex_count,brush,span_count,atlas_x,atlas_y,atlas_source_width,atlas_source_height;
 int lightmap_width,lightmap_height;ps2_gs_screen_vertex_t vertices[16];const uint32 *lightmap_staged;} gs_world_batch_surface_t;
static struct {int world_drawn,world_triangles;} texture_stats;
static int span_pass,span_calls,world_colour_frame_lightmaps;
static uint32 depth_buffer,lightmap_probe_texture=64;
static uint32 lightmap_rgba[1024];
static uint32 staged_pixels[1024];
static int lightmap_cache_ready=1,lightmap_cache_slot_count=1;
static struct {uint32 address;} lightmap_cache[1]={{64}};
enum {st,rgbaq,xyz2,clamp_1,zbuf_1,test_1,alpha_1,texflush,tex1_1,tex0_1,prim};
static uint64 xyz[128],coords[128],qs[128];static int kicks;
static uint64 pending_st,pending_q,clamp;static int writes_mask;
static uint64 bits(float v) {union{float f;uint32 u;}b;b.f=v;return b.u;}
static uint64 pack_st(float s,float t) {return bits(s)|(bits(t)<<32);}
static uint64 pack_rgbaq(float q) {return bits(q);}
static uint64 pack_world_base_rgbaq(const ps2_gs_screen_vertex_t *v){return pack_rgbaq(v->q);}
static uint32 world_depth(float q){return (uint32)(q*100000000.0f);}
static uint32 world_surface_depth(const gs_world_batch_surface_t *s,float q){(void)s;return world_depth(q);}
static void emit(int reg,uint64 value){
 if(reg==st)pending_st=value;
 if(reg==rgbaq)pending_q=value;
 if(reg==xyz2){assert(kicks<128);xyz[kicks]=value;coords[kicks]=pending_st;qs[kicks++]=pending_q;}
 if(reg==clamp_1)clamp=value;
 if(reg==zbuf_1)writes_mask=value;
}
#define BEGIN_GS_PACKET(...) do{}while(0)
#define SEND_GS_PACKET(...) do{}while(0)
#define WORLD_SEND_GS_PACKET() SEND_GS_PACKET(gs_dma_buf)
#define GIF_TAG_AD(...) do{}while(0)
#define GIF_DATA_AD(buf,reg,val) emit(reg,val)
#define WORLD_BEGIN_PACKET(writes) do {BEGIN_GS_PACKET(gs_dma_buf); GIF_TAG_AD(gs_dma_buf,writes,1,0,0,0);}while(0)
#define WORLD_DATA_AD(reg,val) GIF_DATA_AD(gs_dma_buf,reg,val)
#define WORLD_COMMIT_PACKET() WORLD_SEND_GS_PACKET()
#define GS_XYZ2(x,y,z) ((uint64)(x)|((uint64)(y)<<16)|((uint64)(z)<<32))
#define GS_SET_ZBUF(a,b,c) (c)
#define GS_SET_TEST(...) 0
#define GS_ALPHA(...) 0
#define GS_SET_TEXFLUSH(...) 0
#define GS_SET_TEX1(...) 0
#define GS_SET_TEX0(...) 0
#define GS_SET_CLAMP(a,b,c,d,e,f) ((uint64)(a)|((uint64)(b)<<2)|((uint64)(d)<<16)|((uint64)(f)<<32))
#define GS_PRIM(...) 0
#define GS_RGBAQ(...) 0
static void draw_brush_span_fragments(const gs_world_batch_surface_t *s,int pass){(void)s;span_pass=pass;span_calls++;}
static void build_lightmap_probe(const gs_world_batch_surface_t *s){(void)s;}
static uint32 lightmap_cache_touch(const gs_world_batch_surface_t *s){(void)s;return 64;}
static void upload_image(uint32 a,uint32 b,uint32 c,int w,int h,void*d,uint32 n){
#ifdef PS2_GS_LIGHTMAP_DRAW_STREAM
 assert(a==64&&b==64&&w==7&&h==9&&d==staged_pixels&&n==7*9*4);
#else
 (void)a;(void)b;(void)c;(void)w;(void)h;(void)d;(void)n;
#endif
}
/* GEOMETRY */
/* LIGHTING */
int main(void){
 for(int trial=0;trial<1500;trial++){
  gs_world_batch_surface_t s={0};s.vertex_count=4;s.lightmap_width=7;s.lightmap_height=9;
  s.lightmap_staged=staged_pixels;
  int x=32800+trial%17,y=33000+trial%23;
  int dx[4]={0,390,470,30},dy[4]={0,30,430,380};
  for(int i=0;i<4;i++)s.vertices[i]=(ps2_gs_screen_vertex_t){x+dx[i],y+dy[i],.1f+i,.2f+i,.004f+.0003f*i,.03f+i,.07f+i};
  kicks=0;texture_stats.world_drawn=texture_stats.world_triangles=world_colour_frame_lightmaps=0;
  draw_world_surface_geometry(&s,0);assert(kicks==6);
  uint64 saved_xyz[6],saved_q[6];
  for(int i=0;i<6;i++){saved_xyz[i]=xyz[i];saved_q[i]=qs[i];}
#ifdef PS2_GS_GLQUAKE_EXACT_COVERAGE
  int base_index[6]={0,1,2,0,2,3};
  for(int i=0;i<6;i++)assert(xyz[i]==GS_XYZ2(s.vertices[base_index[i]].x,s.vertices[base_index[i]].y,world_depth(s.vertices[base_index[i]].q)));
#else
  assert((uint16)xyz[0]!=s.vertices[0].x || (uint16)(xyz[0]>>16)!=s.vertices[0].y);
#endif
  kicks=0;draw_lightmap_surface(&s);assert(kicks==6);
  int index[6]={0,1,2,0,2,3};
  for(int i=0;i<6;i++){
   assert(xyz[i]==saved_xyz[i] && qs[i]==saved_q[i]);
   assert(coords[i]==pack_st(s.vertices[index[i]].lightmap_s,s.vertices[index[i]].lightmap_t));
  }
  assert(texture_stats.world_drawn==1 && texture_stats.world_triangles==2);
  assert(world_colour_frame_lightmaps==1 && writes_mask==1);
  assert(clamp==GS_SET_CLAMP(2,2,0,6,0,8));
  s.span_count=2;span_calls=0;draw_world_surface_geometry(&s,0);assert(span_calls==1&&span_pass==0);
  draw_lightmap_surface(&s);assert(span_calls==2&&span_pass==1);
  assert(texture_stats.world_drawn==2 && world_colour_frame_lightmaps==2);
#ifdef PS2_GS_LIGHTMAP_DRAW_STREAM
  s.lightmap_staged=NULL;draw_lightmap_surface(&s);assert(world_colour_frame_lightmaps==2&&span_calls==2);
#endif
 }
 puts("PASS: 1500 dilated polygons replay identical XY/Z/Q; lightmap ST, NPOT region clamp, Z mask and span/counter routing");
}
'''
out = ROOT / 'build/test-glquake-geometry'
out.mkdir(parents=True, exist_ok=True)
cfile = out / 'test.c'
cfile.write_text(HARNESS.replace('/* GEOMETRY */', geometry).replace('/* LIGHTING */', lighting))
cc = Path('C:/msys64/mingw64/bin/gcc.exe')
env = os.environ.copy()
env['PATH'] = str(cc.parent) + os.pathsep + env['PATH']
for exact in (False, True):
    for mode in ('probe', 'cache', 'stream'):
        exe = out / (('exact-' if exact else 'dilated-') + mode + '.exe')
        flags = ['-DPS2_GS_LIGHTMAP_CACHE'] if mode != 'probe' else []
        if mode == 'stream':
            flags.append('-DPS2_GS_LIGHTMAP_DRAW_STREAM')
        if exact:
            flags.append('-DPS2_GS_GLQUAKE_EXACT_COVERAGE')
        subprocess.run([str(cc), '-std=c99', '-O2', *flags, str(cfile), '-o', str(exe)], env=env, check=True)
        subprocess.run([str(exe)], env=env, check=True)
