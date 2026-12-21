"""Differentially check actual alias spans and lazy foreground mask batching."""
from pathlib import Path
import os
import subprocess
from test_alias_span_mask_bounds import HARNESS
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT/'source/d_polyse.c').read_text()
body = function(source,'void D_PolysetDrawSpans8 (spanpackage_t *pspanpackage)\n{')
macros = source[source.index('#ifdef PS2_GS_ALIAS_WRITE_MASK'):source.index('int\t\t\td_aflatcolor;')]
lazy = (ROOT/'source/ps2_world_lazy.h').read_text()
# A compact valid framebuffer exercises the same production helper and mask
# boundaries without repeatedly copying the full PS2 framebuffer in the test.
lazy = lazy.replace('#define PS2_LAZY_PIXELS (640 * 256)', '#define PS2_LAZY_PIXELS 4096')
setup = '#define PS2_GS_WORLD_LAZY_COLOR\n'+lazy+'''
unsigned char ps2_lazy_mask[PS2_LAZY_PIXELS/8];
int ps2_lazy_active,ps2_lazy_raster;
'''
h = HARNESS.replace('/* MACROS */',setup+macros)
h = h.replace('/* LEGACY */','#define PS2_GS_ALIAS_SPAN_MASK_BOUNDS\n#define PS2_GS_ALIAS_LOCAL_STEPS\n'+body.replace('D_PolysetDrawSpans8','old_spans'))
h = h.replace('/* NEW */','#define PS2_ALIAS_MASK_BATCH\n'+body.replace('D_PolysetDrawSpans8','new_spans'))
h = h.replace('byte p[4096],m[4096];','byte p[4096],m[4096],lazy[PS2_LAZY_PIXELS/8];')
h = h.replace('ps2_alias_write_mask=(test&4)?mask:NULL;', '''
    ps2_lazy_active=(test&2048)!=0;
    for(i=0;i<PS2_LAZY_PIXELS/8;i++) ps2_lazy_mask[i]=
        test%3==0?255:test%3==1?0:(i*31+test)%256;
    ps2_alias_write_mask=(test&4)?mask:NULL;''')
h = h.replace('int offset=((test&64)?7-i:i)*512+17;', 'int offset=((test&64)?7-i:i)*512+17+(test&7);')
h = h.replace('int length=(test*13+i*29)%257;', '''int length=(test*13+i*29)%257;
        if(i==7 && (test&1024)) offset=4096-length;''')
h = h.replace('memcpy(out->p,pixels,sizeof pixels);','memcpy(out->lazy,ps2_lazy_mask,sizeof ps2_lazy_mask);\n    memcpy(out->p,pixels,sizeof pixels);')
h = h.replace('4096 cases passed: exact color, Z, mask, bounds and edge state',
              '4096 production span cases: exact color, Z, alias/lazy masks, bounds and edge state; all mask-bit alignments, end boundary, holes and inactive masking')
out = ROOT/'build/test-alias-mask-batch'
out.mkdir(exist_ok=True)
(out/'test.c').write_text(h)
env = os.environ.copy()
env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-std=c99','-O2','-Wall','-Wextra',str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env)
subprocess.run([str(out/'test.exe')],check=True,env=env)
