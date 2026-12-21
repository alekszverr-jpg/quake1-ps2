"""Compare the real tile generator with the real Software span over all phases."""
from pathlib import Path
import os, re, subprocess
from test_viewmodel_full_capture import function
root = Path(__file__).resolve().parents[1]
gs = (root/'source/ps2_gs.c').read_text()
decl = re.search(r'static unsigned char turbulent_tile\[[^;]+;', gs).group()
constants = (root/'source/d_iface.h').read_text()
size = int(re.search(r'#define\s+TILE_SIZE\s+(\d+)', constants)[1])
cycle = int(re.search(r'#define\s+CYCLE\s+(\d+)', constants)[1])
c = r'''
#include <assert.h>
#include <string.h>
#include <stdio.h>
typedef unsigned char byte, pixel_t;
#define SPEED 20
static struct {double time;} cl;
static int sintable[256];
static int r_turb_s,r_turb_t,r_turb_sstep,r_turb_tstep,r_turb_spancount;
static int *r_turb_turb;
static byte *r_turb_pdest,*r_turb_pbase;
'''+f'\n#define TILE_SIZE {size}\n#define CYCLE {cycle}\n'+decl+'\n'
c += function((root/'source/r_surf.c').read_text(), 'void R_GenTurbTile (')
c += function((root/'source/d_scan.c').read_text(), 'void D_DrawTurbulent8Span (void)\n{')
c += r'''
int main(void) {
 byte base[4096], row[128];
 struct {byte before[64], tile[sizeof(turbulent_tile)], after[64];} guarded;
 for(int i=0;i<4096;i++) base[i]=(i*73+i/64*19)&255;
 for(int i=0;i<256;i++) sintable[i]=((i%128)*7919)&0xfffff;
 assert(sizeof(turbulent_tile)==TILE_SIZE*TILE_SIZE);
 for(int phase=0;phase<128;phase++) {
  memset(&guarded,0xa5,sizeof(guarded)); cl.time=(phase+0.25)/SPEED;
  R_GenTurbTile(base,guarded.tile);
  for(int i=0;i<64;i++) assert(guarded.before[i]==0xa5 && guarded.after[i]==0xa5);
  for(int y=0;y<128;y++) {
   r_turb_pbase=base; r_turb_pdest=row; r_turb_turb=sintable+phase;
   r_turb_s=0; r_turb_t=y<<16; r_turb_sstep=65536; r_turb_tstep=0; r_turb_spancount=128;
   D_DrawTurbulent8Span(); assert(!memcmp(row,guarded.tile+y*128,128));
  }
 }
 puts("PASS: 128 phases, 2097152 texels match Software; buffer guards intact");
}
'''
out=root/'build/test-turbulent-tile'; out.mkdir(parents=True,exist_ok=True)
(out/'test.c').write_text(c)
cc=Path('C:/msys64/mingw64/bin/gcc.exe'); env=os.environ.copy(); env['PATH']=str(cc.parent)+os.pathsep+env['PATH']
subprocess.run([str(cc),'-std=c99','-O2',str(out/'test.c'),'-o',str(out/'test.exe')],check=True,env=env)
subprocess.run([str(out/'test.exe')],check=True,env=env)
