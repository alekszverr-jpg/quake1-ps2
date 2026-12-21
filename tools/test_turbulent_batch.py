"""Compare actual old/new strip command streams, excluding GIF packet headers."""
from pathlib import Path
import os, subprocess
from test_viewmodel_full_capture import function
root = Path(__file__).resolve().parents[1]
gs = (root/'source/ps2_gs.c').read_text()
loop = function(gs, 'for (triangle = 0; triangle < surface->span_count; )')
c = r'''
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#define GS_DMA_PACKET_ITEMS 256
typedef struct {unsigned short x,y;float s,t,q,lightmap_s,lightmap_t;} ps2_gs_screen_vertex_t;
static struct {int x,y,count;} turbulent_spans[8192];
static uint64_t hash; static int writes,expected,packets,total;
static uint32_t bits(float f) {union {float f;uint32_t u;} a; a.f=f;return a.u;}
static uint64_t pack_st(float s,float t) {return bits(s)|((uint64_t)bits(t)<<32);}
static uint64_t pack_rgbaq(float q) {return ((uint64_t)bits(q)<<32)|0x80808080u;}
static uint32_t world_depth(float q) {return (uint32_t)(q*10000000);}
#define GS_XYZ2(x,y,z) ((uint64_t)(x)|((uint64_t)(y)<<16)|((uint64_t)(z)<<32))
enum {st,rgbaq,xyz2};
#define BEGIN_GS_PACKET(n) do {writes=0;} while(0)
#define GIF_TAG_AD(n,count,e,p,r,f) do {expected=(count);assert(expected<=GS_DMA_PACKET_ITEMS);} while(0)
#define GIF_DATA_AD(n,reg,value) do {uint64_t a=(value);hash=(hash^(reg))*1099511628211ULL;hash=(hash^a)*1099511628211ULL;writes++;assert(writes<=expected);} while(0)
#define SEND_GS_PACKET(n) do {assert(writes==expected);packets++;total+=writes;} while(0)
''' + function(gs, 'static void turbulent_span_vertices(')
c += 'static void draw(int first,int count) {int triangle; struct {int span_first,span_count;float planes[9];} data={first,count,{.02f,.00001f,.00002f,1.2f,.0004f,-.0003f,-.7f,.0005f,.0006f}}, *surface=&data;\n'+loop+'\n}\n'
c += r'''
int main(void) {
 int cases[]={0,1,13,14,15,27,28,29,224,4096,8192};
 for(int i=0;i<8192;i++) {turbulent_spans[i].x=i%600;turbulent_spans[i].y=i%224;turbulent_spans[i].count=1+i%40;}
 for(unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);i++) {
  int n=cases[i];hash=1469598103934665603ULL;packets=total=0;draw(0,n);
  assert(total==18*n);
#ifdef PS2_GS_TURBULENT_BATCH
  assert(packets==(n+13)/14);
#else
  assert(packets==n);
#endif
  printf("%d %llu\n",n,(unsigned long long)hash);
 }
 /* Separate surface calls must flush partial packets before texture changes. */
 hash=1469598103934665603ULL;packets=total=0;draw(0,15);draw(15,13);
#ifdef PS2_GS_TURBULENT_BATCH
 assert(packets==3);
#else
 assert(packets==28);
#endif
 printf("surfaces %llu\n",(unsigned long long)hash);
}
'''
out=root/'build/test-turbulent-batch';out.mkdir(parents=True,exist_ok=True)
(out/'test.c').write_text(c)
cc=Path('C:/msys64/mingw64/bin/gcc.exe');env=os.environ.copy();env['PATH']=str(cc.parent)+os.pathsep+env['PATH']
results=[]
for batch in [False,True]:
    exe=out/('batch.exe' if batch else 'single.exe')
    flags=['-DPS2_GS_TURBULENT_BATCH'] if batch else []
    subprocess.run([str(cc),'-std=c99','-O2',*flags,str(out/'test.c'),'-o',str(exe)],check=True,env=env)
    results.append(subprocess.check_output([str(exe)],env=env))
assert results[0]==results[1]
print('PASS: identical geometry command streams, 0..8192 strips, packet bounds and surface boundaries')
