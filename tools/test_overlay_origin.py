"""Run actual screen-space helpers after a water/world XYOFFSET of 2048."""
import os, subprocess
from pathlib import Path
from test_viewmodel_full_capture import function
ROOT=Path(__file__).resolve().parents[1]
gs=(ROOT/'source/ps2_gs.c').read_text()
helpers='\n'.join(function(gs,s) for s in ['static void clear_world_depth(void)', 'static void clear_framebuffer_alpha(void)', 'static void draw_indexed_overlay('])
c=r'''
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
typedef uint64_t uint64;
typedef uint32_t uint32;
typedef uint16_t uint16;
static int writes,expected,ox,oy,kicks,sprites;
static int frame_buffer[2],draw_buffer,frame_width=640,frame_psm,depth_buffer,max_x=639,max_y=223;
static int alias_texture_clut_ready=1,alias_texture,alias_texture_clut;
static unsigned char alias_texture_upload_data[512*256];
enum{frame_1,xyoffset_1,zbuf_1,test_1,prim,rgbaq,xyz2,scissor_1,texflush,texclut,tex1_1,tex0_1,clamp_1};
#define GS_WORLD_DEPTH_PSM 0
#define GS_ALIAS_TEXTURE_WIDTH 512
#define GS_PSM_8 19
#define GS_PSM_32 0
#define PRIM_SPRITE 6
#define BEGIN_GS_PACKET(...) do{writes=0;}while(0)
#define GIF_TAG_AD(buf,n,...) do{expected=n;}while(0)
#define SEND_GS_PACKET(...) assert(writes==expected)
static void record(int reg,uint64 value){
 ++writes;
 if(reg==xyoffset_1){ox=value&65535;oy=(value>>32)&65535;}
 if(reg==xyz2){
#ifdef PS2_GS_OVERLAY_ORIGIN_FIX
  assert(ox==0&&oy==0);
#else
  assert(ox==32768&&oy==32768);
#endif
  ++kicks;
 }
}
#define GIF_DATA_AD(buf,reg,value) record(reg,value)
#define GS_FRAME(...) 0
#define GS_SET_ZBUF(...) 0
#define GS_SET_TEST(...) 0
#define GS_PRIM(...) 0
#define GS_RGBAQ(...) 0
#define GS_SCISSOR(...) 0
#define GS_SET_TEXFLUSH(...) 0
#define GS_SET_TEXCLUT(...) 0
#define GS_SET_TEX1(...) 0
#define GS_SET_TEX0(...) 0
#define GS_SET_CLAMP(...) 0
#define GS_XYOFFSET(x,y) ((uint64)(x)|((uint64)(y)<<32))
#define GS_XYZ2(x,y,z) ((uint64)(x)|((uint64)(y)<<16)|((uint64)(z)<<32))
static void upload_image(int a,int b,int c,int w,int h,const void*p,int n){}
static void draw_indexed_sprite(int u,int v,int w,int h,int x,int y,int x2,int y2){
#ifdef PS2_GS_OVERLAY_ORIGIN_FIX
 assert(ox==0&&oy==0);
#else
 assert(ox==32768&&oy==32768);
#endif
 assert(x>=0&&x2<=640&&y2<=224);sprites++;
 /* The real helper emits four AD writes; verify enclosing packet count. */
 writes+=4;
}
'''+helpers+r'''
int main(void){
 unsigned char image[640*224];memset(image,255,sizeof(image));
 ox=oy=32768;clear_world_depth();assert(kicks==2);
 ox=oy=32768;clear_framebuffer_alpha();assert(kicks==4);
 ox=oy=32768;draw_indexed_overlay(640,224,image,0);assert(sprites==2);
 ox=oy=32768;draw_indexed_overlay(640,224,image,0xffffff);assert(sprites==4);
 puts("PASS: screen-space clear/overlay packets validated after inherited water origin");
}
'''
out=ROOT/'build/test-overlay-origin';out.mkdir(parents=True,exist_ok=True)
src=out/'test.c';src.write_text(c)
cc=Path('C:/msys64/mingw64/bin/gcc.exe');env=os.environ.copy();env['PATH']=str(cc.parent)+os.pathsep+env['PATH']
for fixed in [False,True]:
 exe=out/('fixed.exe' if fixed else 'baseline.exe')
 subprocess.run([str(cc),'-std=c99','-O2',*(['-DPS2_GS_OVERLAY_ORIGIN_FIX'] if fixed else []),str(src),'-o',str(exe)],check=True,env=env)
 subprocess.run([str(exe)],check=True,env=env)
