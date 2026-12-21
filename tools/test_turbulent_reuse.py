"""Execute the actual generation/conversion/upload block against an uncached oracle."""
from pathlib import Path
import os, subprocess
from test_viewmodel_full_capture import function
root=Path(__file__).resolve().parents[1]
gs=(root/'source/ps2_gs.c').read_text()
draw=function(gs,'static void PS2_GS_TurbulentDirectDraw(void)')
block=draw[draw.index('\t\tint triangle;'):draw.index('\t\tGP_STAGE(GP_WATER_DRAW);')]
typ=gs[gs.index('typedef struct {\n\tconst unsigned char *keys[2];'):gs.index('static int turbulent_tile_slot')]
c=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint32_t uint32;
#define PS2_GS_TURBULENT_REUSE
#define PS2_GS_TURBULENT_RGBA_TEXTURE
#define GS_PSM_32 0
#define GP_STAGE(x) ((void)0)
static unsigned char turbulent_tile[128*128];
static uint32 turbulent_rgba_tile[128*128],turbulent_rgba_spare[128*128],texture_clut_data[256],vram[128*128];
static int phase,generated,uploads,turbulent_texture;
static void R_GenTurbTile(unsigned char *p,void *out) {
 unsigned char *d=out;generated++;
 for(int i=0;i<128*128;i++) d[i]=(p[0]+i+phase)&255;
}
static void upload_image(int dest,int stride,int psm,int w,int h,void *p,unsigned bytes) {
 assert(stride==128 && w==128 && h==128 && bytes==sizeof(vram));
 memcpy(vram,p,bytes);uploads++;
}
''' + typ + function(gs,'static int turbulent_tile_slot(')
c+='\nstatic void frame(const int *seq,int n,int expected_gen,int expected_upload) {\n'
c+='turbulent_tile_cache_t cache={{NULL,NULL},0,-1}; unsigned char pixels[3]={17,39,84};generated=uploads=0;\n'
c+='for(int j=0;j<n;j++){struct {const unsigned char *base_pixels;} data={&pixels[seq[j]]},*surface=&data;\n'+block
c+=r'''
 for(int i=0;i<128*128;i++) {
  int k=(surface->base_pixels[0]+i+phase)&255;
  int sw=(k&~0x18)|((k&8)<<1)|((k&16)>>1);
  assert(vram[i]==texture_clut_data[sw]);
 }
 }
 assert(generated==expected_gen && uploads==expected_upload);
}
int main(void) {
 int a[]={0,0,0,0},b[]={0,1,0,1,1,0},c[]={0,1,2,0,1,2};
 for(phase=0;phase<128;phase++) {
  for(int i=0;i<256;i++) texture_clut_data[i]=0x80000000u+i*7919+phase*47;
  frame(a,4,1,1);frame(b,6,2,5);frame(c,6,6,6);frame(a,0,0,0);
 }
 puts("PASS: actual cache/upload block matches uncached pixels; repeats, alternating textures, eviction, 128 phases/palettes");
}
'''
out=root/'build/test-turbulent-reuse';out.mkdir(parents=True,exist_ok=True)
(out/'test.c').write_text(c)
cc=Path('C:/msys64/mingw64/bin/gcc.exe');env=os.environ.copy();env['PATH']=str(cc.parent)+os.pathsep+env['PATH']
subprocess.run([str(cc),'-std=c99','-O2',str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env)
subprocess.run([str(out/'test.exe')],check=True,env=env)
