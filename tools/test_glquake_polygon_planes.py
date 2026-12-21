"""Exercise production polygon attributes at rounded GS coordinates."""
import os
from pathlib import Path
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
helper = function((ROOT / 'source/d_edge.c').read_text(),
                  'static void PS2_GS_WorldPolygonPlanes')
prefix = r'''
#include <assert.h>
#include <stdint.h>
#include <math.h>
#include <stdio.h>
typedef struct {uint16_t x,y;float s,t,q,lightmap_s,lightmap_t;} ps2_gs_screen_vertex_t;
static float d_ziorigin,d_zistepu,d_zistepv;
static float d_sdivzorigin,d_sdivzstepu,d_sdivzstepv;
static float d_tdivzorigin,d_tdivzstepu,d_tdivzstepv;
static int sadjust,tadjust;
static void near(float a,double b){assert(fabs(a-b)<.000003*(1+fabs(b)));}
'''
main = r'''
int main(void){
 int old_errors=0;
 for(int mip=0;mip<4;mip++)for(int trial=0;trial<4000;trial++){
  int tw=128,th=64,min_s=-96,min_t=48,lmw=8,lmh=16;
  float so=-2,to=1;
  /* One geometric plane represented by independently rounded fan vertices.
   * Perspective S/Q is derived analytically, not from the rounded fan. */
  double zu=.000003,zv=.000007,zo=.002;
  double su=.000015,sv=-.000021,ss=.12;
  double tu=-.00001,tv=.000035,tt=-.07;
  d_ziorigin=zo;d_zistepu=zu;d_zistepv=zv;
  d_sdivzorigin=ss/(1<<mip);d_sdivzstepu=su/(1<<mip);d_sdivzstepv=sv/(1<<mip);
  d_tdivzorigin=tt/(1<<mip);d_tdivzstepu=tu/(1<<mip);d_tdivzstepv=tv/(1<<mip);
  sadjust=-(65536*min_s)/(1<<mip);tadjust=-(65536*min_t)/(1<<mip);
  float px=10+trial%600+.027f,py=3+trial%170+.029f;
  ps2_gs_screen_vertex_t v={0};
  v.x=(uint16_t)((px+2048)*16+.5f);v.y=(uint16_t)((py+2048)*16+.5f);
  double x=((int)v.x-32768)/16.,y=((int)v.y-32768)/16.;
  double q=zo+x*zu+y*zv,rs=ss+x*su+y*sv,rt=tt+x*tu+y*tv;
  float old_q=zo+px*zu+py*zv;
  if(fabs(old_q-q)*10737418235.>100)old_errors++;
  PS2_GS_WorldPolygonPlanes(&v,tw,th,lmw,lmh,min_s,min_t,mip,so,to);
  near(v.q,q);near(v.s,rs/tw-q*so);near(v.t,rt/th-q*to);
  near(v.lightmap_s,(rs-q*min_s+q*8)/(16*lmw));
  near(v.lightmap_t,(rt-q*min_t+q*8)/(16*lmh));
  /* Shared XY must give identical attributes despite old clip provenance. */
  ps2_gs_screen_vertex_t b=v;b.q=999;b.s=-37;b.lightmap_s=83;
  PS2_GS_WorldPolygonPlanes(&b,tw,th,lmw,lmh,min_s,min_t,mip,so,to);
  assert(b.q==v.q && b.s==v.s && b.t==v.t);
  assert(b.lightmap_s==v.lightmap_s && b.lightmap_t==v.lightmap_t);
 }
 assert(old_errors>12000);
 puts("PASS: 16000 rounded polygon vertices match analytic depth/raw/lightmap planes across four mips; old pre-round depth reproduces mismatch");
}
'''
out = ROOT / 'build/test-glquake-polygon-planes'
out.mkdir(parents=True, exist_ok=True)
cfile = out / 'test.c'
cfile.write_text(prefix + helper + main)
cc = Path('C:/msys64/mingw64/bin/gcc.exe')
env = os.environ.copy()
env['PATH'] = str(cc.parent) + os.pathsep + env['PATH']
exe = out / 'test.exe'
subprocess.run([str(cc), '-std=c99', '-O2', str(cfile), '-lm', '-o', str(exe)], check=True, env=env)
subprocess.run([str(exe)], check=True, env=env)
