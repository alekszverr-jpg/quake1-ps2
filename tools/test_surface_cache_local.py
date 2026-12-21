"""Compare actual legacy and local surface-cache drawers byte for byte."""
import argparse
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
HARNESS = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static struct { unsigned char *colormap; } vid;
static int lightleft, lightright, lightleftstep, lightrightstep;
static int r_lightwidth, r_numvblocks, sourcetstep, surfrowbytes, r_stepback;
static unsigned *r_lightptr;
static unsigned char *pbasesource, *r_sourcemax;
static void *prowdestbase;
static unsigned char palette[65536], texture[16384], expected[32768], actual[32768];
static unsigned lights[18 * 18];
#ifdef PS2_A315B
#define blocklights lights_for_test
static unsigned *lights_for_test;
static struct { const unsigned *previous_lights; } r_drawsurf;
static unsigned previous[18*18];
#endif
#define R_SURFACE_STORE_PIXEL(dest,source,light) (*(dest)=vid.colormap[((light)&0xFF00)+(source)])
#undef PS2_SURFACE_CACHE_LOCAL_DRAW
/* LEGACY */
#define PS2_SURFACE_CACHE_LOCAL_DRAW
/* LOCAL */
static unsigned seed = 0x184;
static unsigned rng(void) { seed = seed * 1664525u + 1013904223u; return seed; }
int main(void) {
 void (*legacy[4])(void) = {old_mip0, old_mip1, old_mip2, old_mip3};
 void (*local[4])(void) = {R_DrawSurfaceBlock8_mip0, R_DrawSurfaceBlock8_mip1,
                         R_DrawSurfaceBlock8_mip2, R_DrawSurfaceBlock8_mip3};
 int mip, test, i;
 for (i=0; i<65536; ++i) palette[i]=(unsigned char)(rng() >> 16);
 for (i=0; i<16384; ++i) texture[i]=(unsigned char)(rng() >> 16);
 vid.colormap=palette;
 for (mip=0; mip<4; ++mip) for (test=0; test<1024; ++test) {
  int size=16 >> mip, width=size*(1+rng()%4), height=size*(1+rng()%4);
  int x=(rng()%(width/size))*size, y=(rng()%(height/size))*size;
  int offset=rng()%8, column;
  unsigned *final_lights;
  int final_left,final_right,final_left_step,final_right_step;
  r_lightwidth=2+rng()%17; column=rng()%(r_lightwidth-1);
  r_numvblocks=test%17 ? 1+rng()%16 : 0;
  sourcetstep=width; surfrowbytes=size+rng()%65; r_stepback=width*height;
  pbasesource=texture+y*width+x; r_sourcemax=texture+width*height;
  for (i=0; i<18*18; ++i) {
   if (test%4==0) lights[i]=64+(test%64)*250;
   else if(test%4==1) lights[i]=16320-(i%64)*250; /* decreasing ramps */
   else lights[i]=64+(rng()%16257);
  }
  memset(expected,0xcc,sizeof(expected)); memset(actual,0xcc,sizeof(actual));
  r_lightptr=lights+column; lightleft=11; lightright=22;
  lightleftstep=33; lightrightstep=44; prowdestbase=expected+offset;
  legacy[mip]();
  final_lights=r_lightptr; final_left=lightleft; final_right=lightright;
  final_left_step=lightleftstep; final_right_step=lightrightstep;
  r_lightptr=lights+column; lightleft=11; lightright=22;
  lightleftstep=33; lightrightstep=44; prowdestbase=actual+offset;
#ifdef PS2_A315B
  lights_for_test=lights;
  memcpy(previous,lights,sizeof(lights));
  /* Seed the destination from an earlier lighting pass. Change one
   * corner, alternate rows, or leave the complete column reusable. */
  for (i=0;i<=r_numvblocks;i++) {
   if ((test%4==1 && i==r_numvblocks/2) || (test%4==2 && i%3==0))
    previous[i*r_lightwidth+column+(test/4)%2] ^= 0x1700;
  }
  r_drawsurf.previous_lights=NULL;
  r_lightptr=previous+column;
  legacy[mip]();
  r_lightptr=lights+column;
  r_drawsurf.previous_lights=test%4==3 ? NULL : previous;
  prowdestbase=actual+offset;
#endif
  local[mip]();
  if (memcmp(expected,actual,sizeof(actual))) {
   fprintf(stderr,"pixel mismatch: mip=%d case=%d\n",mip,test); return 1;
  }
  assert(r_lightptr==final_lights && lightleft==final_left && lightright==final_right);
  assert(lightleftstep==final_left_step && lightrightstep==final_right_step);
 }
 puts("PASS: 4096 cache-drawer cases, all mips, light ramps, wrapping, padding and final state");
 return 0;
}
'''


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--cc', default='gcc')
    args = parser.parse_args()
    source = (ROOT / 'source/r_surf.c').read_text()
    blocks = [function(source, f'void R_DrawSurfaceBlock8_mip{mip} (void)\n{{') for mip in range(4)]
    legacy = '\n'.join(block.replace(f'R_DrawSurfaceBlock8_mip{mip}', f'old_mip{mip}') for mip, block in enumerate(blocks))
    helper = function(source, 'static inline __attribute__((always_inline)) void R_DrawSurfaceBlock8Local(int shift)')
    harness = HARNESS.replace('/* LEGACY */', legacy).replace('/* LOCAL */', helper+'\n'+'\n'.join(blocks))
    out = ROOT / 'build/test-surface-cache-local'
    out.mkdir(parents=True, exist_ok=True)
    cfile = out / 'test.c'
    cfile.write_text(harness)
    env = os.environ.copy()
    env['PATH'] = str(Path(args.cc).resolve().parent) + os.pathsep + env['PATH']
    # The original drawer uses 32-bit signed wraparound on EE interpolation.
    for mode in ('test', 'unroll4', 'a315b'):
        exe = out / (mode + '.exe')
        flags = ['-DPS2_SURFACE_CACHE_UNROLL4'] if mode != 'test' else []
        if mode == 'a315b':
            flags.append('-DPS2_A315B')
        subprocess.run([args.cc, '-std=c99', '-O2', '-fwrapv', *flags, str(cfile), '-o', str(exe)], env=env, check=True)
        subprocess.run([str(exe)], env=env, check=True)


if __name__ == '__main__':
    main()
