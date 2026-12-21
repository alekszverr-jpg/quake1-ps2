"""Actual VRAM range records and conservative base-upload classifier."""
from pathlib import Path
import os,subprocess
R=Path(__file__).resolve().parents[1];s=(R/'source/ps2_gs.c').read_text()
a=s.index('#ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY',s.index('static gs_texture_slot_t texture_cache['));b=s.index('\n#endif',a)+len('\n#endif')
block=s[a:b]
c=r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <graph_vram.h>
#include <gs_psm.h>
#define PS2_GS_LIGHTMAP_PAGE_RESIDENCY
#define GS_TEXTURE_CACHE_SLOTS 24
typedef unsigned int uint32;
static unsigned world_lm_page_keeps,world_lm_page_drops,world_lm_page_last_keeps,world_lm_page_last_drops;
"""+block+r"""
int main(void){
 const int lm=524288;
 record_world_lm_page_range(lm,16384);assert(world_lm_page_range.valid);
 for(int i=0;i<24;i++){
  int w=i==0?512:256,h=i==0?128:256,address=8192+i*16384;
  record_world_lm_base_range(i,address,16384,w,h);assert(world_lm_base_ranges[i].valid);
  /* Full swizzled-slot page grid fits the recorded word range. */
  int pages=(w/128)*(h/64);assert(pages*2048==16384);
  for(int page=0;page<pages;page++){
   unsigned first=address+page*2048,last=first+2048;
   assert(last<=world_lm_base_ranges[i].end&&(last<=lm||first>=lm+16384));
  }
  for(int x=1;x<=w;x+=7)for(int y=1;y<=h;y+=11)
   assert(world_lm_upload_preserves_page(address,w,GS_PSM_8,x,y,x*y));
  assert(!world_lm_upload_preserves_page(address,w,GS_PSM_32,w,h,w*h*4));
  assert(!world_lm_upload_preserves_page(address+64,w,GS_PSM_8,w,h,w*h));
  assert(!world_lm_upload_preserves_page(address,w/2,GS_PSM_8,w,h,w*h));
  assert(!world_lm_upload_preserves_page(address,w,GS_PSM_8,w+1,h,(w+1)*h));
  assert(!world_lm_upload_preserves_page(address,w,GS_PSM_8,w,h+1,w*(h+1)));
  assert(!world_lm_upload_preserves_page(address,w,GS_PSM_8,w,h,w*h-1));
 }
 assert(!world_lm_upload_preserves_page(lm,128,GS_PSM_32,128,128,65536));
 assert(!world_lm_upload_preserves_page(0,256,GS_PSM_8,1,1,1));
 assert(!world_lm_upload_preserves_page(8192,512,GS_PSM_8,UINT_MAX,UINT_MAX,1));
 assert(!world_lm_upload_preserves_page(8192,512,GS_PSM_8,0,1,0));
 record_world_lm_base_range(0,lm-16384,16384,256,256);
 assert(world_lm_upload_preserves_page(lm-16384,256,GS_PSM_8,256,256,65536));
 record_world_lm_base_range(0,lm+16384,16384,256,256);
 assert(world_lm_upload_preserves_page(lm+16384,256,GS_PSM_8,256,256,65536));
 record_world_lm_base_range(0,lm-8192,16384,256,256);
 assert(!world_lm_upload_preserves_page(lm-8192,256,GS_PSM_8,1,1,1));
 record_world_lm_base_range(0,lm,16384,256,256);
 assert(!world_lm_upload_preserves_page(lm,256,GS_PSM_8,1,1,1));
 record_world_lm_base_range(0,8193,16384,256,256);assert(!world_lm_base_ranges[0].valid);
 record_world_lm_base_range(0,-1,16384,256,256);assert(!world_lm_base_ranges[0].valid);
 record_world_lm_base_range(0,8192,8192,256,256);assert(!world_lm_base_ranges[0].valid);
 record_world_lm_base_range(0,8192,16384,128,512);assert(!world_lm_base_ranges[0].valid);
 record_world_lm_base_range(0,GRAPH_VRAM_MAX_WORDS-8192,16384,256,256);assert(!world_lm_base_ranges[0].valid);
 record_world_lm_page_range(GRAPH_VRAM_MAX_WORDS-16384,16384);assert(world_lm_page_range.valid);
 record_world_lm_page_range(GRAPH_VRAM_MAX_WORDS-8192,16384);assert(!world_lm_page_range.valid);
 record_world_lm_page_range(-1,16384);assert(!world_lm_page_range.valid);
 record_world_lm_page_range(lm,8192);assert(!world_lm_page_range.valid);
 record_world_lm_base_range(-1,0,0,0,0);record_world_lm_base_range(24,0,0,0,0);
 memset(world_lm_base_ranges,0,sizeof(world_lm_base_ranges));record_world_lm_page_range(lm,16384);
 assert(!world_lm_upload_preserves_page(8192,512,GS_PSM_8,1,1,1));
 puts("PASS: actual full-slot word ranges and PSMT8 page grids,24 slots, bounded partial/full transfers; exact end adjacency, overlap, unknown address/PSM/stride, bad sizes/bytes/alignment/VRAM bounds and uninitialized records reject");
}
"""
out=R/'build/test-page-residency';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH'];exe=out/'test.exe';sdk=R/'.cache/ps2dev/ps2sdk'
subprocess.run(['gcc','-std=c11','-O2','-I'+str(sdk/'ee/include'),'-I'+str(sdk/'common/include'),str(src),'-o',str(exe)],check=True,env=env);subprocess.run([str(exe)],check=True,env=env)
# Record exactly the SDK-returned allocation sizes, reset before graph reset.
assert s.index('memset(world_lm_base_ranges, 0')<s.index('graph_vram_clear();')
assert 'graph_vram_size(texture_slot_width(i), texture_slot_height(i), GS_PSM_8, GRAPH_ALIGN_PAGE)' in s
assert 'graph_vram_size(128, 128, GS_PSM_32, GRAPH_ALIGN_PAGE)' in s
print('PASS: allocation registration uses SDK word sizes and resets on GS reinitialization')
