"""Actual paired geometry: atlas changes only ST/material, retaining XYZ/Q order."""
import runpy,subprocess
from pathlib import Path
R=Path(__file__).resolve().parents[1]
x=runpy.run_path(str(R/'tools/test_world_pair_geometry_reuse.py'));s=x['s'];function=x['function']
setup=x['setup'].replace('event(size);for(int i=0;i<size*2;i++)event(p[i]);packets++;',
 'for(int i=2;i<size*2;i+=2){event(p[i+1]==st||p[i+1]==tex0_1||p[i+1]==clamp_1?0:p[i]);event(p[i+1]);}packets++;')
setup=setup.replace('static uint64 trace_hash=', 'static FILE *full_file;static uint64 full_hash=1469598103934665603ULL;static unsigned page_lookups;\nstatic uint64 trace_hash=')
setup=setup.replace('packets++;', 'if(full_file)assert(fwrite(p+2,16,size-1,full_file)==(size_t)(size-1));for(int j=2;j<size*2;j++)full_hash=(full_hash^p[j])*1099511628211ULL;packets++;')
wrappers=x['wrappers'].replace('flush_world_pair_packet();uploads++;event(0xFEED);event(a);event(w);event(h);event(n);',
 'flush_world_pair_packet();uploads++;world_lm_page_resident=-1;')
helpers=r"""
#include "ps2_lightmap_pages.h"
static ps2_lm_page_plan_t world_lm_page_plan={.pages=1};
static unsigned world_lm_page_pixels[128*128];
static int world_lm_page_resident=-1;
static unsigned world_lm_page_uploads,world_lm_page_draws,world_lm_page_fallbacks;
static const ps2_lm_page_rect_t *world_lightmap_page_rect(const gs_world_batch_surface_t *surface){
 static ps2_lm_page_rect_t r;page_lookups++;
 if(surface->brush||surface->span_count>0||surface->lightmap_width<=0)return NULL;
 r=(ps2_lm_page_rect_t){staged_pixels,0,5,7,surface->lightmap_width,surface->lightmap_height};return &r;
}
static void upload_lightmap_stream(uint32 a,int w,int h,const uint32*p);
"""+function(s,'static int texture_log2(')+'\n'+function(s,'static uint64 pack_world_lightmap_st(')
fast_start=s.index('typedef struct { float width, height, x, y; int active; } ps2_lm_page_transform_t;')
fast_end=s.index('\n#endif',fast_start)
helpers+='\n#ifdef PS2_GS_LIGHTMAP_PAGES_FAST\n'+s[fast_start:fast_end]+'\n#endif\n'
main=x['main'].replace('%llu %d %d %d %d\\n','%llu %d %d %d %d %llu %u\\n').replace('root_calls,coalescer_calls);','root_calls,coalescer_calls,(unsigned long long)full_hash,page_lookups);')
main=main.replace('int main(void){', 'int main(int argc,char **argv){assert(argc==2);full_file=fopen(argv[1],"wb");assert(full_file);').replace(' printf("%llu', ' assert(fclose(full_file)==0);\n printf("%llu')
# Normal stream wrapper for standalone/rejected page cases in the production draw.
wrappers+='\nstatic void upload_lightmap_stream(uint32 a,int w,int h,const uint32*p){upload_image(a,64,0,w,h,(void*)p,w*h*4); }\n'
c='\n'.join((x['prefix'],x['harness'],x['macros'],setup,helpers,x['coalescer'],x['cache'],wrappers,x['builder'],x['span_draw'],x['center'],x['geometry'],x['rest'],main))
out=R/'build/test-lightmap-page-geometry';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c);results=[]
exact=out/'exact.c'
exact.write_text(c.replace('#define PS2_GS_WORLD_SUBPIXEL_GUARD',''))
for mode in ('normal','pages','fast','a317w','a320g','a317w-exact','a320g-exact'):
 variant=mode.split('-')[0]
 exe=out/(mode+'.exe');args=[str(x['cc']),'-std=c11','-O2','-I'+str(R/'source'),str(exact if mode.endswith('-exact') else src),'-lm','-DPS2_GS_WORLD_PAIR_GEOMETRY_REUSE','-DPS2_GS_WORLD_PACKET_DIRECT','-o',str(exe)]
 if mode != 'normal':args.append('-DPS2_GS_LIGHTMAP_PAGES')
 if variant=='a320g':args.append('-DPS2_A320G')
 if variant in ('a317w','a320g'):args.append('-DPS2_A317W')
 if variant in ('fast','a317w','a320g'):args.append('-DPS2_GS_LIGHTMAP_PAGES_FAST')
 subprocess.run(args,check=True,env=x['env']);results.append(subprocess.check_output([str(exe),str(out/(mode+'.ad'))],env=x['env']).split())
assert results[0][0]==results[1][0],results
assert results[0][3]==results[1][3],results
assert results[1][:6]==results[2][:6],results
assert (out/'pages.ad').read_bytes()==(out/'fast.ad').read_bytes()
assert (out/'fast.ad').read_bytes()==(out/'a317w.ad').read_bytes()
assert (out/'a317w.ad').read_bytes()==(out/'a320g.ad').read_bytes()
assert (out/'a317w-exact.ad').read_bytes()==(out/'a320g-exact.ad').read_bytes()
assert (out/'a320g-exact.ad').stat().st_size>0
print('PASS: A320G matches A317W with exact and guarded coverage')
print('PASS: A317W fan reuse preserves the full fast packet stream')
assert int(results[2][6])*3<int(results[1][6]),results
print('PASS: A264F complete ordered AD values including ST match A262P; page lookups',results[1][6].decode(),'->',results[2][6].decode())
print('PASS:2400 actual paired/coverage/cache cases, normalized AD retains exact XYZ/Q and other register order; only ST/TEX0/CLAMP differ, page and legacy standalone paths, packet canaries')
