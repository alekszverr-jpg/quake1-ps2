"""Actual full-span journal, replay and pre-cache dispatch regression."""
import os
from pathlib import Path
import subprocess
ROOT = Path(__file__).resolve().parents[1]
# Reuse extraction/harness declarations without running the interior-mask suite.
ns = {"__file__": str(ROOT / "tools/test_world_lazy.py")}
src = (ROOT / "tools/test_world_lazy.py").read_text()
exec(src[:src.index("main = r")], ns)
edge = ns["edge"]
a = edge.index("#ifdef PS2_GS_WORLD_FULL_COLOR_DEFER", edge.index("int gs_world_owned = 0;"))
depth = 0
b = a
for line in edge[a:].splitlines(keepends=True):
    if line.lstrip().startswith(('#if ', '#ifdef ', '#ifndef ')):
        depth += 1
    elif line.lstrip().startswith('#endif'):
        depth -= 1
    b += len(line)
    if depth == 0:
        break
dispatch = "static int z_calls;\nstatic void dispatch(surf_t *s, msurface_t *pface, int miplevel, int gs_world_owned) {\n" + edge[a:b] + "\ncacheblock=D_CacheSurface(pface,miplevel)->data; cachewidth=64; D_DrawSpans8(s->spans);\nps2_world_depth_only: ++z_calls;\n}\n"
# Ensure the extracted production branch bypasses cache/colour, not depth.
assert a < edge.index("pcurrentcache = D_CacheSurface", a) < edge.index("ps2_world_depth_only:", a)
assert edge.index("ps2_world_depth_only:", a) < edge.index("D_DrawZSpans (s->spans)", edge.index("ps2_world_depth_only:", a))
main = r'''
static void gradients(int trial) {
 d_sdivzstepu=.03f; d_sdivzstepv=.04f; d_sdivzorigin=trial*.03f;
 d_tdivzstepu=-.01f; d_tdivzstepv=.3f; d_tdivzorigin=20;
 d_zistepu=.0001f*(trial%9); d_zistepv=.0002f; d_ziorigin=.5f;
 sadjust=trial*43; tadjust=-trial*17; bbextents=bbextentt=(64<<16)-1;
}
int main(void) {
 int trial,i,k,calls,zbefore; msurface_t face={3};
 espan_t spans[12]; surf_t s={0,spans}; byte oracle[PS2_LAZY_PIXELS/8];
 for(trial=0;trial<300;trial++) {
  D_PS2_LazyBegin(); ready=0; memset(framebuffer,253,sizeof(framebuffer));
  memset(oracle,0,sizeof(oracle));
  for(i=0;i<12;i++) {
   int u=(trial*17+i*11)%600, n=1+(trial+i*7)%(640-u);
   spans[i]=(espan_t){u,(trial+i*19)%224,n,i==11?NULL:&spans[i+1]};
   for(k=u;k<u+n;k++) {int ofs=spans[i].v*640+k;oracle[ofs>>3]|=1u<<(ofs&7);}
  }
  gradients(trial); cacheblock=D_CacheSurface(&face,trial%4)->data;cachewidth=64;
  Reference_DrawSpans8(spans);memcpy(expected,framebuffer,sizeof(expected));
  memset(framebuffer,253,sizeof(framebuffer)); calls=cache_calls;zbefore=z_calls;
  dispatch(&s,&face,trial%4,1);
  assert(cache_calls==calls && z_calls==zbefore+1);
  assert(!memcmp(ps2_lazy_mask,oracle,sizeof(oracle)));
  for(i=0;i<sizeof(framebuffer);i++) assert(framebuffer[i]==253);
  for(i=0;i<12;i++) {
   int ofs=spans[i].v*640+spans[i].u;
   framebuffer[ofs]=expected[ofs]=(i&1)?253:42;PS2_LazyForeground(ofs);
  }
  memset(cache.data,0,sizeof(cache.data));d_sdivzorigin=987;cachewidth=7;
  D_PS2_LazyResolve();
  assert(cache_calls==calls+1 && !memcmp(framebuffer,expected,sizeof(expected)));
  assert(d_sdivzorigin==987 && cachewidth==7 && currententity==&cl_entities[1]);
  assert(!ps2_lazy_active);
 }
 /* GS completion never constructs CPU colour. */
 D_PS2_LazyBegin();gradients(0);calls=cache_calls;dispatch(&s,&face,0,1);
 ready=1;D_PS2_LazyResolve();assert(cache_calls==calls);
 /* Rejections preserve the mask and run the complete CPU colour + Z path. */
 for(trial=0;trial<7;trial++) {
  D_PS2_LazyBegin();gradients(0);ready=0;calls=cache_calls;zbefore=z_calls;
  memset(framebuffer,253,sizeof(framebuffer));
  if(trial==0) lazy_span_count=LAZY_SPANS-1;
  if(trial==1) lazy_surface_count=LAZY_SURFACES;
  if(trial==2) s.insubmodel=1;
  if(trial==3) r_dowarp=1;
  if(trial==4) key_dest=key_game+1;
  if(trial==5) screenwidth=639;
  cacheblock=D_CacheSurface(&face,0)->data;cachewidth=64;
  Reference_DrawSpans8(spans);memcpy(expected,framebuffer,sizeof(expected));
  memset(framebuffer,253,sizeof(framebuffer));calls=cache_calls;
  dispatch(&s,&face,0,trial!=6);
  assert(cache_calls==calls+1 && z_calls==zbefore+1 && !ps2_lazy_active);
  for(i=0;i<sizeof(ps2_lazy_mask);i++) assert(!ps2_lazy_mask[i]);
  assert(!memcmp(framebuffer,expected,sizeof(expected)));
  s.insubmodel=0;r_dowarp=0;key_dest=key_game;screenwidth=640;
 }
 /* Two faces replay independent mip/gradients after source spans are reused. */
 D_PS2_LazyBegin();ready=0;memset(framebuffer,253,sizeof(framebuffer));
 for(i=0;i<2;i++) {
  espan_t row={3+i*20,50+i,19,NULL};surf_t other={0,&row};
  gradients(i+3);cacheblock=D_CacheSurface(&face,i)->data;cachewidth=64;
  Reference_DrawSpans8(&row);
  assert(D_PS2_LazyQueue(&other,&face,i));
  row.u=639;row.count=1; /* the journal must hold its own copy */
 }
 memcpy(expected,framebuffer,sizeof(expected));memset(framebuffer,253,sizeof(framebuffer));
 D_PS2_LazyResolve();assert(!memcmp(framebuffer,expected,sizeof(expected)));
 #ifdef PS2_GS_WORLD_LARGE_JOURNAL
 {
  static espan_t many[8192]; byte saved_mask[PS2_LAZY_PIXELS/8];
  surf_t large={0,many};espan_t extra={0,30,1,NULL};surf_t overflow={0,&extra};
  D_PS2_LazyBegin();ready=0;gradients(7);
  for(i=0;i<8192;i++) many[i]=(espan_t){(i%320)*2,i/320,2,i==8191?NULL:&many[i+1]};
  memset(framebuffer,253,sizeof(framebuffer));
  cacheblock=D_CacheSurface(&face,2)->data;cachewidth=64;
  Reference_DrawSpans8(many);memcpy(expected,framebuffer,sizeof(expected));
  memset(framebuffer,253,sizeof(framebuffer));
  assert(LAZY_SPANS==8192 && D_PS2_LazyQueue(&large,&face,2));
  assert(lazy_span_count==8192 && lazy_surfaces[0].count==8192);
  memcpy(saved_mask,ps2_lazy_mask,sizeof(saved_mask));
  assert(!D_PS2_LazyQueue(&overflow,&face,0));
  assert(lazy_span_count==8192 && !memcmp(saved_mask,ps2_lazy_mask,sizeof(saved_mask)));
  memset(cache.data,0,sizeof(cache.data));D_PS2_LazyResolve();
  assert(!memcmp(framebuffer,expected,sizeof(expected)));
  puts("PASS: 8192 saved spans replay exactly; overflow preserves all committed entries/mask");
 }
 #endif
 /* An invalid or empty span list cannot partially mutate admission. */
 D_PS2_LazyBegin();spans[11].u=-1;assert(!D_PS2_LazyQueue(&s,&face,0));
 for(i=0;i<sizeof(ps2_lazy_mask);i++) assert(!ps2_lazy_mask[i]);
 s.spans=NULL;assert(!D_PS2_LazyQueue(&s,&face,0));
 puts("PASS: 300 full-span masks and exact fallback frames; foreground, cache eviction, GS completion, capacity/brush/warp/menu rejection and CPU Z dispatch");
}
'''
out=ROOT / "build/test-world-full-color-defer"
out.mkdir(exist_ok=True)
(out / "test.c").write_text("\n".join([ns["prefix"],ns["reference"],ns["raster"],ns["journal"],dispatch,main]))
env=os.environ.copy();env["PATH"]="C:/msys64/mingw64/bin;"+env["PATH"]
flags=["-DPS2_GS_WORLD_FULL_COLOR_DEFER","-DPS2_GS_LAZY_MASK_FILL","-DPS2_GS_LAZY_ROW_INDEX","-DPS2_GS_LAZY_SKIP_PROJECT","-DPS2_GS_LAZY_BLOCK16"]
if '--large-journal' in __import__('sys').argv:
    flags += ['-DPS2_LAZY_SPAN_CAPACITY=8192', '-DPS2_GS_WORLD_LARGE_JOURNAL']
subprocess.run(["C:/msys64/mingw64/bin/gcc.exe","-O2",*flags,"-I",str(ROOT/"source"),str(out/"test.c"),"-o",str(out/"test.exe")],check=True,env=env)
subprocess.run([str(out/"test.exe")],check=True,env=env)
