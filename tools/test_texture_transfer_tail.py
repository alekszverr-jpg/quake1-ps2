"""Verify the production DMA tail with the installed SDK tag definitions."""
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
code = function((ROOT / 'source/ps2_gs.c').read_text(),
                'static qword_t *append_texture_transfer_tail')
harness = r'''
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include <dma_tags.h>
#include <gif_tags.h>
typedef uint32_t uint32;
static qword_t texture_upload_tail __attribute__((aligned(64)));
/* FUNCTION */
int main(void){
 unsigned char source[4096],received[4096];qword_t packet[8];
 int defective_maps=0;
 for(int h=1;h<=32;h++)for(int w=1;w<=32;w++){
  int bytes=w*h*4,bulk=bytes&~15;
  for(int i=0;i<bytes;i++)source[i]=(unsigned char)(i*37+w+h);
  memset(received,0xe3,sizeof(received));memcpy(received,source,bulk);
  memset(packet,0xa5,sizeof(packet));
  qword_t *end=append_texture_transfer_tail(packet,source,bytes);
  if(bytes!=bulk){
   defective_maps++;
   assert(end==packet+3);
   assert((packet[0].dw[0]&65535)==1 && ((packet[0].dw[0]>>28)&7)==1);
   assert((packet[1].dw[0]&32767)==1 && ((packet[1].dw[0]>>58)&3)==2);
   assert((packet[2].dw[0]&65535)==1 && ((packet[2].dw[0]>>28)&7)==3);
   uint32_t addr=(uint32_t)(uintptr_t)&texture_upload_tail;
   assert(((packet[2].dw[0]>>32)&0x7fffffff)==(addr&0x7fffffff));
   assert(!memcmp(&texture_upload_tail,source+bulk,bytes-bulk));
   for(int i=bytes-bulk;i<16;i++)assert(texture_upload_tail.b[i]==0);
   memcpy(received+bulk,&texture_upload_tail,bytes-bulk);
  }else assert(end==packet && packet[0].b[0]==0xa5);
  assert(!memcmp(received,source,bytes));
 }
 /* 7x7: SDK sent 48 of 49 texels; now final texel arrives intact. */
 assert(defective_maps==512);
 puts("PASS: 1024 lightmap dimensions, 512 incomplete SDK transfers completed; CNT/IMAGE/REF tags, zero padding and no-op aligned uploads");
}
'''
out = ROOT / 'build/test-texture-transfer-tail'
out.mkdir(parents=True, exist_ok=True)
cfile = out / 'test.c'
cfile.write_text(harness.replace('/* FUNCTION */', code))
cc = Path('C:/msys64/mingw64/bin/gcc.exe')
env = os.environ.copy()
env['PATH'] = str(cc.parent) + os.pathsep + env['PATH']
exe = out / 'test.exe'
sdk = ROOT / '.cache/ps2dev/ps2sdk'
subprocess.run([str(cc), '-std=c99', '-O2', '-D_EE',
                '-I'+str(sdk/'common/include'), '-I'+str(sdk/'ee/include'),
                str(cfile), '-o', str(exe)], check=True, env=env)
subprocess.run([str(exe)], check=True, env=env)
