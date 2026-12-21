"""Compare production alias spans before/after exact hidden-prefix skipping."""
from pathlib import Path
import os
import subprocess
from test_alias_span_mask_bounds import HARNESS
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT/'source/d_polyse.c').read_text()
body = function(source,'void D_PolysetDrawSpans8 (spanpackage_t *pspanpackage)\n{')
macros = source[source.index('#ifdef PS2_GS_ALIAS_WRITE_MASK'):source.index('int\t\t\td_aflatcolor;')]
lazy = (ROOT/'source/ps2_world_lazy.h').read_text().replace('#define PS2_LAZY_PIXELS (640 * 256)', '#define PS2_LAZY_PIXELS 8192')
setup = '#define PS2_GS_WORLD_LAZY_COLOR\n'+lazy+'''
unsigned char ps2_lazy_mask[PS2_LAZY_PIXELS/8];
int ps2_lazy_active,ps2_lazy_raster;
static int partial_skips,full_skips;
'''
h = HARNESS.replace('pixels[4096], mask[4096], texture[65536]', 'pixels[8192], mask[8192], texture[262144]')
h = h.replace('depth[4096]', 'depth[8192]').replace('byte p[4096],m[4096]; short z[4096];',
    'byte p[8192],m[8192],lazy[PS2_LAZY_PIXELS/8]; short z[8192];')
h = h.replace('for(i=0;i<4096;i++) {\n        pixels', 'for(i=0;i<8192;i++) {\n        pixels')
h = h.replace('/* MACROS */',setup+macros)
h = h.replace('/* LEGACY */','#define PS2_GS_ALIAS_SPAN_MASK_BOUNDS\n#define PS2_GS_ALIAS_LOCAL_STEPS\n'+body.replace('D_PolysetDrawSpans8','old_spans'))
new = body.replace('D_PolysetDrawSpans8','new_spans')
new = new.replace('/* No writes, so no bounds', 'full_skips++;\n\t\t\t\t\t/* No writes, so no bounds')
new = new.replace('int s_total =', 'partial_skips++;\n\t\t\t\t\tint s_total =')
h = h.replace('/* NEW */','#define PS2_ALIAS_Z_PREFIX_SKIP\n'+new)
h = h.replace('ps2_alias_write_mask=(test&4)?mask:NULL;', '''
    ps2_lazy_active=(test&2048)!=0;
    for(i=0;i<PS2_LAZY_PIXELS/8;i++) ps2_lazy_mask[i]=
        test%3==0?255:test%3==1?0:(i*31+test)%256;
    ps2_alias_write_mask=(test&4)?mask:NULL;''')
h = h.replace('int offset=((test&64)?7-i:i)*512+17;', 'int offset=((test&64)?7-i:i)*768+17+(test&7);')
h = h.replace('int length=(test*13+i*29)%257;', '''int length=(test*13+i*29)%642;
        if(test>=4096){
            int prefix=(test/7+i*11)%(length+1);
            for(int j=0;j<length;j++)depth[offset+j]=j<prefix?32767:-32768;
            if(prefix<length && test%2==0)
                depth[offset+prefix]=(100*65536+r_zistepx*prefix)>>16;
        }''')
h = h.replace('texture+1024,', 'texture+65536,')
h = h.replace('r_affinetridesc.skinwidth=(test&1024)?128:64;', '''r_affinetridesc.skinwidth=(test&1024)?128:64;
    if(test&8192)a_tstepxfrac=0;
    if(test&16384){a_sstepxfrac=(test*173+37)&65535;a_tstepxfrac=(test*271+53)&65535;}''')
h = h.replace('50000,60000,1234,100*65536', '((test*317+i*31)&65535),((test*479+i*53)&65535),1234,100*65536')
h = h.replace('memcpy(out->p,pixels,sizeof pixels);','memcpy(out->lazy,ps2_lazy_mask,sizeof ps2_lazy_mask);\n    memcpy(out->p,pixels,sizeof pixels);')
h = h.replace('for(i=0;i<65536;i++) { texture[i]=(i*29)%256; cmap[i]=(i*7+i/256)%256; }',
    'for(i=0;i<262144;i++)texture[i]=(i*29)%256;\n    for(i=0;i<65536;i++)cmap[i]=(i*7+i/256)%256;')
h = h.replace('for(i=0;i<4096;i++) {\n        run', 'for(i=0;i<32768;i++) {\n        run')
h = h.replace('puts("4096 cases passed: exact color, Z, mask, bounds and edge state");',
    'assert(partial_skips && full_skips);\n    printf("PASS: 32768 production span comparisons; %d partial and %d full hidden prefixes; exact color/Z/alias/lazy masks/bounds/edge state\\n",partial_skips,full_skips);')
out = ROOT/'build/test-alias-z-prefix'
out.mkdir(exist_ok=True)
(out/'test.c').write_text(h)
env = os.environ.copy()
env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2','-Wall',str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env)
subprocess.run([str(out/'test.exe')],check=True,env=env)
