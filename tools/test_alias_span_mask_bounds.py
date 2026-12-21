"""Compare the actual legacy and span-bounds alias rasterizer on the host."""
import argparse
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
HARNESS = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef unsigned char byte;
typedef struct { void *pdest; short *pz; int count; byte *ptex;
    int sfrac,tfrac,light,zi; } spanpackage_t;
static byte pixels[4096], mask[4096], texture[65536], cmap[65536];
static short depth[4096];
static byte *d_viewbuffer=pixels, *acolormap=cmap, *ps2_alias_write_mask;
static int ps2_alias_write_bounds_active,ps2_alias_write_min,ps2_alias_write_max;
static int d_aspancount,errorterm,erroradjustup,erroradjustdown,d_countextrastep,ubasestep;
static int r_zistepx,r_lstepx,a_ststepxwhole,a_sstepxfrac,a_tstepxfrac;
static struct { int skinwidth; } r_affinetridesc;
#define PS2_GS_ALIAS_WRITE_MASK
#define PS2_GS_ENTITY_OVERLAY_SPARSE
/* MACROS */
/* LEGACY */
#define PS2_GS_ALIAS_SPAN_MASK_BOUNDS
/* NEW */
typedef struct { byte p[4096],m[4096]; short z[4096]; int lo,hi,asp,err; } result;
static result expected,actual;
static void run(int test,int optimized,result *out) {
    spanpackage_t spans[9]; int i,asp,err;
    for(i=0;i<4096;i++) {
        pixels[i]=(i*17+test)%256; mask[i]=(i%113==0);
        depth[i]=(test%4==0 ? 0 : test%4==1 ? 30000 : test%4==2 ? 100 : (i*37+test)%220);
    }
    ps2_alias_write_mask=(test&4)?mask:NULL;
    ps2_alias_write_bounds_active=(test&8)!=0;
    ps2_alias_write_min=(test&16)?4096:3;
    ps2_alias_write_max=(test&16)?-1:4000;
    d_aspancount=asp=100; errorterm=err=-7;
    erroradjustup=3; erroradjustdown=11; d_countextrastep=2; ubasestep=1;
    r_zistepx=(test&32)?65536:-16384; r_lstepx=(test&128)?-93:71;
    a_ststepxwhole=test%3-1;
    a_sstepxfrac=(test&256)?65535:0;
    a_tstepxfrac=(test&512)?65535:17000;
    r_affinetridesc.skinwidth=(test&1024)?128:64;
    for(i=0;i<8;i++) {
        int offset=((test&64)?7-i:i)*512+17;
        int length=(test*13+i*29)%257;
        spans[i]=(spanpackage_t){pixels+offset,depth+offset,asp-length,texture+1024,
            50000,60000,1234,100*65536};
        err+=3; if(err>=0) {asp+=2;err-=11;} else asp++;
    }
    spans[8].count=-999999;
    if(optimized) new_spans(spans); else old_spans(spans);
    memcpy(out->p,pixels,sizeof pixels); memcpy(out->m,mask,sizeof mask);
    memcpy(out->z,depth,sizeof depth);
    out->lo=ps2_alias_write_min;out->hi=ps2_alias_write_max;
    out->asp=d_aspancount;out->err=errorterm;
}
int main(void) {
    int i;
    for(i=0;i<65536;i++) { texture[i]=(i*29)%256; cmap[i]=(i*7+i/256)%256; }
    for(i=0;i<4096;i++) {
        run(i,0,&expected);run(i,1,&actual);
        assert(memcmp(&expected,&actual,sizeof actual)==0);
    }
    puts("4096 cases passed: exact color, Z, mask, bounds and edge state");
    return 0;
}
'''


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--cc', default='gcc')
    parser.add_argument('--local-steps', action='store_true',
                        help='compare A162S against A163L local raster parameters')
    args = parser.parse_args()
    source = (ROOT / 'source/d_polyse.c').read_text()
    body = function(source, 'void D_PolysetDrawSpans8 (spanpackage_t *pspanpackage)\n{')
    macros = source[source.index('#ifdef PS2_GS_ALIAS_WRITE_MASK'):source.index('int\t\t\td_aflatcolor;')]
    harness = HARNESS.replace('/* MACROS */', macros)
    if args.local_steps:
        harness = harness.replace('/* LEGACY */', '#define PS2_GS_ALIAS_SPAN_MASK_BOUNDS\n/* LEGACY */')
        harness = harness.replace('/* NEW */', '#define PS2_GS_ALIAS_LOCAL_STEPS\n/* NEW */')
    harness = harness.replace('/* LEGACY */', body.replace('D_PolysetDrawSpans8', 'old_spans'))
    harness = harness.replace('/* NEW */', body.replace('D_PolysetDrawSpans8', 'new_spans'))
    output = ROOT / ('build/test-alias-local-steps' if args.local_steps else
                     'build/test-alias-span-mask-bounds')
    output.mkdir(parents=True, exist_ok=True)
    cfile, exe = output / 'test.c', output / 'test.exe'
    cfile.write_text(harness)
    env = os.environ.copy()
    env['PATH'] = str(Path(args.cc).resolve().parent) + os.pathsep + env['PATH']
    subprocess.run([args.cc, '-std=c99', '-O2', '-Wall', '-Wextra', str(cfile), '-o', str(exe)], check=True, env=env)
    subprocess.run([str(exe)], check=True, env=env)


if __name__ == '__main__':
    main()
