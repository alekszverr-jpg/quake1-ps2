"""Independent Python oracle for exact identity, ideal LRU8 and shelf pages."""
from pathlib import Path
import os, random, subprocess
R=Path(__file__).resolve().parents[1]
code=r"""
#include <assert.h>
#include <stdio.h>
#define PS2_GS_LIGHTMAP_CONTENT_AUDIT
#define PS2_LIGHTMAP_AUDIT_IMPLEMENTATION
#include "ps2_lightmap_audit.h"
static unsigned pixels[40][1024];
static void check(const unsigned *expected){
 const ps2_lightmap_audit_t *a=PS2_LMAuditGet();
 unsigned got[]={a->total,a->unique,a->duplicates,a->consecutive,a->ideal8_hits,a->bytes,a->unique_bytes,a->padded_bytes,a->pages,a->batches,a->invalid};
 for(int i=0;i<11;i++){if(got[i]!=expected[i])fprintf(stderr,"field %d got %u expected %u\n",i,got[i],expected[i]);assert(got[i]==expected[i]);}
}
int main(void){
"""
rng=random.Random(261)
for trial in range(20):
 dims=[(rng.randint(1,32),rng.randint(1,32)) for _ in range(40)]
 data=[tuple(j*7+k*42+trial for j in range(w*h)) for k,(w,h) in enumerate(dims)]
 for k in range(2,40,3):dims[k]=dims[k-1];data[k]=data[k-1]
 batches=[[rng.randrange(40) for _ in range(200)] for _ in range(1+trial%2)]
 expected=[0]*11
 code+='{\n'
 for k,((w,h),d) in enumerate(zip(dims,data)):
  code+='for(int j=0;j<%d;j++)pixels[%d][j]=j*7+%d;\n'%(w*h,k,d[0])
 for seq in batches:
  code+='PS2_LMAuditBeginBatch();\n'
  unique=[];lru=[];prev=None;x=y=row=0
  expected[9]+=1
  for k in seq:
   w,h=dims[k];key=(w,h,data[k]);expected[0]+=1;expected[5]+=w*h*4
   if key in unique:
    expected[2]+=1
    if key==prev:expected[3]+=1
   else:
    unique.append(key);expected[1]+=1;expected[6]+=w*h*4;expected[7]+=(w+2)*(h+2)*4
    if len(unique)==1:expected[8]+=1
    if x+w+2>128:y+=row;x=row=0
    if y+h+2>128:expected[8]+=1;x=y=row=0
    x+=w+2;row=max(row,h+2)
   if key in lru:expected[4]+=1;lru.remove(key)
   lru.insert(0,key);lru=lru[:8];prev=key
   code+='PS2_LMAuditObserve(%d,%d,pixels[%d]);\n'%(w,h,k)
  code+='PS2_LMAuditEndBatch();\n'
 code+='PS2_LMAuditFinishFrame();const unsigned expected[]={'+','.join(map(str,expected))+'};check(expected);PS2_LMAuditFinishFrame();const unsigned zero[11]={0};check(zero);\n}\n'
code+=r"""
/* Forced hash collision must still compare all pixels. */
PS2_LMAuditBeginBatch();pixels[0][0]=1;pixels[1][0]=2;
PS2_LMAuditObserve(1,1,pixels[0]);
lm_audit_entries[0].hash=(2166136261u^2u)*16777619u;
PS2_LMAuditObserve(1,1,pixels[1]);
assert(lm_audit_current.unique==2&&!lm_audit_current.duplicates);
PS2_LMAuditEndBatch();PS2_LMAuditFinishFrame();
/* Same pixel bytes with different dimensions are different maps. */
PS2_LMAuditBeginBatch();PS2_LMAuditObserve(2,4,pixels[0]);PS2_LMAuditObserve(4,2,pixels[0]);
assert(lm_audit_current.unique==2);PS2_LMAuditEndBatch();PS2_LMAuditFinishFrame();
/* Capacity and invalid sizes cannot overrun stored references. */
static unsigned many[801];PS2_LMAuditBeginBatch();
for(int i=0;i<801;i++){many[i]=i;PS2_LMAuditObserve(1,1,&many[i]);}
assert(lm_audit_current.total==801&&lm_audit_current.unique==800&&lm_audit_current.invalid==1);
PS2_LMAuditObserve(0,1,many);PS2_LMAuditObserve(33,1,many);PS2_LMAuditObserve(1,1,NULL);
assert(lm_audit_current.invalid==4);
PS2_LMAuditEndBatch();PS2_LMAuditObserve(1,1,many);assert(lm_audit_current.invalid==5);
PS2_LMAuditFinishFrame();assert(PS2_LMAuditGet()->invalid==5);
PS2_LMAuditBeginBatch();PS2_LMAuditFinishFrame();assert(PS2_LMAuditGet()->invalid==1);
PS2_LMAuditFinishFrame();assert(!PS2_LMAuditGet()->invalid&&!PS2_LMAuditGet()->batches);
puts("PASS: 20 independent Python identity/LRU8/page oracles, multiple batches, exact hash-collision check, dimensions, capacity, invalid input and completed-frame lifecycle");
}
"""
out=R/'build/test-lightmap-content-audit';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(code)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH'];exe=out/'test.exe'
subprocess.run(['gcc','-std=c11','-O2','-I'+str(R/'source'),str(src),'-o',str(exe)],check=True,env=env)
subprocess.run([str(exe)],check=True,env=env)
