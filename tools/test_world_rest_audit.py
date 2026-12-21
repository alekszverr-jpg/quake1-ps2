"""Actual state send/geometry wrapper: exclusive time and command equivalence."""
import runpy, subprocess
from pathlib import Path
R=Path(__file__).resolve().parents[1]
x=runpy.run_path(str(R/'tools/test_page_audit.py'))
s,c,function=x['s'],x['c'],x['function']
c=c[:c.index('static void draw_world_batch_pa_raw(void)')]
c=c.replace('#define PS2_GS_PAGE_AUDIT', '#define PS2_GS_WORLD_REST_AUDIT\n#define PS2_GS_PAGE_AUDIT',1)
c+=function(s,'static void send_world_state_packet(void *packet, int qwords)')+'\n'
c+='typedef struct {int unused;} gs_world_batch_surface_t;\n'
c+=r"""
static void draw_world_surface_geometry_rest_raw(const gs_world_batch_surface_t *s,int lightmap){
 (void)s;assert(lightmap==1);now+=.004f;
 world_pair_writes=3;flush_world_pair_packet();
 send_world_state_packet(world_pair_dma,4);now+=.001f;
}
"""
a=s.index('#ifdef PS2_GS_WORLD_REST_AUDIT\n#undef draw_world_surface_geometry')
c+=function(s[a:],'static void draw_world_surface_geometry(')+'\n'
c+=r"""
static void draw_world_batch_pa_raw(void){
 double started=PS2_PANow();now+=.002f;PS2_PAMark(PA_PLAN,started);
 started=PS2_PANow();now+=.003f;PS2_PAMark(PA_FILL,started);
 gs_world_batch_surface_t surface={0};draw_world_surface_geometry(&surface,1);
 send_world_state_packet(world_pair_dma,4);now+=.004f;
}
"""
c+=function(s[s.index('#undef draw_world_batch'):],'static void draw_world_batch(void)')
c+=r"""
int main(void){
 uint64 expected[8];for(int i=0;i<8;i++)expected[i]=world_pair_dma[i]=123+i;
 events=0;send_world_state_packet(world_pair_dma,4);
 assert(events==123&&received_size==4&&!memcmp(expected,received,sizeof(expected)));
 assert(!ps2_pa_current.calls[PA_STATE_WAIT]);
 /* Outside-world geometry also adds no scope, although it sends the same packets. */
 gs_world_batch_surface_t surface={0};events=0;draw_world_surface_geometry(&surface,1);
 assert(events==123123&&!ps2_pa_current.calls[PA_GEOMETRY]);
 now=0;events=0;draw_world_batch();assert(events==123123123);
 PS2_PAFinishFrame();const ps2_page_audit_t*a=PS2_PAGet();assert(!a->errors);
 assert(fabs(a->ms[PA_WORLD]-32)<.01);
 assert(fabs(a->ms[PA_GEOMETRY]-5)<.01&&a->calls[PA_GEOMETRY]==1);
 assert(fabs(a->ms[PA_STATE_CACHE]-2)<.01&&fabs(a->ms[PA_STATE_SEND]-4)<.01&&fabs(a->ms[PA_STATE_WAIT]-6)<.01);
 assert(a->calls[PA_STATE_WAIT]==2);
 double rest=a->ms[PA_WORLD]-a->ms[PA_PLAN]-a->ms[PA_FILL]-a->ms[PA_GEOMETRY]-PS2_PAChildTime();
 /* Current counters reset at snapshot; subtract the completed children explicitly. */
 rest-=a->ms[PA_PACKET_CACHE]+a->ms[PA_PACKET_DMA]+a->ms[PA_STATE_CACHE]+a->ms[PA_STATE_SEND]+a->ms[PA_STATE_WAIT];
 assert(fabs(rest-4)<.01);
 PS2_PAFinishFrame();assert(!PS2_PAGet()->calls[PA_GEOMETRY]&&!PS2_PAGet()->calls[PA_STATE_WAIT]);
 now=0;PS2_PAEndGeometry(1,0);PS2_PAFinishFrame();assert(PS2_PAGet()->errors==1);
 puts("PASS: actual state/geometry/world wrappers; unchanged commands and packet bytes, outside-world exclusion, nested packet/state times subtracted once, exclusive partition and snapshot/reset");
}
"""
out=R/'build/test-world-rest-audit';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
exe=out/'test.exe'
subprocess.run(['gcc','-std=c11','-O2','-I'+str(R/'source'),str(src),'-lm','-o',str(exe)],check=True,env=x['env'])
subprocess.run([str(exe)],check=True,env=x['env'])
