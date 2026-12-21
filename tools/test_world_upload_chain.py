"""Actual upload body and installed SDK DMA tags: joined FIFO and lifetime."""
import os,subprocess
from pathlib import Path
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1];s=(R/'source/ps2_gs.c').read_text()
c=r"""
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include <dma_tags.h>
#include <gif_tags.h>
typedef u32 uint32;typedef u16 uint16;typedef u64 uint64;
#define PS2_GS_WORLD_PACKET_BATCH
#define PS2_GS_TEXTURE_TRANSFER_TAIL
#define DMA_CHANNEL_GIF 2
#define GIF_AD 14
static struct {qword_t pre[4],data[65],post[4];} chain_guard;
#define texture_upload_packet chain_guard.data
static struct {u64 pre[8],data[1026],post[8];} pair_guard;
#define world_pair_dma pair_guard.data
static int world_pair_writes,world_pair_active;
static unsigned world_chain_joins,world_chain_qwords,world_chain_joins_last,world_chain_qwords_last;
static qword_t texture_upload_tail;
static unsigned char pixels[65536];
static qword_t received[5000];static int nreceived,send_normal,send_chain,waits,flushes;
static void append(const void *p,int n){assert(nreceived+n<5000);memcpy(received+nreceived,p,n*16);nreceived+=n;}
static void ps2_flush_cache(int n){assert(n==0);flushes++;}
static void dma_channel_wait(int ch,int n){assert(ch==2&&n==0);waits++;}
static void flush_world_pair_packet(void){
 if(!world_pair_writes)return;
 world_pair_dma[0]=(u64)world_pair_writes|((u64)1<<15)|((u64)1<<60);world_pair_dma[1]=GIF_AD;
 ps2_flush_cache(0);append(world_pair_dma,world_pair_writes+1);send_normal++;
 dma_channel_wait(2,0);world_pair_writes=0;
}
static qword_t *draw_texture_transfer(qword_t *q,void *data,int w,int h,int psm,int dst,int pitch){
 DMATAG_CNT(q,3,0,0,0);q++;
 memset(q,0,48);q[0].dw[0]=0x101;q[0].dw[1]=dst;
 q[1].dw[0]=w;q[1].dw[1]=h;q[2].dw[0]=psm;q[2].dw[1]=pitch;q+=3;
 DMATAG_REF(q,(w*h*(psm==0?4:1))/16,(u32)(unsigned long)data,0,0,0);return q+1;
}
static qword_t *draw_texture_flush(qword_t *q){
 DMATAG_CNT(q,1,0,0,0);q++;memset(q,0,16);q->dw[0]=0xFACE;q++;
 DMATAG_END(q,0,0,0,0);return q+1;
}
static void dma_channel_send_chain(int ch,qword_t *start,int size,int a,int b){
 assert(ch==2&&start==texture_upload_packet&&size<=65&&!a&&!b);
 qword_t *q=start,*end=start+size;int done=0;send_chain++;
 while(q<end&&!done){
  int count=q->dw[0]&65535,id=(q->dw[0]>>28)&7;
  u32 address=(q->dw[0]>>32)&0x7fffffff;q++;
  if(id==1||id==7){assert(q+count<=end);append(q,count);q+=count;done=id==7;}
  else if(id==3){
   const void *src=0;
   if(address==((u32)(unsigned long)world_pair_dma&0x7fffffff))src=world_pair_dma;
   if(address==((u32)(unsigned long)pixels&0x7fffffff))src=pixels;
   if(address==((u32)(unsigned long)&texture_upload_tail&0x7fffffff))src=&texture_upload_tail;
   assert(src);append(src,count);
  }else assert(0);
 }
 assert(done&&q==end);
}
"""+function(s,'static qword_t *append_texture_transfer_tail(')+'\n'+function(s,'static void upload_image(')+'\n'+function(s,'void PS2_GS_WorldChainFinishFrame(')+'\n'+function(s,'void PS2_GS_WorldChainStats(')
c+=r"""
int main(int argc,char**argv){assert(argc==2);FILE *trace=fopen(argv[1],"wb");assert(trace);
 for(int trial=0;trial<1200;trial++){
  memset(&chain_guard,0xa5,sizeof(chain_guard));memset(&pair_guard,0xc3,sizeof(pair_guard));
  int writes=trial%513;world_pair_writes=writes;world_pair_active=trial&1;
  for(int i=0;i<writes;i++){world_pair_dma[2+i*2]=(u64)trial*1000+i;world_pair_dma[3+i*2]=i%128;}
  for(int i=0;i<65536;i++)pixels[i]=(unsigned char)(i*37+trial);
  unsigned char original[65536];memcpy(original,pixels,65536);
  int w=1+trial%32,h=1+(trial*7)%32,psm=trial&1,bytes=w*h*(psm==0?4:1);
  nreceived=send_normal=send_chain=waits=flushes=0;
  upload_image(8192+trial,64,psm,w,h,pixels,bytes);
  assert(!world_pair_writes&&send_chain==1);
  #ifdef PS2_GS_WORLD_UPLOAD_CHAIN
  assert(send_normal==0&&waits==1&&flushes==1);
  #else
  assert(send_normal==(writes>0)&&waits==1+(writes>0)&&flushes==1+(writes>0));
  #endif
  assert(!memcmp(original,pixels,65536));
  for(int i=0;i<64;i++)assert(((unsigned char*)chain_guard.pre)[i]==0xa5&&((unsigned char*)chain_guard.post)[i]==0xa5&&((unsigned char*)pair_guard.pre)[i]==0xc3&&((unsigned char*)pair_guard.post)[i]==0xc3);
  assert(fwrite(&nreceived,sizeof(nreceived),1,trace)==1);
  assert(fwrite(received,16,nreceived,trace)==(size_t)nreceived);
 }
 assert(fclose(trace)==0);
 #ifdef PS2_GS_WORLD_UPLOAD_CHAIN
 unsigned joins,qwords;PS2_GS_WorldChainStats(&joins,&qwords);assert(!joins&&!qwords);
 unsigned expected=world_chain_joins,expected_qw=world_chain_qwords;assert(expected>1000&&expected_qw>0);
 PS2_GS_WorldChainFinishFrame();PS2_GS_WorldChainStats(&joins,&qwords);assert(joins==expected&&qwords==expected_qw&&!world_chain_joins&&!world_chain_qwords);
 PS2_GS_WorldChainFinishFrame();PS2_GS_WorldChainStats(&joins,&qwords);assert(!joins&&!qwords);
 #endif
}
"""
# A260L must retain the actual uploader's invalidation with unchanged DMA bytes.
c=c.replace('typedef u32 uint32;typedef u16 uint16;typedef u64 uint64;',
 'typedef u32 uint32;typedef u16 uint16;typedef u64 uint64;\n#ifdef PS2_GS_LIGHTMAP_STREAM_REUSE\nstatic const uint32 *lightmap_stream_pixels;\nstatic unsigned lightmap_stream_attempts,lightmap_stream_reuses,lightmap_stream_last_attempts,lightmap_stream_last_reuses;\n#endif')
c=c.replace('  upload_image(8192+trial,', '  #ifdef PS2_GS_LIGHTMAP_STREAM_REUSE\n  lightmap_stream_pixels=(const uint32*)pixels;\n  #endif\n  upload_image(8192+trial,')
c=c.replace('  assert(!world_pair_writes', '  #ifdef PS2_GS_LIGHTMAP_STREAM_REUSE\n  assert(!lightmap_stream_pixels);\n  #endif\n  assert(!world_pair_writes')
c = '#include "ps2_page_audit.h"\n#ifdef PS2_GS_PAGE_AUDIT\nstatic float pa_clock;float Sys_FloatTime(void){return pa_clock+=.000001f;}\n#endif\n' + c
c = '#include "ps2_lightmap_audit.h"\n' + c
c=c.replace('static int world_pair_writes,world_pair_active;', 'static int world_pair_writes,world_pair_active;\n#ifdef PS2_GS_LIGHTMAP_PAGES\nstatic int world_lm_page_resident;\nstatic unsigned world_lm_page_uploads,world_lm_page_draws,world_lm_page_fallbacks,world_lm_page_last_uploads,world_lm_page_last_draws,world_lm_page_last_fallbacks;\n#endif')
c=c.replace('  upload_image(8192+trial,', '  #ifdef PS2_GS_PAGE_AUDIT\n  ps2_pa_world_active=1;ps2_pa_page_transfer=trial&1;\n  #endif\n  #ifdef PS2_GS_LIGHTMAP_PAGES\n  world_lm_page_resident=42;\n  #endif\n  upload_image(8192+trial,')
c=c.replace('  assert(!world_pair_writes', '  #ifdef PS2_GS_LIGHTMAP_PAGES\n  assert(world_lm_page_resident==-1);\n  #endif\n  assert(!world_pair_writes')
c=c.replace('  nreceived=send_normal=send_chain=waits=flushes=0;', '  #ifdef TEST_LM_PAGE_SIZE\n  w=128;h=128;psm=0;bytes=65536;\n  #endif\n  nreceived=send_normal=send_chain=waits=flushes=0;')
c=c.replace('  assert(!world_pair_writes', '  #ifdef PS2_GS_PAGE_AUDIT\n  ps2_pa_world_active=ps2_pa_page_transfer=0;\n  #endif\n  assert(!world_pair_writes')
out=R/'build/test-world-upload-chain' ;out.mkdir(exist_ok=True);src=out/'test.c';src.write_text(c)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH'];sdk=R/'.cache/ps2dev/ps2sdk'
for mode in ('normal','chain','reuse','audit','page-normal','page-chain','page-timing'):
 exe=out/(mode+'.exe');args=['gcc','-std=c11','-O2','-I'+str(R/'source'),'-D_EE','-I'+str(sdk/'common/include'),'-I'+str(sdk/'ee/include'),str(src),'-o',str(exe)]
 if mode not in ('normal','page-normal'):args.append('-DPS2_GS_WORLD_UPLOAD_CHAIN')
 if mode in ('reuse','audit','page-normal','page-chain','page-timing'):args.append('-DPS2_GS_LIGHTMAP_STREAM_REUSE')
 if mode.startswith('page-'):args+=['-DPS2_GS_LIGHTMAP_PAGES','-DTEST_LM_PAGE_SIZE']
 if mode=='page-timing':args+=['-DPS2_GS_PAGE_AUDIT','-DPS2_PAGE_AUDIT_IMPLEMENTATION']
 if mode=='audit':args+=['-DPS2_GS_LIGHTMAP_CONTENT_AUDIT','-DPS2_LIGHTMAP_AUDIT_IMPLEMENTATION']
 subprocess.run(args,check=True,env=env);subprocess.run([str(exe),str(out/(mode+'.trace'))],check=True,env=env)
assert (out/'normal.trace').read_bytes()==(out/'chain.trace').read_bytes()
assert (out/'chain.trace').read_bytes()==(out/'reuse.trace').read_bytes()
assert (out/'reuse.trace').read_bytes()==(out/'audit.trace').read_bytes()
assert (out/'page-normal.trace').read_bytes()==(out/'page-chain.trace').read_bytes()
assert (out/'page-chain.trace').read_bytes()==(out/'page-timing.trace').read_bytes()
print('PASS: A263D transfer timing preserves complete page GIF FIFO traces')
print('PASS: A262P128x128 RGBA pages preserve complete FIFO trace, invalidate resident proof, and wait before shared buffer reuse')
print('PASS: A261D completed-frame observer preserves DMA trace')
print('PASS: A260L actual upload invalidation and identical DMA trace')
print('PASS: 1200 uploads, pending0..512 writes, PSM8/32 and real tail/DMA tags; identical complete GIF qwords in FIFO order, buffers/canaries, one joined send/wait/cache flush and completed count snapshot')
