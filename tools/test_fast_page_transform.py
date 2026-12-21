"""Actual fast ST preparation and packing must preserve every float bit."""
from pathlib import Path
import os,subprocess
from test_viewmodel_full_capture import function
R=Path(__file__).resolve().parents[1];s=(R/'source/ps2_gs.c').read_text()
a=s.index('typedef struct { float width, height, x, y; int active; } ps2_lm_page_transform_t;');b=s.index('\n#endif',a)
c=r"""
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include "ps2_lightmap_pages.h"
typedef uint64_t uint64;typedef unsigned int uint32;
typedef struct{float lightmap_s,lightmap_t,q;}ps2_gs_screen_vertex_t;
typedef struct{int dummy;}gs_world_batch_surface_t;
static ps2_lm_page_rect_t rect;static int active;static unsigned calls;
static const ps2_lm_page_rect_t *world_lightmap_page_rect(const gs_world_batch_surface_t*s){calls++;return active?&rect:NULL;}
static uint64 pack_st(float a,float b){union{float f;uint32 u;}x={a},y={b};return (uint64)x.u|((uint64)y.u<<32);}
"""+function(s,'static int texture_log2(')+'\n'+function(s,'static uint64 pack_world_lightmap_st(')+'\n'+s[a:b]+r"""
static unsigned rng=264;static unsigned next(void){rng=rng*1664525u+1013904223u;return rng;}
int main(void){
 gs_world_batch_surface_t surface={0};
 for(int w=1;w<=32;w++)for(int h=1;h<=32;h++)for(int mode=0;mode<2;mode++){
  active=mode;rect.width=w;rect.height=h;rect.x=1+next()%(127-w);rect.y=1+next()%(127-h);
  unsigned before=calls;ps2_lm_page_transform_t t=prepare_world_lightmap_transform(&surface);assert(calls==before+1);
  for(int i=0;i<300;i++){
   float q=(1+next()%20000)*.00001f;
   ps2_gs_screen_vertex_t v={((int)(next()%4000)-1000)*.001f*q,((int)(next()%4000)-1000)*.001f*q,q};
   before=calls;uint64 fast=pack_world_lightmap_st_fast(&t,&v);assert(calls==before);
   assert(fast==pack_world_lightmap_st(&surface,&v));
  }
 }
 puts("PASS:614400 actual STQ cases across1..32 dimensions, varied page offsets/Q and inactive fallback; exact packed float bits, one lookup per preparation and none per vertex");
}
"""
out=R/'build/test-fast-page-transform';out.mkdir(parents=True,exist_ok=True);src=out/'test.c';src.write_text(c)
env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH'];exe=out/'test.exe'
subprocess.run(['gcc','-std=c11','-O2','-I'+str(R/'source'),str(src),'-o',str(exe)],check=True,env=env);subprocess.run([str(exe)],check=True,env=env)
