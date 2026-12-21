"""Actual upload body: residency state changes, complete DMA bytes do not."""
import runpy, subprocess
from pathlib import Path
R = Path(__file__).resolve().parents[1]
x = runpy.run_path(str(R/'tools/test_world_upload_chain.py'))
s, c = x['s'], x['c']
a = s.index('#ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY', s.index('static gs_texture_slot_t texture_cache['))
b = s.index('\n#endif', a) + len('\n#endif')
block = s[a:b]
marker = 'typedef u32 uint32;typedef u16 uint16;typedef u64 uint64;'
c = c.replace(marker, marker + r'''
#define GS_TEXTURE_CACHE_SLOTS 24
#ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY
static unsigned world_lm_page_keeps,world_lm_page_drops,world_lm_page_last_keeps,world_lm_page_last_drops;
#endif
''' + block)
c = '#include <graph_vram.h>\n#include <gs_psm.h>\n' + c
c = c[:c.index('int main(int argc')]
c += r'''
int main(int argc,char**argv){
 assert(argc==2);FILE*trace=fopen(argv[1],"wb");assert(trace);
 unsigned expected_keeps=0,expected_drops=0;
 for(int trial=0;trial<520;trial++){
  int kind=trial%10,slot=trial%24,sw=slot==0?512:256,sh=slot==0?128:256;
  int dest=8192+slot*16384,stride=sw,w=1+trial%32,h=1+(trial*7)%32,psm=GS_PSM_8;
  int resident=kind==9?-1:7;
  #ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY
  memset(world_lm_base_ranges,0,sizeof(world_lm_base_ranges));
  record_world_lm_base_range(slot,dest,16384,sw,sh);
  record_world_lm_page_range(524288,16384);
  #endif
  if(kind==1){w=sw;h=sh;}
  if(kind==2)dest+=64;
  if(kind==3)psm=GS_PSM_32;
  if(kind==4)stride/=2;
  if(kind==5){w=sw+1;h=1;}
  if(kind==6){
   dest=524288+8192;
   #ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY
   record_world_lm_base_range(slot,dest,16384,sw,sh);
   #endif
  }
  if(kind==7){dest=524288;stride=128;psm=GS_PSM_32;w=h=128;}
  if(kind==8){
   #ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY
   world_lm_page_range.valid=0;
   #endif
  }
  unsigned bytes=w*h*(psm==GS_PSM_32?4:1);assert(bytes<=sizeof(pixels));
  memset(&chain_guard,0xa5,sizeof(chain_guard));memset(&pair_guard,0xc3,sizeof(pair_guard));
  for(int i=0;i<65536;i++)pixels[i]=(unsigned char)(i*37+trial);
  unsigned char original[65536];memcpy(original,pixels,65536);
  int writes=trial%513;world_pair_writes=writes;world_pair_active=1;
  for(int i=0;i<writes;i++){world_pair_dma[2+i*2]=(u64)trial*1000+i;world_pair_dma[3+i*2]=i%128;}
  world_lm_page_resident=resident;nreceived=send_normal=send_chain=waits=flushes=0;
  #ifdef PS2_GS_PAGE_AUDIT
  ps2_pa_world_active=1;ps2_pa_page_transfer=trial&1;
  #endif
  upload_image(dest,stride,psm,w,h,pixels,bytes);
  #ifdef PS2_GS_PAGE_AUDIT
  ps2_pa_world_active=ps2_pa_page_transfer=0;
  #endif
  #ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY
  int keep=(kind==0||kind==1);
  if(keep)expected_keeps++;else if(resident>=0)expected_drops++;
  assert(world_lm_page_resident==(keep?resident:-1));
  assert(world_lm_page_keeps==expected_keeps&&world_lm_page_drops==expected_drops);
  #else
  assert(world_lm_page_resident==-1);
  #endif
  assert(!world_pair_writes&&send_chain==1&&waits==1&&flushes==1&&!send_normal);
  assert(!memcmp(original,pixels,65536));
  for(int i=0;i<64;i++)assert(((unsigned char*)chain_guard.pre)[i]==0xa5&&((unsigned char*)chain_guard.post)[i]==0xa5&&((unsigned char*)pair_guard.pre)[i]==0xc3&&((unsigned char*)pair_guard.post)[i]==0xc3);
  assert(fwrite(&nreceived,sizeof(nreceived),1,trace)==1);
  assert(fwrite(received,16,nreceived,trace)==(size_t)nreceived);
 }
 assert(fclose(trace)==0);
 PS2_GS_WorldChainFinishFrame();
 #ifdef PS2_GS_PAGE_AUDIT
 assert(PS2_PAGet()->calls[PA_PAGE_DMA]==260&&PS2_PAGet()->calls[PA_OTHER_UPLOAD]==260);
 assert(!PS2_PAGet()->errors);
 #endif
 #ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY
 unsigned keeps,drops;PS2_GS_PageResidencyStats(&keeps,&drops);
 assert(keeps==expected_keeps&&drops==expected_drops&&!world_lm_page_keeps&&!world_lm_page_drops);
 PS2_GS_WorldChainFinishFrame();PS2_GS_PageResidencyStats(&keeps,&drops);assert(!keeps&&!drops);
 #endif
}
'''
out = R/'build/test-page-residency-dma'
out.mkdir(parents=True, exist_ok=True)
src = out/'test.c'
src.write_text(c)
for mode, flags in [('legacy', []), ('retain', ['-DPS2_GS_LIGHTMAP_PAGE_RESIDENCY']), ('timed', ['-DPS2_GS_LIGHTMAP_PAGE_RESIDENCY', '-DPS2_GS_PAGE_AUDIT', '-DPS2_PAGE_AUDIT_IMPLEMENTATION'])]:
    exe = out/(mode+'.exe')
    args = ['gcc', '-std=c11', '-O2', '-D_EE', '-I'+str(R/'source'), '-I'+str(x['sdk']/'common/include'), '-I'+str(x['sdk']/'ee/include'), '-DPS2_GS_WORLD_UPLOAD_CHAIN', '-DPS2_GS_LIGHTMAP_STREAM_REUSE', '-DPS2_GS_LIGHTMAP_PAGES', *flags, str(src), '-o', str(exe)]
    subprocess.run(args, check=True, env=x['env'])
    subprocess.run([str(exe), str(out/(mode+'.trace'))], check=True, env=x['env'])
assert (out/'legacy.trace').read_bytes() == (out/'retain.trace').read_bytes()
print('PASS:520 actual DMA uploads,0..512 pending world writes; full byte-identical GIF traces, cache/send/wait order, source lifetime/canaries; exact keep/drop decisions and completed counter reset')

assert (out/'retain.trace').read_bytes() == (out/'timed.trace').read_bytes()
print('PASS: A266D combined resident-page timing preserves complete GIF trace and residency counters')
