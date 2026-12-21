"""Replay production coalescer/pair dispatch; compare every AD write and upload barrier."""
import os,subprocess
from pathlib import Path
from test_viewmodel_full_capture import function
from test_viewmodel_packet_batch import macro
ROOT=Path(__file__).resolve().parents[1]
s=(ROOT/'source/ps2_gs.c').read_text();h=(ROOT/'source/ps2_gs.h').read_text()
macros='\n'.join(macro(h,n) for n in ['DECLARE_GS_PACKET','BEGIN_GS_PACKET','GIF_TAG','GIF_TAG_AD','GIF_DATA_AD'])
funcs='\n'.join(function(s,n) for n in ['static void flush_world_pair_packet(void)','static void send_world_pair_packet(void)'])
pair=function(s,'static void draw_world_surface_pair(')
c=r'''
#include <stdint.h>
#include <assert.h>
#include <string.h>
#include <stdio.h>
typedef uint64_t uint64;
#define PS2_GS_WORLD_PACKET_BATCH
#define GS_DMA_PACKET_ITEMS 256
#define GS_WORLD_PAIR_ITEMS GS_DMA_PACKET_ITEMS
#define GIF_AD 14
'''+macros+r'''
DECLARE_GS_PACKET(gs_dma_buf,GS_DMA_PACKET_ITEMS);
DECLARE_GS_PACKET(world_pair_dma,GS_DMA_PACKET_ITEMS);
static int world_pair_active,world_pair_writes,packets,words,barrier_words;
static uint64 trace[4096],reference[4096];
static void send(uint64*p,int size){
 int n=p[0]&32767;assert(n+1==size&&n<=256&&n>0);
 assert(p[1]==GIF_AD&&(p[0]>>60)==1&&((p[0]>>15)&1));
 memcpy(trace+words,p+2,n*2*sizeof(uint64));words+=n*2;packets++;
}
#define SEND_GS_PACKET(NAME) send(NAME,NAME##_dma_size)
'''+funcs+r'''
typedef struct{int brush,vertex_count,upload;}gs_world_batch_surface_t;
typedef struct{int address;}gs_texture_slot_t;
static void emit_packet(int n,int type){
 BEGIN_GS_PACKET(gs_dma_buf);GIF_TAG_AD(gs_dma_buf,n,1,0,0,0);
 for(int i=0;i<n;i++){GIF_DATA_AD(gs_dma_buf,(type+i)%128,((uint64)type<<32)|i);}
 send_world_pair_packet();
}
static void set_world_base_material(const gs_world_batch_surface_t*g,const gs_texture_slot_t*slot){emit_packet(8,1);}
static void draw_world_batch_surface(const gs_world_batch_surface_t*s){emit_packet(s->vertex_count*9,20);}
static int lightmap_surface_eligible(const gs_world_batch_surface_t*s){return 1;}
static void draw_lightmap_surface(const gs_world_batch_surface_t*s){
 if(s->upload){flush_world_pair_packet();barrier_words=words;}
 emit_packet(9,40);emit_packet(s->vertex_count*9,60);
}
'''+pair+r'''
int main(void){
 gs_texture_slot_t slot={1};
 for(int n=3;n<=24;n++)for(int brush=0;brush<2;brush++)for(int colour=0;colour<2;colour++)for(int upload=0;upload<2;upload++){
  gs_world_batch_surface_t s={brush,n,upload};
  packets=words=barrier_words=0;world_pair_active=world_pair_writes=0;
  set_world_base_material(&s,&slot);draw_world_batch_surface(&s);
  if(colour&&!brush)draw_lightmap_surface(&s);
  int old_packets=packets,old_words=words,old_barrier=barrier_words;
  memcpy(reference,trace,words*sizeof(uint64));
  packets=words=barrier_words=0;
  draw_world_surface_pair(&s,&s,&slot,colour);
  assert(!world_pair_active&&!world_pair_writes);
  assert(words==old_words&&!memcmp(reference,trace,words*sizeof(uint64)));
  assert(barrier_words==old_barrier&&packets<old_packets);
 }
 /* Exact capacity and overflow flush; no AD write may be lost. */
 packets=words=0;world_pair_active=1;
 emit_packet(128,1);emit_packet(128,2);assert(packets==0);
 emit_packet(256,3);assert(packets==1);flush_world_pair_packet();assert(packets==2&&words==1024);
 puts("PASS: 176 paired scenarios, identical AD order/data, upload barriers, capacity bounds; fewer sends");
}
'''
out=ROOT/'build/test-world-packet-batch';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
cc=Path('C:/msys64/mingw64/bin/gcc.exe');env=os.environ.copy();env['PATH']=str(cc.parent)+os.pathsep+env['PATH'];exe=out/'test.exe'
subprocess.run([str(cc),'-std=c99','-O2',str(src),'-o',str(exe)],env=env,check=True);subprocess.run([str(exe)],env=env,check=True)
