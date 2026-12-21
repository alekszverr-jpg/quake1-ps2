"""Exclusive scopes and empty-scope probe with a deterministic clock."""
import runpy,subprocess
from pathlib import Path
R=Path(__file__).resolve().parents[1]
x=runpy.run_path(str(R/'tools/test_world_rest_audit.py'))
c=x['c'];s=x['s'];function=x['function']
c=c[:c.index('int main(void)')]
c='#define PS2_GS_WORLD_MATERIAL_AUDIT\n'+c
# Exercise both production material wrappers around fake work with nested children.
c+='typedef struct {int unused;} gs_texture_slot_t;\n'
c+=r"""
static void set_world_base_material_material_raw(const gs_world_batch_surface_t*g,const gs_texture_slot_t*t){
 (void)g;(void)t;now+=.003f;send_world_state_packet(world_pair_dma,4);
}
static void draw_lightmap_surface_material_raw(const gs_world_batch_surface_t*s){
 now+=.004f;double started=PS2_PANow();now+=.002f;PS2_PAMark(PA_FILL,started);
 draw_world_surface_geometry(s,1);
}
"""
for fn in ('set_world_base_material','draw_lightmap_surface'):
 a=s.index('#ifdef PS2_GS_WORLD_MATERIAL_AUDIT\n#undef '+fn)
 c+=function(s[a:],'static void '+fn+'(')+'\n'
c+=r"""
int main(void){
 gs_world_batch_surface_t surface={0};gs_texture_slot_t slot={0};
 events=0;set_world_base_material(&surface,&slot);assert(events==123&&!ps2_pa_current.calls[PA_BASE_MATERIAL]);
 now=0;ps2_pa_world_active=1;
 double begin=PS2_PANow();
 set_world_base_material(&surface,&slot);draw_lightmap_surface(&surface);
 /* Cache scope includes a nested upload; only preparation belongs to CACHE. */
 double children=PS2_PAWorkChildren(),started=PS2_PANow();now+=.005f;
 double upload=PS2_PANow();now+=.007f;PS2_PAMark(PA_OTHER_UPLOAD,upload);
 PS2_PAEndScope(PA_TEXTURE_PREP,started,children);
 started=PS2_PANow();now+=.001f;PS2_PAMark(PA_GROUP,started);
 PS2_PAMark(PA_WORLD,begin);ps2_pa_world_active=0;
 assert(fabs(ps2_pa_current.ms[PA_BASE_MATERIAL]-3)<.01);
 assert(fabs(ps2_pa_current.ms[PA_LIGHT_MATERIAL]-4)<.01);
 assert(fabs(ps2_pa_current.ms[PA_TEXTURE_PREP]-5)<.01);
 assert(fabs(ps2_pa_current.ms[PA_GROUP]-1)<.01);
 assert(fabs(ps2_pa_current.ms[PA_WORLD]-PS2_PAWorkChildren())<.01);
 double world=ps2_pa_current.ms[PA_WORLD],work=PS2_PAWorkChildren();
 PS2_PAProbe();assert(ps2_pa_current.calls[PA_EMPTY]==64&&ps2_pa_current.calls[PA_PROBE]==1);
 assert(ps2_pa_current.ms[PA_WORLD]==world&&PS2_PAWorkChildren()==work);
 /* Constant fake clock: empty scopes and full probe both cost zero here. */
 assert(ps2_pa_current.ms[PA_EMPTY]==0&&ps2_pa_current.ms[PA_PROBE]==0);
 PS2_PAFinishFrame();assert(!PS2_PAGet()->errors&&PS2_PAGet()->calls[PA_BASE_MATERIAL]==1);
 PS2_PAFinishFrame();assert(!PS2_PAGet()->calls[PA_EMPTY]&&!PS2_PAGet()->calls[PA_BASE_MATERIAL]);
 PS2_PAEndScope(-1,now,0);PS2_PAFinishFrame();assert(PS2_PAGet()->errors==1);
 puts("PASS: actual base/lightmap wrappers, cache nested-upload partition, grouping, full world sum, outside-world exclusion,64 empty scopes outside WORLD, invalid bucket, snapshot/reset");
}
"""
out=R/'build/test-material-audit';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c);exe=out/'test.exe'
subprocess.run(['gcc','-std=c11','-O2','-I'+str(R/'source'),str(src),'-lm','-o',str(exe)],check=True,env=x['x']['env'])
subprocess.run([str(exe)],check=True,env=x['x']['env'])
