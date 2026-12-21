"""Actual residency classifier plus planner/draw: fewer reloads, same pixels."""
import runpy, subprocess
from pathlib import Path
R = Path(__file__).resolve().parents[1]
x = runpy.run_path(str(R/'tools/test_lightmap_page_draw.py'))
s, c = x['s'], x['c']
a = s.index('#ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY', s.index('static gs_texture_slot_t texture_cache['))
b = s.index('\n#endif', a) + len('\n#endif')
block = s[a:b]
a = s.index('#ifdef PS2_GS_LIGHTMAP_PAGES', s.index('static void upload_image('))
b = s.index('#ifdef PS2_GS_LIGHTMAP_STREAM_REUSE', a)
invalidation = s[a:b]
c = c.replace('8192', '524288')
prefix = r'''
#include <graph_vram.h>
#define GS_PSM_8 19
#define GS_TEXTURE_CACHE_SLOTS 24
#ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY
static unsigned world_lm_page_keeps,world_lm_page_drops,world_lm_page_last_keeps,world_lm_page_last_drops;
#endif
''' + block + '\n'
a = c.index('static void upload_image(')
b = c.index('\n}\n', a) + 3
c = c[:a] + prefix + r'''
static void upload_image(uint32 address,int stride,int psm,int w,int h,void *data,unsigned bytes){
 uint32 destination=address,destination_width=stride;unsigned width=w,height=h;
''' + invalidation + r'''
 lightmap_stream_pixels=NULL;assert(bytes==w*h*(psm==GS_PSM_8?1:4));
 if(address!=524288)return;
 assert((stride==128&&w==128&&h==128)||(stride==64&&w<=32&&h<=32));uploads++;pitch=stride;
 for(int y=0;y<h;y++)memcpy(vram.pixels+y*stride,(uint32*)data+y*w,w*4);
}
''' + c[b:]
c = c.replace('int main(void){', 'int main(void){unsigned summary_pages=0,summary_uploads=0;')
c = c.replace('  world_batch_count=390;', '''  #ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY
  record_world_lm_base_range(1,8192,16384,256,256);record_world_lm_page_range(524288,16384);
  #endif
  world_batch_count=390;''')
c = c.replace('upload_image(9000,1,0,1,1,&junk,4);', 'upload_image(8192,256,GS_PSM_8,1,1,&junk,1);')
c = c.replace('  for(int i=0;i<8;i++)assert(vram.pre', '  summary_pages+=world_lm_page_uploads;summary_uploads+=uploads;\n  for(int i=0;i<8;i++)assert(vram.pre')
c = c.replace(' puts("PASS:40 frames', ''' printf("SUM %u %u",summary_pages,summary_uploads);
 #ifdef PS2_GS_LIGHTMAP_PAGE_RESIDENCY
 printf(" %u",world_lm_page_keeps);assert(world_lm_page_keeps>0);
 #else
 printf(" 0");
 #endif
 puts("");
 puts("PASS:40 frames''')
out = R/'build/test-page-resident-draw'
out.mkdir(parents=True, exist_ok=True)
src = out/'test.c'
src.write_text(c)
results = []
sdk = R/'.cache/ps2dev/ps2sdk'
for mode, flags in [('legacy', []), ('retain', ['-DPS2_GS_LIGHTMAP_PAGE_RESIDENCY']), ('timed', ['-DPS2_GS_LIGHTMAP_PAGE_RESIDENCY', '-DPS2_GS_PAGE_AUDIT', '-DPS2_PAGE_AUDIT_IMPLEMENTATION'])]:
    exe = out/(mode+'.exe')
    subprocess.run(['gcc', '-std=c11', '-O2', '-I'+str(R/'source'), '-I'+str(sdk/'ee/include'), '-DPS2_GS_LIGHTMAP_PAGES_FAST', *flags, str(src), '-lm', '-o', str(exe)], check=True, env=x['env'])
    result = subprocess.check_output([str(exe)], env=x['env'], text=True)
    results.append(list(map(int, result.splitlines()[0].split()[1:])))
a, b, timed = results
assert b == timed, (b, timed)
assert b[0] < a[0] and b[1] < a[1] and b[2] > 0, (a, b)
print('PASS: actual classifier/invalidator plus40 dynamic frames; exact sampled pixels/material, brush/span/unknown/standalone/failed-plan fallback and canaries; synthetic page uploads', a[0], '->', b[0], ', retained base uploads', b[2])
