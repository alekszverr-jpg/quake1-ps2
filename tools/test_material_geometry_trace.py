"""A268D material wrappers retain all actual emitted AD values."""
import runpy,subprocess
from pathlib import Path
R=Path(__file__).resolve().parents[1]
x=runpy.run_path(str(R/'tools/test_rest_geometry_trace.py'))
c,s,function=x['c'],x['s'],x['function']
for fn in ('set_world_base_material','draw_lightmap_surface'):
 raw=function(c,'static void '+fn+'(')
 renamed=raw.replace('static void '+fn+'(', 'static void '+fn+'_material_raw(',1)
 a=s.index('#ifdef PS2_GS_WORLD_MATERIAL_AUDIT\n#undef '+fn)
 wrapper=function(s[a:],'static void '+fn+'(')
 c=c.replace(raw,'#ifdef PS2_GS_WORLD_MATERIAL_AUDIT\n'+renamed+'\n'+wrapper+'\n#else\n'+raw+'\n#endif',1)
c=c.replace('ps2_pa_world_active=0;PS2_PAFinishFrame();','''ps2_pa_world_active=0;
#ifdef PS2_GS_WORLD_MATERIAL_AUDIT
PS2_PAProbe();
#endif
PS2_PAFinishFrame();
#ifdef PS2_GS_WORLD_MATERIAL_AUDIT
assert(PS2_PAGet()->calls[PA_BASE_MATERIAL]==2400);
assert(PS2_PAGet()->calls[PA_LIGHT_MATERIAL]>1000);
assert(PS2_PAGet()->calls[PA_EMPTY]==64);
assert(PS2_PAGet()->ms[PA_PROBE]>0.128&&PS2_PAGet()->ms[PA_PROBE]<0.131);
#endif
''')
out=R/'build/test-material-geometry-trace';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
for mode,flags in [('normal',[]),('material',['-DPS2_GS_PAGE_AUDIT','-DPS2_PAGE_AUDIT_IMPLEMENTATION','-DPS2_GS_WORLD_REST_AUDIT','-DPS2_GS_WORLD_MATERIAL_AUDIT'])]:
 exe=out/(mode+'.exe');base=x['x']['x']
 args=[str(base['cc']),'-std=c11','-O2','-I'+str(R/'source'),str(src),'-lm','-DPS2_GS_WORLD_PAIR_GEOMETRY_REUSE','-DPS2_GS_WORLD_PACKET_DIRECT','-DPS2_GS_LIGHTMAP_PAGES','-DPS2_GS_LIGHTMAP_PAGES_FAST',*flags,'-o',str(exe)]
 subprocess.run(args,check=True,env=base['env']);subprocess.run([str(exe),str(out/(mode+'.ad'))],check=True,env=base['env'])
assert (out/'normal.ad').read_bytes()==(out/'material.ad').read_bytes()
print('PASS: A268D actual material wrappers preserve complete ordered AD bytes across2400 cases; active scope counts, progressing-clock probe, no accounting errors')
