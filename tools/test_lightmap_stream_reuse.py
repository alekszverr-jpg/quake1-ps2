"""Actual lightmap draw/helper: exact pixel replay and bounded invalidation."""
from pathlib import Path
import os, subprocess
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1]
s=(R/'source/ps2_gs.c').read_text()
a=s.index('/* Staged pixels remain immutable');b=s.index('\n#endif',a)
state=s[a:b]
u=function(s,'static void upload_image(')
assert 'lightmap_stream_pixels = NULL;' in u
c=r"""
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
typedef uint32_t uint32;
#define PS2_GS_LIGHTMAP_CACHE
#define PS2_GS_LIGHTMAP_DRAW_STREAM
#define PS2_GS_GLQUAKE_GEOMETRY_FIX
#define GS_PSM_32 0
#define WORLD_BEGIN_PACKET(...) ((void)0)
#define WORLD_DATA_AD(...) ((void)0)
#define WORLD_COMMIT_PACKET() ((void)0)
static int world_batch_packet_active,world_pair_active;
static int lightmap_cache_ready=1,lightmap_cache_slot_count=1;
static struct {uint32 address;}lightmap_cache[1]={{8192}};
static unsigned world_colour_frame_lightmaps,uploads;
static unsigned world_chain_joins,world_chain_qwords,world_chain_joins_last,world_chain_qwords_last;
static struct {uint32 pre[8],data[1024],post[8];}vram;
static int rw,rh; static uint32 ra;
static uint64_t trace=1469598103934665603ULL;
typedef struct {int lightmap_width,lightmap_height;const uint32 *lightmap_staged;}gs_world_batch_surface_t;
static void flush_world_pair_packet(void){}
"""+'\n#ifdef PS2_GS_LIGHTMAP_STREAM_REUSE\n'+state+'\n#endif\n'
c+=r"""
static void upload_image(uint32 address,int stride,int psm,int w,int h,void *p,unsigned bytes){
 #ifdef PS2_GS_LIGHTMAP_STREAM_REUSE
 lightmap_stream_pixels=NULL;
 #endif
 assert(w>0&&w<=32&&h>0&&h<=32&&bytes==w*h*4&&stride==64&&psm==0);
 uploads++; memcpy(vram.data,p,bytes);rw=w;rh=h;ra=address;
}
static void draw_world_surface_geometry(const gs_world_batch_surface_t*p,int lm){
 assert(lm==1&&rw==p->lightmap_width&&rh==p->lightmap_height&&ra==lightmap_cache[0].address);
 assert(!memcmp(vram.data,p->lightmap_staged,rw*rh*4));
 for(int i=0;i<rw*rh;i++)trace=(trace^vram.data[i])*1099511628211ULL;
 trace=(trace^(rw*33+rh))*1099511628211ULL;
}
"""
for sig in ['static void begin_world_batch_packets(void)', 'static void end_world_batch_packets(void)']:
 start=s.index(sig+'\n{');c+=function(s[start:],sig)+'\n'
c+='\n#ifdef PS2_GS_LIGHTMAP_STREAM_REUSE\n'+function(s,'static void upload_lightmap_stream(')+'\n#endif\n'
c+=function(s,'static void draw_lightmap_surface(')+'\n'+function(s,'void PS2_GS_WorldChainFinishFrame(')+'\n'
c+=r"""
int main(void){
 static uint32 payload[1200][1024];
 for(int i=0;i<8;i++)vram.pre[i]=vram.post[i]=0xBADCAFE;
 begin_world_batch_packets();
 for(int i=0;i<1000;i++){
  int w=1+(i/20)%32,h=1+(i/35)%32;
  for(int j=0;j<w*h;j++)payload[i][j]=j*7+(i/5)*17;
  /* Each group of five byte-identical maps uses distinct immutable pointers. */
  if(i%53==0){uint32 junk[1]={999};upload_image(9000,64,0,1,1,junk,4);}
  if(i%71==0)lightmap_cache[0].address=8192+(i&1)*4096;
  if(i%97==0){end_world_batch_packets();begin_world_batch_packets();}
  gs_world_batch_surface_t p={w,h,payload[i]};draw_lightmap_surface(&p);
 }
 end_world_batch_packets();
 unsigned saved=uploads;
 gs_world_batch_surface_t p={7,7,payload[1000]};
 draw_lightmap_surface(&p);draw_lightmap_surface(&p);assert(uploads==saved+2);
 begin_world_batch_packets();
 /* Same byte size but different shapes cannot reuse TEX layout. */
 p.lightmap_width=8;p.lightmap_height=4;draw_lightmap_surface(&p);
 saved=uploads;p.lightmap_width=4;p.lightmap_height=8;draw_lightmap_surface(&p);assert(uploads==saved+1);
 /* Difference in the final texel must upload. */
 memcpy(payload[1001],payload[1000],32*4);payload[1001][31]=12345;
 saved=uploads;p.lightmap_staged=payload[1001];draw_lightmap_surface(&p);assert(uploads==saved+1);
 /* Identical successor is a hit only within the batch. */
 memcpy(payload[1002],payload[1001],32*4);p.lightmap_staged=payload[1002];saved=uploads;draw_lightmap_surface(&p);
 #ifdef PS2_GS_LIGHTMAP_STREAM_REUSE
 assert(uploads==saved&&lightmap_stream_reuses>600);
 unsigned reuse=lightmap_stream_reuses,attempts=lightmap_stream_attempts;
 PS2_GS_WorldChainFinishFrame();unsigned r,n;PS2_GS_LightmapStreamStats(&r,&n);
 assert(r==reuse&&n==attempts&&!lightmap_stream_reuses&&!lightmap_stream_attempts);
 PS2_GS_WorldChainFinishFrame();PS2_GS_LightmapStreamStats(&r,&n);assert(r==0&&n==0);
 #else
 assert(uploads==saved+1);
 #endif
 end_world_batch_packets();
 p.lightmap_staged=NULL;saved=uploads;draw_lightmap_surface(&p);assert(uploads==saved);
 for(int i=0;i<8;i++)assert(vram.pre[i]==0xBADCAFE&&vram.post[i]==0xBADCAFE);
 printf("%llu %u\n",(unsigned long long)trace,uploads);
}
"""
c = '#include "ps2_lightmap_audit.h"\n' + c
out=R/'build/test-lightmap-stream-reuse' ;out.mkdir(parents=True,exist_ok=True);(out/'test.c').write_text(c)
cc=Path('C:/msys64/mingw64/bin/gcc.exe');env=os.environ.copy();env['PATH']=str(cc.parent)+os.pathsep+env['PATH']
results=[]
for flags,label in [([], 'legacy'),(['-DPS2_GS_LIGHTMAP_STREAM_REUSE'],'reuse'), (['-DPS2_GS_LIGHTMAP_STREAM_REUSE','-DPS2_GS_LIGHTMAP_CONTENT_AUDIT','-DPS2_LIGHTMAP_AUDIT_IMPLEMENTATION'],'audit')]:
 exe=out/(label+'.exe');subprocess.run([str(cc),'-O2','-std=c11','-I'+str(R/'source'),*flags,str(out/'test.c'),'-o',str(exe)],check=True,env=env)
 results.append(subprocess.check_output([str(exe)],env=env,text=True).split())
assert results[2]==results[1]
assert results[0][0]==results[1][0] and int(results[1][1])<int(results[0][1])
print('PASS: actual draw/helper, 1000 immutable surfaces, exact per-draw pixels; dimension/address/payload/upload/batch invalidation; counters and canaries; synthetic uploads',results[0][1], '->',results[1][1])
