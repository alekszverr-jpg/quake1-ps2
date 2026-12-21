"""Execute actual pair/material functions against a small depth/blend model."""
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / 'source/ps2_gs.c').read_text()
HARNESS = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
typedef struct {int brush,texture_width,texture_height;float depth,brightness;} gs_world_batch_surface_t;
typedef struct {unsigned address;} gs_texture_slot_t;
enum {zbuf_1,test_1,texflush,texclut,tex1_1,tex0_1,clamp_1,prim};
static int zmask,ztest,filter,blend,wrap,base_calls,lm_calls,colour_mask;
static unsigned bound_texture,depth_buffer,texture_clut;
static float depth,pixel;
#define GS_WORLD_DEPTH_PSM 0
#define GS_TEXTURE_SLOT_WIDTH 256
#define GS_PSM_8 19
#define GS_PSM_32 0
#define PRIM_TRI 3
#define BEGIN_GS_PACKET(...) do{}while(0)
#define SEND_GS_PACKET(...) do{}while(0)
#define WORLD_SEND_GS_PACKET() SEND_GS_PACKET(gs_dma_buf)
#define GIF_TAG_AD(...) do{}while(0)
#define GIF_DATA_AD(buf,reg,val) emit(reg,val)
#define GS_SET_ZBUF(a,b,c) (c)
#define GS_SET_TEST(a,b,c,d,e,f,g,h) (h)
#define GS_SET_TEXFLUSH(...) 0
#define GS_SET_TEXCLUT(...) 0
#define GS_SET_TEX1(a,b,c,d,e,f,g) (c)
#define GS_SET_TEX0(a,b,c,d,e,f,g,h,i,j,k,l) (a)
#define GS_SET_CLAMP(a,b,c,d,e,f) (a)
#define GS_PRIM(a,b,c,d,e,f,g,h,i) (e)
static int texture_log2(int v){int i=0;while((1<<i)<v)i++;return i;}
static void emit(int r,unsigned v){
 switch(r){case zbuf_1:zmask=v;break;case test_1:ztest=v;break;
 case tex1_1:filter=v;break;case tex0_1:bound_texture=v;break;
 case clamp_1:wrap=v;break;case prim:blend=v;break;}
}
static int lightmap_surface_eligible(const gs_world_batch_surface_t*s){(void)s;return 1;}
static void draw_world_batch_surface(const gs_world_batch_surface_t*s){
 assert(zmask==0&&ztest==2&&filter==0&&blend==0);
 assert(wrap==(s->brush?1:0));base_calls++;
 if(s->depth>=depth){depth=s->depth;if(!colour_mask)pixel=100;}
}
static void draw_lightmap_surface(const gs_world_batch_surface_t*s){
 zmask=1;filter=1;blend=1;wrap=2;bound_texture=999;lm_calls++;
 if(s->depth>=depth&&!colour_mask)pixel*=s->brightness;
}
/* FUNCTIONS */
static void near(float a,float b){assert(fabsf(a-b)<.001f);}
int main(void){
 gs_texture_slot_t slot={640},other={1280};
 gs_world_batch_surface_t a={0,128,64,10,.5f},b={0,128,64,10,.8f},far={0,128,64,5,.2f};
 pixel=100;draw_lightmap_surface(&a);draw_lightmap_surface(&b);near(pixel,40);
 depth=0;pixel=0;lm_calls=base_calls=0;
 draw_world_surface_pair(&a,&a,&slot,1);near(pixel,50);
 draw_world_surface_pair(&b,&b,&slot,1);near(pixel,80);
 draw_world_surface_pair(&far,&far,&other,1);near(pixel,80);near(depth,10);
 assert(base_calls==3&&lm_calls==3);
 b.brush=1;b.depth=11;draw_world_surface_pair(&b,&b,&other,1);
 near(pixel,100);assert(lm_calls==3&&bound_texture==(other.address>>6));
 b.brush=0;b.depth=12;colour_mask=1;
 draw_world_surface_pair(&b,&b,&slot,0);near(pixel,100);near(depth,12);
 assert(lm_calls==3&&zmask==0&&bound_texture==(slot.address>>6));
 puts("PASS: coplanar overwrite prevents cumulative shading; hidden faces, brushes, depth-only and GS state restoration");
}
'''
funcs = '\n'.join(function(source, signature) for signature in
                  ('static void set_world_base_material', 'static void draw_world_surface_pair'))
out = ROOT / 'build/test-glquake-pairs'
out.mkdir(parents=True, exist_ok=True)
cfile = out / 'test.c'
cfile.write_text(HARNESS.replace('/* FUNCTIONS */', funcs))
cc = Path('C:/msys64/mingw64/bin/gcc.exe')
env = os.environ.copy()
env['PATH'] = str(cc.parent) + os.pathsep + env['PATH']
exe = out / 'test.exe'
subprocess.run([str(cc), '-std=c99', '-O2', str(cfile), '-o', str(exe)], env=env, check=True)
subprocess.run([str(exe)], env=env, check=True)
