"""Actual full paired geometry, with A267D scopes enabled: exact AD bytes."""
import runpy,subprocess
from pathlib import Path
R=Path(__file__).resolve().parents[1]
x=runpy.run_path(str(R/'tools/test_lightmap_page_geometry.py'))
c,s,function=x['c'],x['s'],x['function']
prefix='''
#include "ps2_page_audit.h"
#ifdef PS2_GS_PAGE_AUDIT
static float fake_clock;float Sys_FloatTime(void){return fake_clock+=.000001f;}
#endif
'''
c=prefix+c
marker='static void flush_world_pair_packet(void)'
a=c.index(marker)
helper='''
#define DMA_CHANNEL_GIF 2
static void ps2_flush_cache(int n){assert(n==0);}
static void dma_channel_send_normal(int ch,void *p,int n,int a,int b){assert(ch==2&&!a&&!b);send(p,n);}
static void dma_channel_wait(int ch,int n){assert(ch==2&&!n);}
#ifdef PS2_GS_WORLD_REST_AUDIT
'''+function(s,'static void send_world_state_packet(void *packet, int qwords)')+'''
#undef SEND_GS_PACKET
#define SEND_GS_PACKET(NAME) send_world_state_packet(NAME, NAME##_dma_size)
#endif
'''
c=c[:a]+helper+c[a:]
needle='static void draw_world_surface_geometry(const gs_world_batch_surface_t *surface,int lightmap)\n{'
assert needle in c
c=c.replace(needle,'''#ifdef PS2_GS_WORLD_REST_AUDIT
#define draw_world_surface_geometry draw_world_surface_geometry_rest_raw
#endif
'''+needle,1)
a=s.index('#ifdef PS2_GS_WORLD_REST_AUDIT\n#undef draw_world_surface_geometry')
wrapper=function(s[a:],'static void draw_world_surface_geometry(')
needle='static void draw_lightmap_surface('
a=c.index(needle)
c=c[:a]+'''
#ifdef PS2_GS_WORLD_REST_AUDIT
#undef draw_world_surface_geometry
'''+wrapper+'\n#endif\n'+c[a:]
c=c.replace('int main(int argc,char **argv){','''int main(int argc,char **argv){
#ifdef PS2_GS_WORLD_REST_AUDIT
ps2_pa_world_active=1;
#endif
''')
c=c.replace('assert(fclose(full_file)==0);','''
#ifdef PS2_GS_WORLD_REST_AUDIT
ps2_pa_world_active=0;PS2_PAFinishFrame();assert(!PS2_PAGet()->errors);
assert(PS2_PAGet()->calls[PA_GEOMETRY]>1000&&PS2_PAGet()->calls[PA_STATE_WAIT]>0);
#endif
assert(fclose(full_file)==0);
''')
out=R/'build/test-rest-geometry-trace';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
for mode,flags in [('normal',[]),('rest',['-DPS2_GS_PAGE_AUDIT','-DPS2_PAGE_AUDIT_IMPLEMENTATION','-DPS2_GS_WORLD_REST_AUDIT'])]:
 exe=out/(mode+'.exe')
 args=[str(x['x']['cc']),'-std=c11','-O2','-I'+str(R/'source'),str(src),'-lm','-DPS2_GS_WORLD_PAIR_GEOMETRY_REUSE','-DPS2_GS_WORLD_PACKET_DIRECT','-DPS2_GS_LIGHTMAP_PAGES','-DPS2_GS_LIGHTMAP_PAGES_FAST',*flags,'-o',str(exe)]
 subprocess.run(args,check=True,env=x['x']['env']);subprocess.run([str(exe),str(out/(mode+'.ad'))],check=True,env=x['x']['env'])
assert (out/'normal.ad').read_bytes()==(out/'rest.ad').read_bytes()
print('PASS: A267D actual state macro and geometry wrapper preserve full ordered AD bytes across2400 paired/coverage/span/fallback cases with active timing and no accounting errors')
