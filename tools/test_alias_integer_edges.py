"""Compare production alias edge setup with and without integer division."""
from pathlib import Path
import os
import subprocess
from test_viewmodel_full_capture import function

ROOT = Path(__file__).resolve().parents[1]
poly = (ROOT/'source/d_polyse.c').read_text()
mathlib = (ROOT/'source/mathlib.c').read_text()
prefix = r'''
#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
typedef int fixed8_t;
typedef struct {int quotient,remainder;} adivtab_t;
static adivtab_t adivtab[32*32] = {
'''+(ROOT/'source/adivtab.h').read_text()+r'''
};
static int errorterm,ubasestep,erroradjustup,erroradjustdown;
static void Sys_Error(const char *fmt,...) { (void)fmt; abort(); }
'''
body = function(poly, 'void D_PolysetSetUpForLineScan(')
parts = [prefix, function(mathlib,'void FloorDivMod ('),
         '#undef PS2_ALIAS_INTEGER_EDGES',body.replace('D_PolysetSetUpForLineScan(', 'Reference('),
         '#define PS2_ALIAS_INTEGER_EDGES',body.replace('D_PolysetSetUpForLineScan(', 'Optimized(')]
parts.append(r'''
static unsigned comparisons;
static void check(int dx,int dy) {
 int q,r,d,e,i,x1=0,x2=0,err1,err2;
 Reference(0,0,dx,dy);q=ubasestep;r=erroradjustup;d=erroradjustdown;e=errorterm;
 Optimized(0,0,dx,dy);
 assert(q==ubasestep && r==erroradjustup && d==erroradjustdown && e==errorterm);
 /* Compare the integer edge walk, including carry placement, for short edges. */
 if(dy<=576 && dx>=-2048 && dx<=2048) {
  err1=err2=-1;
  for(i=0;i<dy;i++) {
   err1+=r;err2+=erroradjustup;x1+=q;x2+=ubasestep;
   if(err1>=0) {x1++;err1-=d;}
   if(err2>=0) {x2++;err2-=erroradjustdown;}
   assert(x1==x2 && err1==err2);
  }
  assert(x1==dx);
 }
 comparisons++;
}
int main(void) {
 int dx,dy,i;uint32_t seed=0x220d;
 for(dy=1;dy<=576;dy++) for(dx=-2048;dx<=2048;dx++) check(dx,dy);
 for(i=0;i<200000;i++) {
  seed=seed*1664525u+1013904223u;dx=(int32_t)seed;
  seed=seed*1664525u+1013904223u;dy=2+(seed%2147483646u);
  check(dx,dy);
 }
 check(INT_MIN,2);check(INT_MAX,2);check(INT_MIN,INT_MAX);check(INT_MAX,INT_MAX);
 puts("PASS: production integer/legacy edge setup and row coverage match");
 printf("%u slopes checked, including lookup-table, negative, tall and extreme edges\n",comparisons);
}
''')
out = ROOT/'build/test-alias-integer-edges'
out.mkdir(exist_ok=True)
(out/'test.c').write_text('\n'.join(parts))
env = os.environ.copy()
env['PATH'] = 'C:/msys64/mingw64/bin;' + env['PATH']
subprocess.run(['C:/msys64/mingw64/bin/gcc.exe','-O2','-Wall',str(out/'test.c'),'-o',str(out/'test.exe'),'-lm'], check=True, env=env)
subprocess.run([str(out/'test.exe')], check=True, env=env)
