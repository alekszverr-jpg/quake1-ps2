"""Compare production dispatch traces with and without the texture group index."""
from pathlib import Path
import os, subprocess
from test_viewmodel_full_capture import function
ROOT=Path(__file__).resolve().parents[1]
s=(ROOT/'source/ps2_gs.c').read_text()
index=s[s.index('#define GS_WORLD_GROUP_HASH_SIZE'):s.index('\n#endif\n#ifdef PS2_GS_WORLD_SURFACE_CACHE',s.index('#define GS_WORLD_GROUP_HASH_SIZE'))]
draw=s[s.index('static void draw_world_batch(void)'):s.index('void gs_set_viewmodel_overlay')]
start=draw.index('    #ifdef PS2_GS_WORLD_CACHE_PROTECT\n    begin_world_cache_policy(draw_colour);')
end=draw.index('\n\t#endif\n\t#ifdef PS2_GS_WORLD_COLOR_COMPARE\n\tif (draw_colour)',start)
loop=draw[start:end]
c=r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#define PS2_GS_WORLD_BATCH_MAX_SURFACES 800
#define PS2_GS_WORLD_COLOR_COMPARE
#define PS2_GS_GLQUAKE_WORLD
#define PS2_GS_GLQUAKE_PAIRED_PASSES
typedef struct {const void *key; int texture_width,texture_height; const unsigned char *texture_pixels; int brush,depth_safe,id;} gs_world_batch_surface_t;
typedef struct {int id;} gs_texture_slot_t;
static gs_world_batch_surface_t world_batch[800];
static int world_batch_count,draw_colour;
static gs_texture_slot_t texture_cache[1];
static uint64_t hash=1469598103934665603ULL;
static int seen[800];
static void event(int v){hash=(hash^(unsigned)v)*1099511628211ULL;}
static int touch(const void*k,int w,int h,const unsigned char*p,int refresh){event(1000+refresh);event((int)(uintptr_t)k);event(w);event(h);event((int)(uintptr_t)p);return ((uintptr_t)k%13==0)?-1:0;}
#define PS2_GS_TextureCacheTouch(k,w,h,p) touch(k,w,h,p,0)
#define PS2_GS_TextureCacheRefresh(k,w,h,p) touch(k,w,h,p,1)
static void draw_world_surface_pair(const gs_world_batch_surface_t*s,const gs_world_batch_surface_t*g,const gs_texture_slot_t*t,int colour){assert(!seen[s->id]++);event(s->id);event(g->id);event(colour);event(s->brush);event(s->depth_safe);}
'''+ '\n#ifdef PS2_GS_WORLD_GROUP_INDEX\n'+index+'\n#endif\n'+r'''
static void dispatch(void){int group_index;
#ifdef PS2_GS_WORLD_GROUP_INDEX
int group_cursor;
#endif
'''+loop+r'''
}
static uint32_t seed=123;
static unsigned rnd(void){seed=seed*1664525u+1013904223u;return seed;}
int main(void){
 for(int test=0;test<400;test++){
  world_batch_count=test<3?test:(test==3?800:rnd()%801);
  for(int i=0;i<world_batch_count;i++){
   /* Repeated keys, distinct keys, deliberately identical hash buckets,
      null keys, mixed brush/depth eligibility and failed texture admission. */
   uintptr_t k=test%4==0?(uintptr_t)i*16:test%4==1?(rnd()%23)*16:test%4==2?(uintptr_t)i*1048576:rnd()%1500;
   world_batch[i]=(gs_world_batch_surface_t){(void*)k,32+(i%4),64,(void*)(uintptr_t)(i+1),rnd()%2,rnd()%2,i};
  }
  for(draw_colour=0;draw_colour<=1;draw_colour++) {memset(seen,0,sizeof(seen));dispatch();}
 }
 printf("%llu\n",(unsigned long long)hash);
}
'''
out=ROOT/'build/test-world-group-index';out.mkdir(parents=True,exist_ok=True)
src=out/'test.c';src.write_text(c)
cc=Path('C:/msys64/mingw64/bin/gcc.exe');env=os.environ.copy();env['PATH']=str(cc.parent)+os.pathsep+env['PATH']
results=[]
for mode in ('old','indexed'):
 exe=out/f'{mode}.exe';args=[str(cc),'-std=c99','-O2','-Wall','-Werror',str(src),'-o',str(exe)]
 if mode=='indexed':args.append('-DPS2_GS_WORLD_GROUP_INDEX')
 subprocess.run(args,env=env,check=True)
 results.append(subprocess.check_output([str(exe)],env=env))
assert results[0]==results[1],results
print('PASS: 800 production dispatch scenarios; identical refresh/touch, group representatives, ordered surface/paired-pass traces, collisions, full queue, repeated frames, admission failures')

