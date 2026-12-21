"""Execute production coverage marker packet; verify scope and depth preservation."""
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function
ROOT=Path(__file__).resolve().parents[1]
helper=function((ROOT/'source/ps2_gs.c').read_text(),'static void draw_coverage_background')
c=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
typedef uint64_t uint64;
static int mode,writes; static uint64 values[7];static int regs[7];
static int depth_buffer;
static int PS2_GS_WorldDebugMode(void){return mode;}
enum{xyoffset_1,test_1,zbuf_1,prim,rgbaq,xyz2};
#define GS_WORLD_DEPTH_PSM 0
#define PRIM_SPRITE 6
#define BEGIN_GS_PACKET(...) ((void)0)
#define SEND_GS_PACKET(...) ((void)0)
#define GIF_TAG_AD(buf,n,...) assert(n==7)
#define GIF_DATA_AD(buf,reg,v) do{assert(writes<7);regs[writes]=reg;values[writes++]=(v);}while(0)
#define GS_XYOFFSET(x,y) ((uint64)(x)|((uint64)(y)<<32))
#define GS_SET_TEST(a,b,c,d,e,f,g,h) ((uint64)(g)|((uint64)(h)<<1))
#define GS_SET_ZBUF(a,b,c) c
#define GS_PRIM(a,b,c,d,e,f,g,h,i) ((uint64)(a)|((uint64)(c)<<8))
#define GS_RGBAQ(r,g,b,a,q) ((uint64)(r)|((uint64)(g)<<8)|((uint64)(b)<<16)|((uint64)(a)<<24))
#define GS_XYZ2(x,y,z) ((uint64)(x)|((uint64)(y)<<16)|((uint64)(z)<<32))
'''+helper+r'''
int main(void){
 for(mode=0;mode<5;mode++){
  writes=0;draw_coverage_background(640,176);
  if(mode!=2&&mode!=3){assert(!writes);continue;}
  assert(writes==7&&regs[2]==zbuf_1&&values[2]==1); /* no depth writes */
  assert(values[1]==0&&values[3]==PRIM_SPRITE); /* no depth test or texture */
  assert(values[4]==GS_RGBAQ(255,0,255,128,0));
  assert(values[5]==0&&values[6]==GS_XYZ2(640*16,176*16,0)); /* HUD excluded */
 }
 mode=2;writes=0;draw_coverage_background(0,176);assert(!writes);
 puts("PASS: production coverage marker is limited to LIGHTMAP/NO-GUN and scene bounds; normal modes and depth unchanged");
}
'''
out=ROOT/'build/test-coverage-probe';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
cc=Path('C:/msys64/mingw64/bin/gcc.exe');env=os.environ.copy();env['PATH']=str(cc.parent)+os.pathsep+env['PATH'];exe=out/'test.exe'
subprocess.run([str(cc),'-std=c99','-O2',str(src),'-o',str(exe)],check=True,env=env);subprocess.run([str(exe)],check=True,env=env)
