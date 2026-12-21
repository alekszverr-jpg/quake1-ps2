"""Actual cache/resampler counters, unchanged complete transfer payloads."""
import runpy,subprocess,os
from pathlib import Path
R=Path(__file__).resolve().parents[1]
x=runpy.run_path(str(R/'tools/test_wide_texture_slot.py'))
c=x['c'];c=c[:c.index('int main(')]
c='''
#include <stdio.h>
#include "ps2_page_audit.h"
#ifdef PS2_GS_CACHE_PREP_AUDIT
static float test_clock;float Sys_FloatTime(void){return test_clock+=.000001f;}
#endif
static FILE *trace_file;
'''+c
needle='uploads++;last_stride=stride;'
c=c.replace(needle,'''unsigned descriptor[5]={(unsigned)i,(unsigned)stride,(unsigned)w,(unsigned)h,(unsigned)bytes};
 assert(fwrite(descriptor,sizeof(descriptor),1,trace_file)==1);
 assert(fwrite(data,bytes,1,trace_file)==1);
 uploads++;last_stride=stride;''')
# Replay the exact group cache selection and scope block as well as the cache bodies.
src=x['s'];start=src.index('#if defined(PS2_GS_WORLD_MATERIAL_AUDIT) || defined(PS2_GS_CACHE_PREP_AUDIT)\n        { double children')
end=src.index('\n\t\tif (slot_index < 0)',start)
c+='\n#define PS2_GS_GLQUAKE_WORLD\nstatic int invoke_group(gs_world_batch_surface_t *group){int slot_index;\n'+src[start:end]+'\nreturn slot_index;}\n#undef PS2_GS_GLQUAKE_WORLD\n'
# Simulate nontrivial nested upload time to verify CACHE excludes transfers.
raw=x['function'](c,'static void upload_image(')
new=raw.replace('{\n int i=address/65536;', '{\n #ifdef PS2_GS_CACHE_PREP_AUDIT\n double began=ps2_pa_world_active?PS2_PANow():-1.0;\n #endif\n int i=address/65536;')
assert new!=raw
new=new[:-1]+'\n#ifdef PS2_GS_CACHE_PREP_AUDIT\nif(began>=0.0){test_clock+=.007f;PS2_PAMark(PA_OTHER_UPLOAD,began); }\n#endif\n}'
c=c.replace(raw,new,1)
c+=r"""
static unsigned expected[PC_BUCKETS],npot;
static void exercise(int refresh,int key,int w,int h,int active){
 unsigned touches=texture_stats.touches,hits=texture_stats.hits,bad=texture_stats.rejected;
 unsigned evictions=texture_stats.evictions,up=texture_stats.uploads;
 gs_world_batch_surface_t group={0};group.key=(void*)(uintptr_t)key;group.texture_width=w;group.texture_height=h;group.texture_pixels=pixels;group.brush=refresh;
 int slot=active?invoke_group(&group):(refresh?PS2_GS_TextureCacheRefresh(group.key,w,h,pixels):PS2_GS_TextureCacheTouch(group.key,w,h,pixels));
 unsigned du=texture_stats.uploads-up;
 if(active){
  expected[PC_TOUCH]+=texture_stats.touches-touches;
  expected[PC_HIT]+=texture_stats.hits-hits;
  expected[PC_INVALID]+=texture_stats.rejected-bad;
  expected[PC_MISS]+=(texture_stats.touches-touches)-(texture_stats.hits-hits)-(texture_stats.rejected-bad);
  expected[PC_EVICT]+=texture_stats.evictions-evictions;
  expected[PC_BASE_UPLOAD]+=du;
  expected[PC_REFRESH]+=refresh&&slot>=0;
  if(du){int ew=1<<texture_log2(w),eh=1<<texture_log2(h);
   if(ew==w&&eh==h)expected[PC_POT]+=du;
   else{npot+=du;expected[PC_INPUT_BYTES]+=du*w*h;expected[PC_OUTPUT_BYTES]+=du*ew*eh;}
  }
 }
 safe();
}
int main(int argc,char**argv){assert(argc==2);trace_file=fopen(argv[1],"wb");assert(trace_file);allocate();
 for(int frame=0;frame<40;frame++){
  reset();memset(expected,0,sizeof(expected));npot=0;int active=frame%4!=0;
  #ifdef PS2_GS_CACHE_PREP_AUDIT
  ps2_pa_world_active=active;
  #endif
  for(int j=0;j<65536;j++)pixels[j]=(unsigned char)(frame*19+j*7);
  exercise(0,1,64,64,active);exercise(0,1,64,64,active);
  exercise(0,2,48,48,active);exercise(0,2,48,48,active);
  exercise(1,2,48,48,active);exercise(1,3,96,32,active);
  exercise(0,4,513,1,active);exercise(1,5,288,129,active);
  exercise(0,6,288,64,active);exercise(1,6,288,64,active);
  for(int key=20;key<60;key++)exercise(key%5==0,key,key%2?64:48,32,active);
  #ifdef PS2_GS_CACHE_PREP_AUDIT
  for(int i=0;i<PC_BUCKETS;i++)assert(ps2_pa_current.cache[i]==expected[i]);
  assert(ps2_pa_current.calls[PA_RESAMPLE]==npot);
  assert(ps2_pa_current.calls[PA_TEXTURE_PREP]==(active?50:0));
  assert(ps2_pa_current.ms[PA_TEXTURE_PREP]<1.0);
  assert(ps2_pa_current.calls[PA_OTHER_UPLOAD]==expected[PC_BASE_UPLOAD]);
  ps2_pa_world_active=0;PS2_PAFinishFrame();const ps2_page_audit_t*a=PS2_PAGet();
  assert(!a->errors&&a->calls[PA_RESAMPLE]==npot);
  for(int i=0;i<PC_BUCKETS;i++)assert(a->cache[i]==expected[i]);
  assert(!ps2_pa_current.cache[PC_TOUCH]);
  #endif
 }
 assert(fclose(trace_file)==0);
 puts("PASS:40 changing frames; actual cache hits/misses/refresh/invalid/evictions, POT and NPOT counts/bytes, outside-world exclusion, snapshot/reset, canaries");
}
"""
# Counter enum is declared with the page-audit API even in the no-observer comparison.
c='#define PS2_GS_PAGE_AUDIT\n#define PS2_PAGE_AUDIT_IMPLEMENTATION\n'+c
c=c.replace('#ifdef PS2_GS_CACHE_PREP_AUDIT\nstatic float test_clock;', 'static float test_clock;').replace('return test_clock+=.000001f;}\n#endif','return test_clock+=.000001f;}')
out=R/'build/test-cache-prep-audit';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
for mode,flags in [('normal',[]),('audit',['-DPS2_GS_CACHE_PREP_AUDIT']),('shift',['-DPS2_GS_NPOT_SHIFT_RESAMPLE']),('row',['-DPS2_GS_NPOT_SHIFT_RESAMPLE','-DPS2_GS_NPOT_ROW_RESAMPLE'])]:
 exe=out/(mode+'.exe')
 subprocess.run(['gcc','-std=c11','-O2','-I'+str(R/'source'),'-DPS2_GS_WIDE_TEXTURE_SLOT',*flags,str(src),'-o',str(exe)],check=True,env=env)
 subprocess.run([str(exe),str(out/(mode+'.trace'))],check=True,env=env)
assert (out/'normal.trace').read_bytes()==(out/'audit.trace').read_bytes()
print('PASS: A269D actual cache observer preserves every transfer descriptor and full pixel payload across2000 calls')

assert (out/'normal.trace').read_bytes()==(out/'shift.trace').read_bytes()
print('PASS: A270S full cache upload descriptors/pixel payloads match legacy across2000 changing hit/miss/refresh/eviction cases')

assert (out/'normal.trace').read_bytes()==(out/'row.trace').read_bytes()
print('PASS: A271R row/map resampling preserves every descriptor/pixel byte in2000 actual cache operations')
